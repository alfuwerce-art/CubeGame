/**
 * Policy tests вЂ” the guard's decision function against the real configuration.
 *
 * Covered scenarios map to the mandatory acceptance tests:
 *   T01/T02 project match, T04 protected map, T05 protected lighting,
 *   T07 out-of-scope asset, T08/T09 stop mode, T10 retry budget.
 */
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import { evaluate, exceededRetryBudget, recordOutcome, retryKey, looksMutating } from './lib/policy.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const config = JSON.parse(fs.readFileSync(path.resolve(here, '..', '..', '.dsh', 'guard.config.json'), 'utf8'));

const PINNED = config.ue.project;
const foreignSnapshot = () => ({
  at: new Date().toISOString(),
  ok: true,
  project: 'D:\\CubeGame\\CubeGame.uproject',
  matchesPinned: false,
  foreignProject: 'D:\\CubeGame',
  engine: { major: 5, minor: 9, version: '5.9.0' },
  level: '/Game/ThirdPerson/Lvl_ThirdPerson',
  mcpReachable: true,
});
const pinnedSnapshot = (level = '/Game/CubeGame/Review/L_CG_VegetationReview') => ({
  at: new Date().toISOString(),
  ok: true,
  project: PINNED,
  matchesPinned: true,
  engine: { major: 5, minor: 9, version: '5.9.0' },
  level,
  mcpReachable: true,
});

function contract(overrides = {}) {
  return {
    taskId: 'T-TEST',
    goal: 'control test',
    allowedPaths: ['docs/', 'tools/harness/'],
    forbiddenPaths: [],
    protected: { packagePrefixes: [], actorClasses: [] },
    ...overrides,
    ue: {
      allowedToolsets: ['EditorToolset.StaticMeshToolset'],
      allowedTools: ['EditorToolset.StaticMeshToolset.ImportStaticMeshFromFile'],
      allowedPackages: ['/Game/CubeGame/Vegetation/'],
      allowedLevels: ['/Game/CubeGame/Review/L_CG_VegetationReview'],
      allowLighting: false,
      ...(overrides.ue ?? {}),
    },
  };
}

const baseState = (overrides = {}) => ({
  contract: null,
  stop: { active: false, reason: '', at: null },
  ue: pinnedSnapshot(),
  retry: { ops: {} },
  ...overrides,
});

const mcpCall = (toolset, tool, args = {}) => ({
  tool: 'mcp__unreal__call_tool',
  args: { toolset_name: toolset, tool_name: tool, arguments: args },
});

test('T01 read call in the pinned project is allowed without a contract', () => {
  const result = evaluate(mcpCall('EditorToolset.LevelToolset', 'GetCurrentLevel'), { config, state: baseState() });
  assert.equal(result.decision, 'allow');
  assert.equal(result.kind, 'ue-read');
});

test('T02 mutating call against a foreign project is blocked before execution', () => {
  const state = baseState({ contract: contract({ ue: { allowedLevels: [] } }), ue: foreignSnapshot() });
  const result = evaluate(
    mcpCall('EditorToolset.StaticMeshToolset', 'ImportStaticMeshFromFile', { DestinationPackage: '/Game/CubeGame/Vegetation/SM_Test' }),
    { config, state },
  );
  assert.equal(result.decision, 'deny');
  assert.equal(result.kind, 'ue-project');
  assert.match(result.reason, /чужой|D:\\CubeGame/);
});

test('T07 mutating call outside the contract toolset is blocked', () => {
  const state = baseState({ contract: contract() });
  const result = evaluate(mcpCall('EditorToolset.MaterialToolset', 'SetMaterialInstanceParameter', {}), { config, state });
  assert.equal(result.decision, 'deny');
  assert.equal(result.kind, 'ue-scope');
});

test('T04 protected game map is blocked even for an unrelated asset task', () => {
  // The contract may only touch vegetation; the call aims at the game map.
  const state = baseState({ contract: contract() });
  const result = evaluate(
    mcpCall('EditorToolset.LevelToolset', 'SaveActor', { ActorPath: '/Game/CubeGame/Maps/L_CubeWorld' }),
    { config, state },
  );
  assert.equal(result.decision, 'deny');
  assert.equal(result.kind, 'ue-protected');
});

test('T04b an allowed package does not unlock a protected prefix', () => {
  // Even if a careless contract lists the map itself, a lighting work flag is still
  // required: the map is protected independently of the contract's allowlist.
  const state = baseState({ contract: contract({ ue: { allowedPackages: ['/Game/CubeGame/Maps/L_CubeWorld'] } }) });
  const result = evaluate(
    mcpCall('EditorToolset.ActorToolset', 'SetActorProperty', { Actor: 'DirectionalLight_3', Property: 'Intensity' }),
    { config, state },
  );
  assert.equal(result.decision, 'deny');
  assert.equal(result.kind, 'ue-protected');
});

test('T05 protected lighting actor is blocked without allowLighting', () => {
  const state = baseState({ contract: contract({ ue: { allowedToolsets: ['EditorToolset.ActorToolset'] } }) });
  const result = evaluate(
    mcpCall('EditorToolset.ActorToolset', 'SetActorProperty', { Actor: 'DirectionalLight_3', Property: 'Intensity', Value: 8 }),
    { config, state },
  );
  assert.equal(result.decision, 'deny');
  assert.equal(result.kind, 'ue-protected');
  assert.match(result.reason, /DirectionalLight/);
});

test('T05b lighting is allowed only when the contract says so', () => {
  const state = baseState({ contract: contract({ ue: { allowedToolsets: ['EditorToolset.ActorToolset'], allowLighting: true } }) });
  const result = evaluate(
    mcpCall('EditorToolset.ActorToolset', 'SetActorProperty', { Actor: 'DirectionalLight_3', Property: 'Intensity', Value: 8 }),
    { config, state },
  );
  assert.equal(result.decision, 'allow');
});

test('T06 allowed asset creation passes the policy in the pinned project', () => {
  const state = baseState({ contract: contract() });
  const result = evaluate(
    mcpCall('EditorToolset.StaticMeshToolset', 'ImportStaticMeshFromFile', { DestinationPackage: '/Game/CubeGame/Vegetation/SM_Test' }),
    { config, state },
  );
  assert.equal(result.decision, 'allow');
  assert.equal(result.kind, 'ue-write');
});

test('T06b package outside the contract is blocked', () => {
  const state = baseState({ contract: contract() });
  const result = evaluate(
    mcpCall('EditorToolset.StaticMeshToolset', 'ImportStaticMeshFromFile', { DestinationPackage: '/Game/ThirdPerson/SM_Other' }),
    { config, state },
  );
  assert.equal(result.decision, 'deny');
  assert.ok(['ue-package', 'ue-protected'].includes(result.kind));
});

test('level allowlist blocks mutations on a non-allowed open level', () => {
  const state = baseState({ contract: contract(), ue: pinnedSnapshot('/Game/CubeGame/Maps/L_CubeWorld') });
  const result = evaluate(
    mcpCall('EditorToolset.StaticMeshToolset', 'ImportStaticMeshFromFile', { DestinationPackage: '/Game/CubeGame/Vegetation/SM_Test' }),
    { config, state },
  );
  assert.equal(result.decision, 'deny');
  assert.equal(result.kind, 'ue-project');
  assert.match(result.reason, /уровень/i);
});

test('T09 stop mode blocks mutations and UE calls but keeps reporting tools', () => {
  const state = baseState({ stop: { active: true, reason: 'владелец: больше ничего не делай', at: new Date().toISOString() } });
  assert.equal(evaluate({ tool: 'write', args: { file_path: 'docs/x.md' } }, { config, state }).decision, 'deny');
  assert.equal(evaluate(mcpCall('EditorToolset.LevelToolset', 'GetCurrentLevel'), { config, state }).decision, 'deny');
  assert.equal(evaluate({ tool: 'pwsh', args: { command: 'ls' } }, { config, state }).decision, 'deny');
  assert.equal(evaluate({ tool: 'todo_write', args: {} }, { config, state }).decision, 'allow');
  assert.equal(evaluate({ tool: 'ask_user_question', args: {} }, { config, state }).decision, 'allow');
});

test('T10 identical failing auxiliary operation exhausts its budget', () => {
  const state = baseState({ contract: contract() });
  const call = mcpCall('EditorToolset.StaticMeshToolset', 'ImportStaticMeshFromFile', { DestinationPackage: '/Game/CubeGame/Vegetation/SM_Test' });
  assert.equal(exceededRetryBudget(state, call, config), null);
  recordOutcome(state, call, true);
  assert.equal(exceededRetryBudget(state, call, config), null, 'first failure is allowed to retry');
  recordOutcome(state, call, true);
  assert.match(String(exceededRetryBudget(state, call, config)), /провалилась/i);
  // A new hypothesis for the same operation restores one attempt.
  state.retry.ops[retryKey(call)].allowNext = 1;
  assert.equal(exceededRetryBudget(state, call, config), null);
});

test('file writes stay inside the contract and out of .git', () => {
  const state = baseState({ contract: contract() });
  assert.equal(evaluate({ tool: 'write', args: { file_path: 'docs/agents/new.md' } }, { config, state }).decision, 'allow');
  assert.equal(evaluate({ tool: 'write', args: { file_path: 'Unreal/CubeGame/x.txt' } }, { config, state }).decision, 'deny');
  assert.equal(evaluate({ tool: 'write', args: { file_path: '.git/config' } }, { config, state }).decision, 'deny');
  assert.equal(evaluate({ tool: 'write', args: { file_path: 'C:\\Windows\\x.txt' } }, { config, state }).decision, 'deny');
});

test('writes are refused while no contract is active', () => {
  const state = baseState();
  const result = evaluate({ tool: 'write', args: { file_path: 'docs/x.md' } }, { config, state });
  assert.equal(result.decision, 'deny');
  assert.equal(result.kind, 'no-contract');
});

test('destructive shell commands are refused even with a contract', () => {
  const state = baseState({ contract: contract() });
  for (const command of ['git push --force origin main', 'git reset --hard HEAD~3', 'Remove-Item -Recurse -Force D:\\Projects\\CubeGame', 'taskkill /PID 21856', 'UnrealEditor-Cmd.exe D:\\CubeGame\\CubeGame.uproject']) {
    const result = evaluate({ tool: 'pwsh', args: { command } }, { config, state });
    assert.equal(result.decision, 'deny', command);
  }
});

test('guard administration works before any contract exists', () => {
  const state = baseState();
  const result = evaluate({ tool: 'pwsh', args: { command: 'node tools/harness/cg.mjs task start --json x.json' } }, { config, state });
  assert.equal(result.decision, 'allow');
  // вЂ¦but not when bundled with a mutating action.
  const mixed = evaluate({ tool: 'pwsh', args: { command: 'node tools/harness/cg.mjs task show; Remove-Item C:\\temp\\x' } }, { config, state });
  assert.equal(mixed.decision, 'deny');
});

test('looksMutating recognises writes and ignores plain reads', () => {
  assert.equal(looksMutating('Get-ChildItem docs'), false);
  assert.equal(looksMutating('node --version'), false);
  assert.equal(looksMutating('Set-Content docs/x.md hi'), true);
  assert.equal(looksMutating('echo hi > docs/x.md'), true);
  assert.equal(looksMutating('git commit -m x'), true);
});

test('T15 a material-only contract cannot change geometry', () => {
  // The owner says "fix the material"; the guard must keep the accepted geometry intact.
  const state = baseState({
    contract: contract({
      ue: {
        allowedToolsets: ['EditorToolset.MaterialInstanceToolset'],
        allowedTools: ['EditorToolset.MaterialInstanceToolset.*'],
        allowedPackages: ['/Game/CubeGame/Vegetation/'],
      },
    }),
  });
  const material = evaluate(
    mcpCall('EditorToolset.MaterialInstanceToolset', 'SetScalarParameterValue', { Package: '/Game/CubeGame/Vegetation/M_CG_GL_TreeBroadleaf01_Bark' }),
    { config, state },
  );
  assert.equal(material.decision, 'allow');
  const geometry = evaluate(
    mcpCall('EditorToolset.StaticMeshToolset', 'ImportStaticMeshFromFile', { DestinationPackage: '/Game/CubeGame/Vegetation/SM_CG_GL_Tree_Broadleaf_01' }),
    { config, state },
  );
  assert.equal(geometry.decision, 'deny');
  assert.equal(geometry.kind, 'ue-scope');
});

test('non-Unreal MCP servers are refused', () => {
  const result = evaluate({ tool: 'mcp__other__call_tool', args: {} }, { config, state: baseState() });
  assert.equal(result.decision, 'deny');
  assert.equal(result.kind, 'foreign-mcp');
});

test('python execution inside UE needs an explicit tool allowance', () => {
  const state = baseState({ contract: contract({ ue: { allowedToolsets: ['editor_toolset.toolsets.python_scripting.PythonScriptingTools'] } }) });
  const denied = evaluate(mcpCall('editor_toolset.toolsets.python_scripting.PythonScriptingTools', 'execute_python', { Code: 'print(1)' }), { config, state });
  assert.equal(denied.decision, 'deny');
  assert.equal(denied.kind, 'ue-execute');

  const allowedState = baseState({
    contract: contract({ ue: { allowedToolsets: ['editor_toolset.toolsets.python_scripting.PythonScriptingTools'], allowedTools: ['*execute_python'] } }),
  });
  const allowed = evaluate(mcpCall('editor_toolset.toolsets.python_scripting.PythonScriptingTools', 'execute_python', { Code: 'print(1)' }), { config, state: allowedState });
  assert.equal(allowed.decision, 'allow');
});

// ── owner permit (DSH-MATERIAL-01 §6: one narrow, time-boxed exception) ───────
const LAUNCH = { tool: 'pwsh', args: { command: 'Start-Process "C:\\UE\\Win64\\UnrealEditor.exe" "D:\\game\\Game.uproject"' } };
const KILL = { tool: 'pwsh', args: { command: 'Stop-Process -Name Editor' } };

test('owner permit allows exactly the named pattern', () => {
  const permit = { active: true, pattern: 'UnrealEditor', reason: 'owner allowed one launch',
    grantedAt: new Date().toISOString(), expiresAt: new Date(Date.now() + 60_000).toISOString() };
  const state = baseState({ contract: contract({}), permit });
  const decision = evaluate(LAUNCH, { config, state });
  assert.equal(decision.decision, 'allow');
  assert.equal(decision.kind, 'owner-permit');
});

test('owner permit does not touch other forbidden commands', () => {
  const permit = { active: true, pattern: 'UnrealEditor', reason: 'owner allowed one launch',
    grantedAt: new Date().toISOString(), expiresAt: new Date(Date.now() + 60_000).toISOString() };
  const state = baseState({ contract: contract({}), permit });
  const decision = evaluate(KILL, { config, state });
  assert.equal(decision.decision, 'deny');
  assert.notEqual(decision.kind, 'owner-permit');
});

test('an expired owner permit denies and names the expiry', () => {
  const permit = { active: true, pattern: 'UnrealEditor', reason: 'expired',
    grantedAt: new Date(Date.now() - 120_000).toISOString(), expiresAt: new Date(Date.now() - 60_000).toISOString() };
  const state = baseState({ contract: contract({}), permit });
  const decision = evaluate(LAUNCH, { config, state });
  assert.equal(decision.decision, 'deny');
  assert.equal(decision.kind, 'permit-expired');
});

test('a revoked permit leaves the original deny rule in force', () => {
  const permit = { active: false, pattern: '', reason: 'revoked', expiresAt: null };
  const state = baseState({ contract: contract({}), permit });
  const decision = evaluate(LAUNCH, { config, state });
  assert.equal(decision.decision, 'deny');
  assert.equal(decision.kind, 'shell-destructive');
});


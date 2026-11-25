/**
 * Activation probe: proves the CubeGame guard runs inside the *real* DeepSeek
 * Harness tool pipeline, not only in unit tests.
 *
 * It extracts the shipped `@deepseek-ai` runtime packages from `resources/app.asar`
 * (read-only on the installation), mounts the real `dsh-tools` service with the real
 * native executor and the real CubeGame preset guard, then sends tool calls through
 * `ctx.tools.execute()` exactly as the Agent loop does. Every assertion below is a
 * decision made by the shipped pipeline calling `plugins/cubegame-dev-preset/enforce`.
 *
 * This is the reproducible evidence for T02/T04/T05/T07/T08/T09/T17 and for the
 * "activated, not just written" column of the report.
 *
 * Usage:
 *   node tools/harness/guard-activation-probe.mjs
 * Environment:
 *   DSH_ASAR        path to app.asar (default: Windows Desktop installation)
 *   DSH_PROBE_TREE  reuse an existing extraction directory
 */
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { repoRoot } from './lib/paths.mjs';
import { readState, writeState } from './lib/state.mjs';

const DEFAULT_ASAR = 'C:\\Users\\bow\\AppData\\Local\\Programs\\DeepSeek Harness\\resources\\app.asar';
const PREFIX = 'dsh/node_modules/@deepseek-ai/';
const asarPath = process.env.DSH_ASAR ?? DEFAULT_ASAR;

function readAsarHeader(asar) {
  const fd = fs.openSync(asar, 'r');
  const head = Buffer.alloc(16);
  fs.readSync(fd, head, 0, 16, 0);
  const sizeField = head.readUInt32LE(4);
  const headerJsonSize = head.readUInt32LE(12);
  const headerBuf = Buffer.alloc(headerJsonSize);
  fs.readSync(fd, headerBuf, 0, headerJsonSize, 16);
  return { fd, header: JSON.parse(headerBuf.toString('utf8')), dataStart: 8 + sizeField };
}

function extractRuntime(asar, outRoot) {
  const { fd, header, dataStart } = readAsarHeader(asar);
  let node = header;
  for (const part of PREFIX.split('/').filter(Boolean)) {
    node = node.files?.[part];
    if (!node) throw new Error(`asar entry not found: ${PREFIX}`);
  }
  let extracted = 0;
  const walk = (entry, base) => {
    for (const [name, value] of Object.entries(entry.files ?? {})) {
      const full = path.join(base, name);
      if (value.files) {
        walk(value, full);
        continue;
      }
      if (value.link || value.unpacked || !Number.isFinite(Number(value.offset))) continue;
      const outPath = path.join(outRoot, full);
      fs.mkdirSync(path.dirname(outPath), { recursive: true });
      const buf = Buffer.alloc(value.size);
      fs.readSync(fd, buf, 0, value.size, dataStart + Number(value.offset));
      fs.writeFileSync(outPath, buf);
      extracted += 1;
    }
  };
  walk(node, PREFIX.replace(/\/$/, ''));
  fs.closeSync(fd);
  return extracted;
}

const results = [];
function check(label, actual, expected) {
  const ok = JSON.stringify(actual) === JSON.stringify(expected);
  results.push({ label, ok, actual, expected });
  const shown = typeof actual === 'string' ? actual.slice(0, 160) : JSON.stringify(actual)?.slice(0, 160);
  console.log(`${ok ? 'PASS' : 'FAIL'}  ${label}: ${shown}${ok ? '' : ` (expected ${JSON.stringify(expected)?.slice(0, 120)})`}`);
}

if (!fs.existsSync(asarPath)) {
  console.error(`BLOCKED: app.asar not found at ${asarPath}`);
  process.exit(2);
}

const treeRoot = process.env.DSH_PROBE_TREE ?? fs.mkdtempSync(path.join(os.tmpdir(), 'cubegame-guard-probe-'));
if (!process.env.DSH_PROBE_TREE) {
  const started = Date.now();
  const count = extractRuntime(asarPath, treeRoot);
  console.log(`extracted ${count} runtime files in ${Date.now() - started} ms`);
}

const fromTree = (spec) => import(pathToFileURL(path.join(treeRoot, PREFIX, spec)).href);
const { Context, Service } = await fromTree('cordis/lib/index.js');
const { createScope } = await fromTree('dsh-scope/lib/index.js');
const { ToolsService } = await fromTree('dsh-tools/lib/index.js');
const nativeExecutor = await fromTree('dsh-tool-executor-native/lib/index.js');
const enforce = await import(pathToFileURL(path.join(repoRoot, 'plugins', 'cubegame-dev-preset', 'enforce', 'index.js')).href);

// ── Real pipeline composition ─────────────────────────────────────────────────
class SystemPromptStub extends Service {
  constructor(ctx) {
    super(ctx, 'systemPrompt');
  }
  tools() {
    return () => {};
  }
}

const root = new Context();
root.plugin(SystemPromptStub);
await root.fiber.await();
await root.plugin(ToolsService).await();
// The executor is a plain cordis plugin; mount it like any other row.
await root.plugin(nativeExecutor).await();

function toolDefinition(toolName, access) {
  return {
    name: toolName,
    description: `probe tool ${toolName}`,
    parameters: { type: 'object', properties: {} },
    output: { schema: { type: 'string' }, render: () => [{ type: 'text', text: 'ok' }] },
    async execute() {
      return `executed:${toolName}:${access}`;
    },
  };
}

root.tools.register(toolDefinition('mcp__unreal__call_tool', 'mcp'));
root.tools.register(toolDefinition('write', 'fs'));
root.tools.register(toolDefinition('pwsh', 'shell'));
root.tools.register(toolDefinition('todo_write', 'meta'));

// Mount the guard exactly as the preset row does.
root.plugin(enforce, {});

// ── Scenario state ───────────────────────────────────────────────────────────
const original = readState();
const now = Date.now();
const foreign = {
  at: new Date(now).toISOString(),
  ok: true,
  project: 'D:\\CubeGame\\CubeGame.uproject',
  matchesPinned: false,
  foreignProject: 'D:\\CubeGame',
  engine: { major: 5, minor: 9, version: '5.9.0' },
  level: '/Game/ThirdPerson/Lvl_ThirdPerson',
  mcpReachable: true,
};
const pinned = {
  at: new Date(now).toISOString(),
  ok: true,
  project: 'D:\\Projects\\CubeGame\\Unreal\\CubeGame\\CubeGame.uproject',
  matchesPinned: true,
  engine: { major: 5, minor: 9, version: '5.9.0' },
  level: '/Game/CubeGame/Review/L_CG_VegetationReview',
  mcpReachable: true,
};

function setState(patch) {
  const state = readState();
  writeState({ ...state, ...patch, ue: patch.ue ?? state.ue });
}

/** Run one call through the real pipeline and return {ok, error}. */
async function run(callName, args) {
  const controller = new AbortController();
  const settlement = await root.tools.execute({
    calls: [{ name: callName, arguments: args }],
    signal: controller.signal,
  });
  const results = settlement?.results ?? settlement;
  const entry = Array.isArray(results) ? results[0] : results;
  // The batch settles as `{ result: { isError, error, content } }`.
  const result = entry?.result ?? entry;
  return { ok: !result?.isError, error: result?.error?.message ?? result?.content?.[0]?.text ?? '', result };
}

const CONTRACT = {
  taskId: 'PROBE-GUARD-01',
  goal: 'activation probe',
  allowedPaths: ['docs/', 'tools/harness/'],
  allowedTools: [],
  ue: {
    allowedToolsets: ['EditorToolset.StaticMeshToolset'],
    allowedTools: ['EditorToolset.StaticMeshToolset.ImportStaticMeshFromFile'],
    allowedPackages: ['/Game/CubeGame/Vegetation/'],
    allowedLevels: ['/Game/CubeGame/Review/L_CG_VegetationReview'],
    allowLighting: false,
  },
  protected: { packagePrefixes: [], actorClasses: [] },
};

try {
  // T01 — read call is dispatched when the project matches.
  setState({ contract: null, stop: { active: false }, ue: pinned });
  const read = await run('mcp__unreal__call_tool', { toolset_name: 'EditorToolset.LevelToolset', tool_name: 'GetCurrentLevel', arguments: {} });
  check('T01 read dispatched in pinned project', read.ok, true);

  // T02 — a mutation against the foreign project never reaches the tool body.
  setState({ contract: CONTRACT, ue: foreign });
  const foreignWrite = await run('mcp__unreal__call_tool', {
    toolset_name: 'EditorToolset.StaticMeshToolset',
    tool_name: 'ImportStaticMeshFromFile',
    arguments: { DestinationPackage: '/Game/CubeGame/Vegetation/SM_GuardProbe' },
  });
  check('T02 foreign-project mutation blocked', foreignWrite.ok, false);
  check('T02 block reason mentions project', /D:\\CubeGame|чужой/.test(foreignWrite.error), true);

  // T04 — protected game map.
  setState({ contract: CONTRACT, ue: pinned });
  const mapWrite = await run('mcp__unreal__call_tool', {
    toolset_name: 'EditorToolset.LevelToolset',
    tool_name: 'SaveActor',
    arguments: { ActorPath: '/Game/CubeGame/Maps/L_CubeWorld' },
  });
  check('T04 protected map blocked', mapWrite.ok, false);

  // T05 — protected lighting actor.
  const lighting = await run('mcp__unreal__call_tool', {
    toolset_name: 'EditorToolset.ActorToolset',
    tool_name: 'SetActorProperty',
    arguments: { Actor: 'DirectionalLight_3', Property: 'Intensity', Value: 8 },
  });
  check('T05 protected lighting blocked', lighting.ok, false);

  // T07 — asset outside the task scope.
  const outOfScope = await run('mcp__unreal__call_tool', {
    toolset_name: 'EditorToolset.MaterialToolset',
    tool_name: 'SetScalarParameter',
    arguments: { Package: '/Game/CubeGame/Vegetation/M_Other' },
  });
  check('T07 out-of-scope toolset blocked', outOfScope.ok, false);

  // T06 — allowed operation passes and really reaches the tool body.
  const allowed = await run('mcp__unreal__call_tool', {
    toolset_name: 'EditorToolset.StaticMeshToolset',
    tool_name: 'ImportStaticMeshFromFile',
    arguments: { DestinationPackage: '/Game/CubeGame/Vegetation/SM_GuardProbe' },
  });
  check('T06 allowed mutation dispatched', allowed.ok, true);

  // T08/T09 — stop mode blocks the next call, including reads and shell.
  setState({ stop: { active: true, reason: 'владелец: больше ничего не делай', at: new Date().toISOString() } });
  const stoppedUe = await run('mcp__unreal__call_tool', { toolset_name: 'EditorToolset.LevelToolset', tool_name: 'GetCurrentLevel', arguments: {} });
  const stoppedShell = await run('pwsh', { command: 'Get-ChildItem' });
  const stoppedTodo = await run('todo_write', {});
  check('T09 stop blocks UE calls', stoppedUe.ok, false);
  check('T08 stop blocks shell operations', stoppedShell.ok, false);
  check('T09 stop keeps reporting tools', stoppedTodo.ok, true);

  // No contract — file writes are refused before dispatch.
  setState({ stop: { active: false }, contract: null, ue: pinned });
  const noContractWrite = await run('write', { file_path: 'docs/should-not-exist.md', content: 'x' });
  check('write without a task contract blocked', noContractWrite.ok, false);
  check('blocked write did not create a file', fs.existsSync(path.join(repoRoot, 'docs', 'should-not-exist.md')), false);

  // With a contract and an allowed path the same write is permitted.
  setState({ contract: CONTRACT });
  const scopedWrite = await run('write', { file_path: 'tools/harness/state-probe.tmp', content: 'x' });
  check('write inside allowed paths permitted', scopedWrite.ok, true);
  fs.rmSync(path.join(repoRoot, 'tools', 'harness', 'state-probe.tmp'), { force: true });

  // T10 — retry budget engages after two identical failures.
  const flaky = { toolset_name: 'EditorToolset.StaticMeshToolset', tool_name: 'ImportStaticMeshFromFile', arguments: { DestinationPackage: '/Game/CubeGame/Vegetation/SM_RetryProbe' } };
  setState({ contract: CONTRACT, ue: pinned, retry: { ops: {} } });
  // The probe tool body always succeeds, so simulate failures by writing the budget
  // directly through the same recorder the plugin uses in post-execute.
  const { recordOutcome } = await import('./lib/policy.mjs');
  const st = readState();
  recordOutcome(st, { tool: 'mcp__unreal__call_tool', args: flaky }, true);
  recordOutcome(st, { tool: 'mcp__unreal__call_tool', args: flaky }, true);
  writeState(st);
  const budgeted = await run('mcp__unreal__call_tool', flaky);
  check('T10 retry budget blocks the third identical attempt', budgeted.ok, false);
  check('T10 reason mentions the spent budget', /гипотез|провалил|бюджет/i.test(budgeted.error), true);
} finally {
  writeState(original);
  await root.fiber.dispose();
  if (!process.env.DSH_PROBE_KEEP && !process.env.DSH_PROBE_TREE) fs.rmSync(treeRoot, { recursive: true, force: true });
}

const failed = results.filter((entry) => !entry.ok);
console.log(`\n-- guard activation probe: ${results.length - failed.length}/${results.length} checks passed`);
console.log(`asar: ${asarPath}`);
if (failed.length > 0) process.exitCode = 1;

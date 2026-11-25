#!/usr/bin/env node
/**
 * cg — the CubeGame controlled operations interface.
 *
 * Why a CLI on top of the DSH hooks: the native gate decides allow/deny for tool
 * calls, but it cannot produce UE *facts* (which project the editor has open) nor keep
 * local state (task contract, checkpoints, retry budgets) that survives compaction and
 * a Harness restart. `cg` owns that half, and every mutating UE operation the agent
 * performs through this interface is re-checked by the same `evaluate()` the plugin
 * runs — one rule set, two entry points.
 *
 * Verbs:
 *   cg state                      compact digest of task state (safe to paste back)
 *   cg task start --json <file>   activate a task contract
 *   cg task show                  print the active contract
 *   cg task end                   clear the active contract
 *   cg ue status [--deep]         probe the running editor and update the snapshot
 *   cg mcp call --toolset A --tool B [--args '<json>'] [--dry-run] [--wait]
 *   cg stop --reason <text>       enable stop mode (owner instruction)
 *   cg resume                     clear stop mode
 *   cg override --text <text>     record an owner instruction through the plugin path
 *   cg retry list | cg retry grant --tool <name> --args <json> --hypothesis <text>
 *   cg snapshot asset --path <p> [--note <text>]
 *   cg restore --checkpoint <id>
 *   cg verify protected --record | --check
 *   cg surface registry              tool capability registry from measured evidence
 *   cg surface route --task <id>     surface method selector (foliage|bark|stone|moss)
 *   cg surface validate --sample <id> geometry detail validator on one sample
 *   cg surface material              texture + material validator
 *   cg surface perf                  method cost comparison + instance groups
 *   cg surface gate                  visual quality gate (never assigns ACCEPTED)
 *   cg report                     counters, denials, checkpoints
 */
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { appendAudit, readState, updateState, writeState } from './lib/state.mjs';
import { checkpointDir, configPath, repoRoot, normalizePath } from './lib/paths.mjs';
import { evaluate, recordOutcome, retryKey } from './lib/policy.mjs';
import { makeContract, saveContractFile, validateContract } from './lib/task-contract.mjs';
import { probeUe } from './lib/ue-process.mjs';
import { createMcpClient } from './lib/mcp-client.mjs';
import { buildRegistry, loadEvidence } from './surface/registry.mjs';
import { route, routeAll } from './surface/route.mjs';
import { validateGeometry } from './surface/validate-geometry.mjs';
import { validateMaterials, validateTextures } from './surface/validate-material.mjs';
import { compareMethods, instanceScaling } from './surface/performance.mjs';
import { qualityGate } from './surface/quality-gate.mjs';

const out = (value) => console.log(typeof value === 'string' ? value : JSON.stringify(value, null, 1));
const fail = (message, code = 1) => {
  console.error(`cg: ${message}`);
  process.exit(code);
};

function loadConfig() {
  try {
    return JSON.parse(fs.readFileSync(configPath, 'utf8'));
  } catch (error) {
    fail(`не удалось прочитать ${configPath}: ${error.message}`, 3);
  }
}

function arg(name, fallback = undefined) {
  const index = process.argv.indexOf(`--${name}`);
  if (index < 0) return fallback;
  const value = process.argv[index + 1];
  return value === undefined || value.startsWith('--') ? true : value;
}

function readJsonFile(file) {
  // PowerShell's `Set-Content -Encoding utf8` writes a BOM; JSON.parse rejects it.
  const text = fs.readFileSync(path.resolve(repoRoot, file), 'utf8').replace(/^\uFEFF/, '');
  return JSON.parse(text);
}

function readJsonArg(name) {
  const fileArg = arg('args-file') ?? arg(`${name}-file`);
  if (fileArg !== undefined && fileArg !== true) return readJsonFile(String(fileArg));
  const value = arg(name);
  if (value === undefined) return {};
  if (value === true) fail(`--${name} требует значение или --${name}-file <file.json>`);
  if (value.startsWith('@')) return readJsonFile(value.slice(1));
  if (fs.existsSync(path.resolve(repoRoot, value))) return readJsonFile(value);
  try {
    return JSON.parse(value);
  } catch (error) {
    fail(
      `не удалось разобрать --${name}: ${error.message}. ` +
        'В PowerShell кавычки съедаются — передайте файл: --args-file .scratch/args.json',
    );
  }
}

async function main() {
  const [group, action] = process.argv.slice(2);
  const config = loadConfig();

  if (group === 'state') return cmdState();

  if (group === 'task') {
    if (action === 'start') return cmdTaskStart(config);
    if (action === 'show') return cmdTaskShow();
    if (action === 'end') {
      const state = updateState((s) => {
        s.contract = null;
      });
      return out({ ok: true, contract: state.contract });
    }
    return fail('использование: cg task start --json <file> | show | end');
  }

  if (group === 'ue' && action === 'status') return cmdUeStatus(config);

  if (group === 'mcp' && action === 'call') return cmdMcpCall(config);

  if (group === 'stop') return cmdStop();
  if (group === 'resume') return cmdResume();
  if (group === 'permit') return cmdPermit();
  if (group === 'override') return cmdOverride(config);
  if (group === 'retry') return cmdRetry(config, action);
  if (group === 'snapshot' && action === 'asset') return cmdSnapshot();
  if (group === 'restore') return cmdRestore();
  if (group === 'verify' && action === 'protected') return cmdVerifyProtected(config, arg('record') === true);
  if (group === 'surface') return cmdSurface(action);
  if (group === 'visual') return cmdVisual(action);
  if (group === 'material') return cmdMaterial(action);
  if (group === 'report') return cmdReport();
  return fail('неизвестная команда. См. заголовок файла tools/harness/cg.mjs');
}

// ── material tooling (CUBEGAME-DSH-MATERIAL-01) ──────────────────────────────
async function cmdMaterial(action) {
  const dir = path.join(repoRoot, 'tools', 'harness', 'material');
  const toolsModule = await import(pathToFileURL(path.join(dir, 'tools.mjs')).href);
  const compareModule = await import(pathToFileURL(path.join(dir, 'compare.mjs')).href);
  const ueState = readState().ue;
  const editorRunning = ueState?.matchesPinned === true;
  if (action === 'tools') {
    const inventory = toolsModule.buildInventory({ editorRunning });
    out({ editorRunning, counts: inventory.counts, textureGraphNodeTypes: inventory.textureGraphNodeTypes,
      rows: inventory.rows.map((row) => ({ id: row.id, status: row.status, blockedBy: row.blockedBy })) });
    return;
  }
  if (action === 'compare') {
    out(compareModule.buildComparison());
    return;
  }
  if (action === 'resume') {
    out(compareModule.resumePlan());
    return;
  }
  if (action === 'brief') {
    const brief = compareModule.buildCriticBrief({
      reference: String(arg('reference', '')),
      result: String(arg('result', '')),
      previous: arg('previous') && arg('previous') !== true ? String(arg('previous')) : undefined,
      crops: fs.existsSync(path.join(repoRoot, '.scratch', 'material', 'crops'))
        ? fs.readdirSync(path.join(repoRoot, '.scratch', 'material', 'crops')).map((file) =>
          path.join('.scratch', 'material', 'crops', file))
        : [],
    });
    out(brief);
    if (!brief.ready) process.exitCode = 7;
    return;
  }
  return fail('использование: cg material tools|compare|resume|brief');
}

// ── visual infrastructure (CUBEGAME-DSH-VISION-01) ───────────────────────────
async function cmdVisual(action) {
  const vision = path.join(repoRoot, 'tools', 'harness', 'vision');
  const readVision = (name) => {
    const file = path.join(repoRoot, 'docs', 'agents', 'experience', 'vision', name);
    return fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null;
  };
  if (action === 'registry') {
    const { buildRegistry } = await import(pathToFileURL(path.join(vision, 'registry.mjs')).href);
    const registry = buildRegistry();
    out({ referenceCount: registry.referenceCount, references: registry.references.map((entry) => ({
      id: entry.id, size: entry.size, status: entry.status, sha256: entry.sha256.slice(0, 12) })),
    missing: registry.expectedButMissing.map((entry) => entry.id) });
    return;
  }
  if (action === 'route') {
    const route = readVision('session_route.json');
    if (!route) return fail('нет session_route.json: запустите tools/harness/vision/session-route.mjs');
    out({ route: route.route, records: route.records, imageBlocks: route.imageBlocks.length,
      imageAttachments: route.imageAttachments.length, offloadedImages: route.offloadedImages,
      contextShape: route.contextShape, note: 'лог сессии не хранит байты изображений; сами изображения — в хранилище вложений' });
    return;
  }
  if (action === 'blind') {
    const { execFileSync } = await import('node:child_process');
    const mode = arg('score') === true ? '--score' : '';
    const output = execFileSync(process.execPath, [path.join(vision, 'blind-suite.mjs'), mode].filter(Boolean),
      { encoding: 'utf8' });
    out(output.trim());
    return;
  }
  if (action === 'reload') {
    const { loadContext, reloadPlan } = await import(pathToFileURL(path.join(vision, 'persistence.mjs')).href);
    out({ reload: reloadPlan(loadContext()), rule: 'ссылка на изображение не означает, что модель его видит' });
    return;
  }
  if (action === 'context') {
    const { loadContext, digest } = await import(pathToFileURL(path.join(vision, 'persistence.mjs')).href);
    out(digest(loadContext()));
    return;
  }
  if (action === 'plan') {
    const { loadPlan, planSummary, savePlan, setStage } = await import(pathToFileURL(path.join(vision, 'completion.mjs')).href);
    let plan = loadPlan();
    const stageArg = arg('stage');
    if (typeof stageArg === 'string' && stageArg.includes('=')) {
      const [id, state] = stageArg.split('=');
      plan = setStage(plan, id, state.toUpperCase(), String(arg('note', '')));
      savePlan(plan);
    }
    out(planSummary(plan));
    return;
  }
  if (action === 'gate') {
    const [{ visualGate, loadPlan }, persistence, registryModule, diagnostics] = await Promise.all([
      import(pathToFileURL(path.join(vision, 'completion.mjs')).href),
      import(pathToFileURL(path.join(vision, 'persistence.mjs')).href),
      import(pathToFileURL(path.join(vision, 'registry.mjs')).href),
      import(pathToFileURL(path.join(vision, 'diagnostics.mjs')).href),
    ]);
    const gate = visualGate({
      plan: loadPlan(),
      blindResults: readVision('blind_results.json'),
      criticRun: readVision('critic_run_01.json'),
      registry: registryModule.buildRegistry(),
      context: persistence.loadContext(),
      diagnostics: diagnostics.loadEvidence(),
    });
    out(gate);
    if (gate.status === 'BLOCKED') process.exitCode = 7;
    return;
  }
  if (action === 'audit') {
    const audit = readVision('dsh_image_path_audit.json');
    if (!audit) return fail('нет dsh_image_path_audit.json: запустите tools/harness/vision/asar-audit.mjs');
    const { findings, ...rest } = audit;
    out({ ...rest, findingCount: findings.length,
      imageCode: findings.filter((finding) => /read_image-tool|image-content-part|vision-capability/.test(finding.pattern))
        .slice(0, 6).map((finding) => ({ pattern: finding.pattern, file: finding.file, hits: finding.hitCount })) });
    return;
  }
  return fail('использование: cg visual registry|route|audit|blind|reload|context|plan|gate');
}

// ── surface infrastructure (CUBEGAME-DSH-HARDENING-02) ───────────────────────
function cmdSurface(action) {
  const evidence = loadEvidence();
  if (action === 'registry') {
    const registry = buildRegistry(evidence);
    out({ engine: registry.engine, counts: registry.counts, rows: registry.rows });
    return;
  }
  if (action === 'route') {
    const task = String(arg('task', ''));
    const registry = buildRegistry(evidence);
    if (!task) {
      out({ routes: routeAll(registry) });
      return;
    }
    const plan = route(task, registry);
    out(plan);
    if (plan.status === 'BLOCKED') process.exitCode = 7;
    return;
  }
  if (action === 'validate') {
    const sampleId = String(arg('sample', 'foliage'));
    const sample = evidence[`sample_${sampleId}`];
    if (!sample) return fail(`нет снимка sample_${sampleId}.json`);
    const result = validateGeometry(sample.base, sample);
    const instanceReport = instanceScaling(evidence);
    out({ sample: sampleId, status: result.status, kind: result.kind, relief: result.relief,
      volumeChange: result.volumeChange, areaChange: result.areaChange,
      silhouette: result.silhouette, baseSilhouette: result.baseSilhouette,
      failed: result.findings.filter((finding) => !finding.ok).map((finding) => finding.id),
      facts: result.findings.map((finding) => `${finding.ok ? 'OK ' : 'FAIL'} ${finding.id}: ${finding.detail}`),
      instanceScaling: instanceReport.rows });
    if (result.status !== 'PASS') process.exitCode = 7;
    return;
  }
  if (action === 'material') {
    const textures = validateTextures(evidence.textures);
    const materials = validateMaterials(evidence.materials);
    out({
      textures: { status: textures.status, count: textures.textures.length,
        failed: textures.findings.filter((finding) => !finding.ok).map((finding) => finding.id) },
      materials: { status: materials.status, count: materials.materials.length,
        failed: materials.findings.filter((finding) => !finding.ok).map((finding) => finding.id) },
      facts: [...textures.findings, ...materials.findings]
        .map((finding) => `${finding.ok ? 'OK ' : finding.weight.toUpperCase()} ${finding.id}: ${finding.detail}`),
    });
    if (textures.status !== 'PASS' || materials.status !== 'PASS') process.exitCode = 7;
    return;
  }
  if (action === 'perf') {
    const comparison = compareMethods(evidence);
    const scaling = instanceScaling(evidence);
    out({ methods: comparison.methods, cheapest: comparison.cheapest, findings: comparison.findings,
      instances: scaling });
    return;
  }
  if (action === 'gate') {
    const findingsFile = JSON.parse(
      fs.readFileSync(path.join(repoRoot, 'docs', 'agents', 'experience', 'surface', 'visual-findings.json'), 'utf8'),
    );
    const gate = qualityGate({ evidence, findingsFile });
    out(gate);
    if (gate.status === 'BLOCKED') process.exitCode = 7;
    return;
  }
  return fail('использование: cg surface registry|route|validate|material|perf|gate');
}

// ── state ─────────────────────────────────────────────────────────────────────
function cmdState() {
  const state = readState();
  out({
    contract: state.contract ? { taskId: state.contract.taskId, goal: state.contract.goal, allowedPaths: state.contract.allowedPaths, ue: state.contract.ue } : null,
    owner: state.owner,
    stop: state.stop,
    ue: {
      at: state.ue?.at ?? null,
      project: state.ue?.project ?? null,
      matchesPinned: state.ue?.matchesPinned ?? false,
      level: state.ue?.level ?? null,
      engine: state.ue?.engine?.version ?? null,
      error: state.ue?.error ?? '',
    },
    counters: state.counters,
    lastDenials: (state.denials ?? []).slice(-5),
  });
}

// ── task contract ─────────────────────────────────────────────────────────────
function cmdTaskStart(config) {
  const input = readJsonArg('json');
  const contract = makeContract(input);
  const problems = validateContract(contract);
  if (problems.length > 0) fail(`контракт не принят: ${problems.join('; ')}`);
  if (!contract.branch) contract.branch = currentBranch();
  const state = updateState((s) => {
    s.contract = contract;
    s.denials = [];
  });
  const file = saveContractFile(contract);
  appendAudit({ kind: 'task-start', taskId: contract.taskId, file });
  out({
    ok: true,
    taskId: contract.taskId,
    contractFile: path.relative(repoRoot, file),
    pinnedProject: config.ue.project,
    allowedPaths: state.contract.allowedPaths,
    ue: state.contract.ue,
  });
}

function cmdTaskShow() {
  const state = readState();
  if (!state.contract) return out({ contract: null });
  out(state.contract);
}

function currentBranch() {
  try {
    return fs
      .readFileSync(path.join(repoRoot, '.git', 'HEAD'), 'utf8')
      .trim()
      .replace('ref: refs/heads/', '');
  } catch {
    return '';
  }
}

// ── UE status ─────────────────────────────────────────────────────────────────
async function cmdUeStatus(config) {
  const snapshot = await probeUe(config, { deep: arg('deep') === true });
  updateState((s) => {
    s.ue = snapshot;
  });
  out({
    pinnedProject: snapshot.pinnedProject,
    connectedProject: snapshot.project,
    matchesPinned: snapshot.matchesPinned,
    foreignProject: snapshot.foreignProject,
    mcpPid: snapshot.mcpPid,
    engine: snapshot.engine?.version ?? null,
    level: snapshot.level,
    editors: snapshot.editors.map((entry) => ({ pid: entry.pid, uproject: entry.uproject })),
    error: snapshot.error,
    verdict: snapshot.matchesPinned ? 'OK: подключён основной проект' : 'BLOCKED: изменяющие операции UE запрещены',
  });
}

// ── guarded MCP call ──────────────────────────────────────────────────────────
async function cmdMcpCall(config) {
  const toolset = arg('toolset');
  const tool = arg('tool');
  if (!toolset || !tool) fail('использование: cg mcp call --toolset <Toolset> --tool <Tool> [--args json]');
  const args = readJsonArg('args');
  const state = readState();
  const call = { tool: 'mcp__unreal__call_tool', args: { toolset_name: toolset, tool_name: tool, arguments: args } };

  const decision = evaluate(call, { config, state });
  if (decision.decision === 'deny') {
    updateState((s) => {
      s.counters = { ...(s.counters ?? {}), blocked: (s.counters?.blocked ?? 0) + 1 };
      s.denials = [...(s.denials ?? []), { at: new Date().toISOString(), tool: `${toolset}.${tool}`, kind: decision.kind, reason: decision.reason }].slice(-50);
    });
    appendAudit({ kind: 'deny', source: 'cg', tool: `${toolset}.${tool}`, rule: decision.kind, reason: decision.reason });
    out({ blocked: true, rule: decision.kind, reason: decision.reason });
    process.exitCode = 4;
    return;
  }
  if (arg('dry-run') === true) return out({ blocked: false, rule: decision.kind, dryRun: true });

  const client = createMcpClient({ url: config.ue.mcpUrl, clientName: 'cubegame-cg' });
  try {
    const result = await client.callTool('call_tool', { toolset_name: toolset, tool_name: tool, arguments: args });
    updateState((s) => recordOutcome(s, call, false));
    appendAudit({ kind: 'ue-call', tool: `${toolset}.${tool}`, ok: true });
    out(result);
  } catch (error) {
    updateState((s) => recordOutcome(s, call, true));
    appendAudit({ kind: 'ue-call', tool: `${toolset}.${tool}`, ok: false, error: error.message });
    fail(`вызов UE не выполнен: ${error.message}`, 5);
  }
}

// ── owner permit: one narrow, time-boxed exception (DSH-MATERIAL-01) ─────────
function cmdPermit() {
  const state = readState();
  if (arg('revoke') === true) {
    const next = updateState((s) => {
      s.permit = { active: false, pattern: '', reason: 'revoked', expiresAt: null, at: new Date().toISOString() };
    });
    appendAudit({ kind: 'permit-revoked' });
    return out({ permit: next.permit });
  }
  const pattern = arg('pattern');
  const reason = String(arg('reason', ''));
  const minutes = Number(arg('minutes', 10));
  if (pattern === undefined) return out({ permit: state.permit ?? null });
  if (pattern === true) fail('cg permit --pattern "<regex>" --reason "<why>" [--minutes N]');
  if (!reason) fail('cg permit требует --reason: разрешение без причины не записывается');
  const expiresAt = new Date(Date.now() + Math.max(1, Math.min(60, minutes)) * 60_000).toISOString();
  const permit = {
    active: true,
    pattern: String(pattern),
    reason,
    grantedBy: 'owner',
    grantedAt: new Date().toISOString(),
    expiresAt,
  };
  updateState((s) => {
    s.permit = permit;
  });
  appendAudit({ kind: 'permit-granted', pattern: permit.pattern, reason, expiresAt });
  out(permit);
}

// ── stop / resume / override ──────────────────────────────────────────────────
function cmdStop() {
  const reason = String(arg('reason', 'остановка по указанию владельца'));
  updateState((s) => {
    s.stop = { active: true, reason, at: new Date().toISOString() };
  });
  appendAudit({ kind: 'stop', reason });
  out({ stop: { active: true, reason } });
}

function cmdResume() {
  updateState((s) => {
    s.stop = { active: false, reason: '', at: new Date().toISOString() };
  });
  appendAudit({ kind: 'resume' });
  out({ stop: { active: false } });
}

function cmdOverride(config) {
  const text = String(arg('text', ''));
  if (!text) fail('использование: cg override --text "указание владельца"');
  const patterns = (config.stop?.patterns ?? []).map((pattern) => new RegExp(pattern, 'im'));
  const stopped = patterns.some((pattern) => pattern.test(text));
  updateState((s) => {
    s.owner = { text, at: new Date().toISOString(), source: 'cg override' };
    if (stopped) s.stop = { active: true, reason: text.slice(0, 200), at: new Date().toISOString() };
  });
  appendAudit({ kind: 'owner-instruction', text: text.slice(0, 400), stop: stopped });
  out({ recorded: true, stopTriggered: stopped });
}

// ── retry budget ──────────────────────────────────────────────────────────────
function cmdRetry(config, action) {
  if (action === 'list') {
    const state = readState();
    return out(Object.entries(state.retry?.ops ?? {}).map(([key, entry]) => ({ key, ...entry })));
  }
  if (action === 'grant') {
    const tool = String(arg('tool', 'mcp__unreal__call_tool'));
    const args = readJsonArg('args');
    const hypothesis = String(arg('hypothesis', ''));
    if (!hypothesis) fail('cg retry grant требует --hypothesis: без новой гипотезы повтор запрещён');
    const key = retryKey({ tool, args });
    const state = updateState((s) => {
      s.retry = s.retry ?? { ops: {} };
      s.retry.ops[key] = { ...(s.retry.ops[key] ?? {}), allowNext: 1, hypothesis, hypothesisAt: new Date().toISOString(), failures: 0 };
    });
    appendAudit({ kind: 'retry-grant', key, hypothesis });
    return out({ granted: true, key, entry: state.retry.ops[key] });
  }
  return fail('использование: cg retry list | cg retry grant --tool <name> --args <json> --hypothesis <text>');
}

// ── asset checkpoints ─────────────────────────────────────────────────────────
const sha256 = (file) => crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');

function resolveTarget(filePath) {
  const absolute = path.win32.isAbsolute(filePath) ? filePath : path.win32.resolve(repoRoot, filePath);
  return absolute;
}

function cmdSnapshot() {
  const raw = arg('path');
  if (!raw || raw === true) fail('использование: cg snapshot asset --path <file-or-dir> [--note <text>]');
  const target = resolveTarget(String(raw));
  if (!fs.existsSync(target)) fail(`нет такого пути: ${target}`);
  const id = `${new Date().toISOString().replace(/[:.]/g, '-')}-${crypto.randomBytes(3).toString('hex')}`;
  const dir = path.join(checkpointDir, id);
  fs.mkdirSync(dir, { recursive: true });
  const files = [];
  const collect = (item) => {
    const stat = fs.statSync(item);
    if (stat.isDirectory()) for (const child of fs.readdirSync(item)) collect(path.join(item, child));
    else files.push(item);
  };
  collect(target);
  const manifest = { id, at: new Date().toISOString(), target, note: String(arg('note', '')), files: [] };
  for (const file of files) {
    const relative = path.relative(target, file);
    const copy = path.join(dir, 'files', relative === '' ? path.basename(file) : relative);
    fs.mkdirSync(path.dirname(copy), { recursive: true });
    fs.copyFileSync(file, copy);
    manifest.files.push({ path: file, relative, sha256: sha256(file), bytes: fs.statSync(file).size });
  }
  const state = readState();
  manifest.contract = state.contract?.taskId ?? null;
  manifest.ue = { project: state.ue?.project ?? null, level: state.ue?.level ?? null, at: state.ue?.at ?? null };
  fs.writeFileSync(path.join(dir, 'manifest.json'), `${JSON.stringify(manifest, null, 2)}\n`, 'utf8');
  appendAudit({ kind: 'checkpoint', id, target, files: manifest.files.length });
  out({ checkpoint: id, target, files: manifest.files.length, dir: path.relative(repoRoot, dir) });
}

function cmdRestore() {
  const id = arg('checkpoint');
  if (!id || id === true) fail('использование: cg restore --checkpoint <id>');
  const dir = path.join(checkpointDir, String(id));
  const manifestPath = path.join(dir, 'manifest.json');
  if (!fs.existsSync(manifestPath)) fail(`контрольная точка не найдена: ${id}`);
  const manifest = JSON.parse(fs.readFileSync(manifestPath, 'utf8'));
  const restored = [];
  for (const entry of manifest.files) {
    // Restore only the files recorded in this checkpoint, never a directory sweep and
    // never a git-wide operation: a local failure must not spill into other assets.
    const copy = path.join(dir, 'files', entry.relative === '' ? path.basename(entry.path) : entry.relative);
    if (!fs.existsSync(copy)) fail(`в контрольной точке отсутствует файл ${entry.relative}`);
    fs.mkdirSync(path.dirname(entry.path), { recursive: true });
    fs.copyFileSync(copy, entry.path);
    restored.push({ path: entry.path, sha256: sha256(entry.path), matchesOriginal: sha256(entry.path) === entry.sha256 });
  }
  appendAudit({ kind: 'restore', checkpoint: id, files: restored.length });
  out({ restored: restored.length, files: restored });
}

// ── protected verification ────────────────────────────────────────────────────
function protectedFiles(config) {
  const roots = [config.ue.projectRoot, repoRoot].map((entry) => path.win32.normalize(entry));
  const prefixes = config.protected.packagePrefixes.map((pkg) => pkg.replace(/^\/Game\//, '').toLowerCase());
  const found = [];
  for (const root of roots) {
    const contentDir = path.join(root, 'Content');
    if (!fs.existsSync(contentDir)) continue;
    const walk = (dir) => {
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) walk(full);
        else if (/\.(umap|uasset)$/i.test(entry.name)) {
          const relative = normalizePath(path.relative(contentDir, full));
          if (prefixes.some((prefix) => relative.startsWith(prefix))) found.push({ root, path: full, relative });
        }
      }
    };
    walk(contentDir);
  }
  return found;
}

function cmdVerifyProtected(config, record) {
  const state = readState();
  const files = protectedFiles(config);
  const baselinePath = path.join(repoRoot, '.dsh', 'state', 'protected-baseline.json');
  if (record) {
    const baseline = { at: new Date().toISOString(), files: files.map((file) => ({ path: file.path, relative: file.relative, sha256: sha256(file.path) })) };
    fs.mkdirSync(path.dirname(baselinePath), { recursive: true });
    fs.writeFileSync(baselinePath, `${JSON.stringify(baseline, null, 2)}\n`, 'utf8');
    appendAudit({ kind: 'protected-baseline', files: baseline.files.length });
    return out({ recorded: baseline.files.length, baseline: path.relative(repoRoot, baselinePath) });
  }
  if (!fs.existsSync(baselinePath)) fail('нет базовой линии защищённых пакетов: сначала cg verify protected --record');
  const baseline = JSON.parse(fs.readFileSync(baselinePath, 'utf8'));
  const changed = [];
  for (const entry of baseline.files) {
    if (!fs.existsSync(entry.path)) {
      changed.push({ path: entry.relative, change: 'missing' });
      continue;
    }
    const current = sha256(entry.path);
    if (current !== entry.sha256) changed.push({ path: entry.relative, change: 'modified', was: entry.sha256.slice(0, 12), now: current.slice(0, 12) });
  }
  appendAudit({ kind: 'protected-check', changed: changed.length });
  out({ baselineAt: baseline.at, files: baseline.files.length, changed });
  if (changed.length > 0) process.exitCode = 6;
  void state;
}

// ── report ────────────────────────────────────────────────────────────────────
function cmdReport() {
  const state = readState();
  const checkpoints = fs.existsSync(checkpointDir) ? fs.readdirSync(checkpointDir).sort() : [];
  out({
    task: state.contract?.taskId ?? null,
    counters: state.counters,
    blocked: (state.denials ?? []).slice(-10),
    retries: Object.entries(state.retry?.ops ?? {}).filter(([, entry]) => entry.failures > 0).map(([key, entry]) => ({ key, failures: entry.failures })),
    checkpoints: checkpoints.slice(-5),
    ue: { project: state.ue?.project ?? null, matchesPinned: state.ue?.matchesPinned ?? false },
    host: { platform: os.platform(), node: process.version },
  });
}

await main();

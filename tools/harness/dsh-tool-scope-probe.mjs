/**
 * Reproducible probe for the CubeGame preset tool isolation (D97 / CUBEGAME-DSH-LOCAL-SETUP-03).
 *
 * The installed DeepSeek Harness ships its implementation inside
 * `resources/app.asar`. This script extracts the `@deepseek-ai` runtime packages
 * from that archive into a temporary directory (read-only on the installation),
 * loads the *real* `dsh-tools`, `dsh-scope` and `cordis` from 0.2.2-rc.1, mounts
 * the real CubeGame guard (`plugins/cubegame-dev-preset/guard/index.js`) in a
 * preset scope and checks that the Host-global Rogalik tools disappear from the
 * CubeGame agent scope only.
 *
 * Scope chain reproduced (see `@deepseek-ai/dsh-agent-preset-registry`):
 *   root (global rows: profile bundles)
 *     └ preset generation scope (preset child rows, incl. the guard)
 *         └ agent scope (bound by `join` -> `bindScopeParent`)
 *
 * Usage (no system Node.js required, the bundled runtime is enough):
 *   "C:\Users\bow\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\node\bin\node.exe" \
 *     tools/harness/dsh-tool-scope-probe.mjs
 *
 * Optional environment:
 *   DSH_ASAR        path to app.asar (default: the Windows Desktop installation)
 *   DSH_PROBE_TREE  existing extraction directory to reuse (skips extraction)
 *   DSH_PROBE_KEEP  set to 1 to keep the temporary extraction directory
 */
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

const DEFAULT_ASAR =
  'C:\\Users\\bow\\AppData\\Local\\Programs\\DeepSeek Harness\\resources\\app.asar';
const PREFIX = 'dsh/node_modules/@deepseek-ai/';

const asarPath = process.env.DSH_ASAR ?? DEFAULT_ASAR;
const repoRoot = path.resolve(path.dirname(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1')), '..', '..');

/** Read the asar header (root package.json of the unpacked tree is not needed). */
function readAsarHeader(asar) {
  const fd = fs.openSync(asar, 'r');
  try {
    const head = Buffer.alloc(16);
    fs.readSync(fd, head, 0, 16, 0);
    const sizeField = head.readUInt32LE(4);
    const headerJsonSize = head.readUInt32LE(12);
    const headerBuf = Buffer.alloc(headerJsonSize);
    fs.readSync(fd, headerBuf, 0, headerJsonSize, 16);
    return { fd, header: JSON.parse(headerBuf.toString('utf8')), dataStart: 8 + sizeField };
  } catch (error) {
    fs.closeSync(fd);
    throw error;
  }
}

/** Extract `dsh/node_modules/@deepseek-ai` from the archive into `outRoot`. */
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
const names = (list) => list.map((definition) => definition.name).sort();
function check(label, actual, expected) {
  const ok = JSON.stringify(actual) === JSON.stringify(expected);
  results.push({ label, ok });
  console.log(`${ok ? 'PASS' : 'FAIL'}  ${label}: ${JSON.stringify(actual)}${ok ? '' : ` (expected ${JSON.stringify(expected)})`}`);
}

if (!fs.existsSync(asarPath)) {
  console.error(`BLOCKED: app.asar not found at ${asarPath} (set DSH_ASAR)`);
  process.exit(2);
}

const treeRoot = process.env.DSH_PROBE_TREE ?? fs.mkdtempSync(path.join(os.tmpdir(), 'cubegame-dsh-probe-'));
if (!process.env.DSH_PROBE_TREE) {
  const started = Date.now();
  const extracted = extractRuntime(asarPath, treeRoot);
  console.log(`extracted ${extracted} files from app.asar in ${Date.now() - started} ms`);
} else {
  console.log(`reusing extraction directory ${treeRoot}`);
}

const fromTree = (spec) => import(pathToFileURL(path.join(treeRoot, PREFIX, spec)).href);

const { Context, Service } = await fromTree('cordis/lib/index.js');
const { createScope, scopeOf } = await fromTree('dsh-scope/lib/index.js');
const { ToolsService } = await fromTree('dsh-tools/lib/index.js');
const guard = await import(pathToFileURL(path.join(repoRoot, 'plugins', 'cubegame-dev-preset', 'guard', 'index.js')).href);

const ROGALIK_TOOLS = ['rogalik_env_check', 'rogalik_pixel_pipeline'];

class SystemPromptStub extends Service {
  constructor(ctx) {
    super(ctx, 'systemPrompt');
  }
  tools() {
    return () => {};
  }
}

function toolDefinition(name) {
  return {
    name,
    description: `probe tool ${name}`,
    parameters: { type: 'object', properties: {} },
    output: { schema: { type: 'string' }, render: () => [{ type: 'text', text: name }] },
    async execute() {
      return name;
    },
  };
}

const root = new Context();
root.plugin(SystemPromptStub);
await root.fiber.await();
await root.plugin(ToolsService).await();
check('tools service available', typeof root.tools?.register, 'function');

// Preset mounted BEFORE the Host-global rows: the worst-case boot order.
const presetKey = {};
const preset = createScope(root, presetKey);
check('guard row context is scoped', scopeOf(preset.ctx) !== undefined, true);
await preset.ctx.plugin(guard, { deny: ROGALIK_TOOLS }).await();
check('late global registration does not fail the preset mount', names(root.tools.definitions(undefined)), []);

for (const name of ROGALIK_TOOLS) root.tools.register(toolDefinition(name));
root.tools.register(toolDefinition('rogalik_neighbour_tool'));
check('global view keeps rogalik tools', names(root.tools.definitions(undefined)), [...ROGALIK_TOOLS, 'rogalik_neighbour_tool'].sort());

const agentKey = {};
createScope(root, agentKey, { parent: presetKey });
check('CubeGame agent does not SEE rogalik tools', names(root.tools.definitions(agentKey)), ['rogalik_neighbour_tool']);
check('CubeGame dispatch DENIES rogalik_env_check', root.tools.executable('rogalik_env_check', agentKey), undefined);
check('CubeGame dispatch DENIES rogalik_pixel_pipeline', root.tools.executable('rogalik_pixel_pipeline', agentKey), undefined);
check('CubeGame dispatch keeps unrelated global tools', root.tools.executable('rogalik_neighbour_tool', agentKey)?.name, 'rogalik_neighbour_tool');

const rogalikPresetKey = {};
createScope(root, rogalikPresetKey);
const rogalikAgentKey = {};
createScope(root, rogalikAgentKey, { parent: rogalikPresetKey });
check('Rogalik agent still SEES both rogalik tools', names(root.tools.definitions(rogalikAgentKey)), [...ROGALIK_TOOLS, 'rogalik_neighbour_tool'].sort());
check('Rogalik dispatch still allows rogalik_env_check', root.tools.executable('rogalik_env_check', rogalikAgentKey)?.name, 'rogalik_env_check');

await preset.dispose();
const afterDisposeKey = {};
createScope(root, afterDisposeKey, { parent: presetKey });
check('after guard disposal tools are inherited again', names(root.tools.definitions(afterDisposeKey)).includes('rogalik_env_check'), true);

const emptyKey = {};
const emptyPreset = createScope(root, emptyKey);
await emptyPreset.ctx.plugin(guard, { deny: [] }).await();
const emptyAgentKey = {};
createScope(root, emptyAgentKey, { parent: emptyKey });
check('empty deny config is a no-op', names(root.tools.definitions(emptyAgentKey)).includes('rogalik_env_check'), true);
check('normalizeDeny drops duplicates and blanks', guard.normalizeDeny([' a ', '', 'a', 7, 'b']), ['a', 'b']);

const failed = results.filter((entry) => !entry.ok);
console.log(`\n-- probe summary: ${results.length - failed.length}/${results.length} checks passed`);
console.log(`asar: ${asarPath}`);
console.log(`extracted runtime: ${treeRoot}`);

await root.fiber.dispose();

if (!process.env.DSH_PROBE_KEEP && !process.env.DSH_PROBE_TREE) {
  fs.rmSync(treeRoot, { recursive: true, force: true });
}
if (failed.length > 0) process.exitCode = 1;

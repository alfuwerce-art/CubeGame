#!/usr/bin/env node
/**
 * CUBEGAME-DSH-MATERIAL-01 §5/§23 — material tooling inventory and method comparison.
 *
 * The inventory is derived from measurements already made in this workspace (VISION-01 runtime audit,
 * HARDENING-02 material/bake runs) plus the MaterialLab evidence once it exists. Nothing is assumed:
 * a tool is AVAILABLE only when a symbol exists AND a run is recorded; otherwise PARTIAL, MISSING or
 * UNVERIFIED. `blockedBy` records the real obstacle when a run could not happen (e.g. the editor of
 * the pinned project was not running).
 *
 * Usage: node tools/harness/material/tools.mjs [--write]
 */
import fs from 'node:fs';
import path from 'node:path';

const MATERIAL_DIR = path.join(process.cwd(), 'docs', 'agents', 'experience', 'material');
const VISION_DIR = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision');
const SURFACE_DIR = path.join(process.cwd(), 'docs', 'agents', 'experience', 'surface');
const OUT = path.join(MATERIAL_DIR, 'tool_inventory.json');

const readJson = (dir, name) => {
  const file = path.join(dir, name);
  return fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null;
};

/**
 * The owner's tool list (§5) mapped to observable evidence.
 * `evidence` names the file that proves the statement; `status` is recomputed, never stored.
 */
export const TOOL_MATRIX = [
  { id: 'texture-graph-editor', title: 'Texture Graph Editor',
    modules: ['_unreal_texturegraph', '_unreal_texturegrapheditor'],
    executed: null, notes: 'плагин загружен; авторских графов пока нет' },
  { id: 'texture-graph-mcp-toolset', title: 'Texture Graph MCP Toolset',
    toolset: 'TextureGraphToolset.TextureGraphTools',
    tools: ['CreateTextureGraph', 'ListNodeTypes', 'AddNode', 'AddInputParam', 'AddOutput',
      'ConnectPins', 'SetPinValue', 'SetOutputSettings', 'GetGraph', 'GetGraphIssues', 'ExportTextureGraph'],
    executed: null, notes: 'toolset зарегистрирован; вызовы не выполнялись' },
  { id: 'material-editor', title: 'Material Editor', symbols: ['MaterialEditingLibrary'],
    executed: 'surface/materials.json' },
  { id: 'material-functions', title: 'Material Functions', symbols: ['MaterialFunction', 'MaterialFunctionFactoryNew'],
    executed: null, notes: 'классы есть, ни одна функция не создана' },
  { id: 'material-instances', title: 'Material Instances',
    symbols: ['MaterialInstanceConstantFactoryNew', 'MaterialInstanceConstant'],
    executed: null, notes: 'экземпляры не создавались' },
  { id: 'material-layers', title: 'Material Layers', symbols: ['MaterialLayer', 'MaterialLayerBlend'],
    executed: null, notes: 'не проверялось' },
  { id: 'texture-asset-editor', title: 'Texture Asset Editor', symbols: ['TextureFactory', 'Texture2D'],
    executed: 'surface/textures.json' },
  { id: 'uv-editor', title: 'UV Editor', modules: ['_unreal_uveditortools'], executed: null,
    notes: 'UV сделаны box-projection через Geometry Script' },
  { id: 'modeling-tools', title: 'Modeling Tools Editor Mode',
    symbols: ['ModelingObjectsCreationAPI', 'EditorModelingObjectsCreationAPI'], executed: null },
  { id: 'geometry-script', title: 'Geometry Script', toolset: 'GeometryScript_*',
    executed: 'surface/t02_geometry_script.json' },
  { id: 'dynamic-mesh', title: 'Dynamic Mesh', symbols: ['DynamicMesh'], executed: 'surface/t02_geometry_script.json' },
  { id: 'texture-baking', title: 'Texture Baking', executed: 'surface/t08_bake.json' },
  { id: 'nanite-displacement', title: 'Nanite Displacement',
    executed: null, notes: 'скриптовых символов нет; не проверялось' },
  { id: 'python-scripting', title: 'Python Editor Script Plugin', modules: ['_unreal_python'],
    executed: 'surface/t02_geometry_script.json' },
  { id: 'editor-scripting-utilities', title: 'Editor Scripting Utilities',
    modules: ['_unreal_editorscriptingutilities'], executed: 'surface/materials.json' },
  { id: 'official-mcp', title: 'Официальный Unreal MCP',
    toolset: 'editor_toolset.toolsets.python_scripting.PythonScriptingTools',
    executed: 'surface/t02_geometry_script.json' },
];

function materialEvidence() {
  return {
    images: readJson(VISION_DIR, 'dsh_image_path_audit.json'),
    textures: readJson(SURFACE_DIR, 'textures.json'),
    materials: readJson(SURFACE_DIR, 'materials.json'),
    bake: readJson(SURFACE_DIR, 't08_bake.json'),
    tgTools: readJson(MATERIAL_DIR, 'tg_node_types.json'),
    tgPins: readJson(MATERIAL_DIR, 'tg_pins.json'),
    builds: readJson(MATERIAL_DIR, 'tg_build.json'),
    exportRun: readJson(MATERIAL_DIR, 'tg_export.json'),
    lab: readJson(MATERIAL_DIR, 'lab_build.json'),
    functionRun: readJson(MATERIAL_DIR, 'materials_function.json'),
    instancesRun: readJson(MATERIAL_DIR, 'materials_instances.json'),
    masterRun: readJson(MATERIAL_DIR, 'materials_lab.json'),
    comparison: readJson(MATERIAL_DIR, 'comparison.json'),
    critic: readJson(MATERIAL_DIR, 'critic_run.json'),
  };
}

export function buildInventory({ editorRunning = null } = {}) {
  const evidence = materialEvidence();
  const tgNodeTypes = Array.isArray(evidence.tgTools) ? evidence.tgTools : (evidence.tgTools?.nodeTypes ?? []);
  const graphsBuilt = (evidence.builds?.graphs?.length ?? 0);
  const mapsExported = (evidence.exportRun?.exports ?? []).reduce((sum, entry) => sum + (entry.maps?.length ?? 0), 0);
  const functionBuilt = Boolean(evidence.functionRun?.asset) && (evidence.functionRun?.outputCount ?? 0) > 0;
  const instancesBuilt = (evidence.instancesRun?.instances?.length ?? 0);
  const masterBuilt = Boolean(evidence.masterRun?.master?.asset);
  const rows = TOOL_MATRIX.map((entry) => {
    const reasons = [];
    let status = 'UNVERIFIED';
    if (entry.modules) {
      reasons.push(`modules declared: ${entry.modules.join(', ')}`);
      status = 'PARTIAL';
    }
    if (entry.tools) {
      reasons.push(`${entry.tools.length} tools in the registered toolset`);
      status = tgNodeTypes.length > 0 ? 'AVAILABLE' : 'PARTIAL';
    }
    if (entry.symbols) {
      reasons.push(`symbols: ${entry.symbols.join(', ')}`);
      status = 'PARTIAL';
    }
    if (entry.executed) {
      const [folder, file] = entry.executed.split('/');
      const dir = folder === 'surface' ? SURFACE_DIR : MATERIAL_DIR;
      const exists = fs.existsSync(path.join(dir, file));
      reasons.push(exists ? `executed: ${entry.executed}` : `declared run missing: ${entry.executed}`);
      status = exists ? 'AVAILABLE' : 'PARTIAL';
    }
    if (entry.id === 'texture-graph-editor') {
      if (tgNodeTypes.length > 0 && graphsBuilt > 0) {
        status = 'AVAILABLE';
        reasons.push(`${tgNodeTypes.length} node types listed, ${graphsBuilt} graphs built, ${mapsExported} maps exported`);
      } else if (tgNodeTypes.length > 0) {
        status = 'PARTIAL';
        reasons.push(`${tgNodeTypes.length} node types listed, no graph built yet`);
      }
    }
    if (entry.id === 'texture-graph-mcp-toolset') {
      status = graphsBuilt > 0 ? 'AVAILABLE' : 'PARTIAL';
      if (graphsBuilt > 0) reasons.push(`graphs created through the toolset: ${graphsBuilt}`);
    }
    if (entry.id === 'material-editor') {
      status = masterBuilt ? 'AVAILABLE' : status;
      if (masterBuilt) reasons.push(`master material compiled: ${evidence.masterRun.master.asset}`);
    }
    if (entry.id === 'material-functions') {
      status = functionBuilt ? 'AVAILABLE' : 'PARTIAL';
      reasons.push(functionBuilt ? `function built: ${evidence.functionRun.asset}` : 'no function built');
    }
    if (entry.id === 'material-instances') {
      status = instancesBuilt > 0 ? 'AVAILABLE' : 'PARTIAL';
      reasons.push(instancesBuilt > 0 ? `${instancesBuilt} instances created` : 'no instance created');
    }
    if (entry.notes) reasons.push(entry.notes);
    const blockedBy = editorRunning === false && status !== 'AVAILABLE'
      ? 'редактор основного проекта не запущен: вызовы UE невозможны' : null;
    return { id: entry.id, title: entry.title, status, blockedBy, evidence: reasons.join('; ') };
  });
  return {
    generatedAt: new Date().toISOString(),
    editorRunning,
    counts: rows.reduce((acc, row) => {
      acc[row.status] = (acc[row.status] ?? 0) + 1;
      return acc;
    }, {}),
    rows,
    textureGraphNodeTypes: tgNodeTypes.length,
    textureGraphsBuilt: graphsBuilt,
    textureMapsExported: mapsExported,
  };
}

/**
 * Objective comparison of the three production routes on the same control mesh.
 * It reports facts; it never declares a winner on triangle count alone (§17).
 */
export function compareRoutes({ metrics = [], critic = null } = {}) {
  const byRoute = new Map(metrics.map((entry) => [entry.route, entry]));
  const required = ['A-python', 'B-texture-graph', 'C-geometry-bake'];
  const missing = required.filter((route) => !byRoute.has(route));
  const findings = [];
  for (const route of required) {
    const entry = byRoute.get(route);
    if (!entry) {
      findings.push({ id: `missing:${route}`, ok: false, weight: 'error', detail: 'нет измерений маршрута' });
      continue;
    }
    if (!entry.texelDensity || entry.texelDensity <= 0) {
      findings.push({ id: `texel:${route}`, ok: false, weight: 'warning',
        detail: 'не измерена плотность текселей — повторяемость и масштаб не доказаны' });
    }
    if (entry.repeatVisible === true) {
      findings.push({ id: `repeat:${route}`, ok: false, weight: 'major',
        detail: 'видимая повторяемость рисунка на контрольном образце' });
    }
  }
  const criticVerdict = critic?.improvementScore ?? null;
  if (critic === null) {
    findings.push({ id: 'critic', ok: false, weight: 'error', detail: 'нет независимой оценки образцов' });
  }
  const status = missing.length === 0 && critic !== null ? 'COMPARABLE' : 'INCOMPLETE';
  return { status, missing, findings, criticVerdict, routes: metrics };
}

function main() {
  const editorRunning = process.argv.includes('--editor-running')
    ? true
    : process.argv.includes('--editor-closed') ? false : null;
  const inventory = buildInventory({ editorRunning });
  if (process.argv.includes('--write')) {
    fs.mkdirSync(MATERIAL_DIR, { recursive: true });
    fs.writeFileSync(OUT, `${JSON.stringify(inventory, null, 1)}\n`, 'utf8');
  }
  console.log(JSON.stringify({
    counts: inventory.counts,
    textureGraphNodeTypes: inventory.textureGraphNodeTypes,
    rows: inventory.rows.map((row) => `${row.status.padEnd(10)} ${row.id}${row.blockedBy ? ' — ' + row.blockedBy : ''}`),
    out: process.argv.includes('--write') ? path.relative(process.cwd(), OUT) : '(use --write)',
  }, null, 1));
}

if (process.argv[1]?.endsWith('tools.mjs')) main();

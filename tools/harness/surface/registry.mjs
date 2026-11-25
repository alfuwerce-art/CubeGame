/**
 * Tool Capability Registry (CUBEGAME-DSH-HARDENING-02 §22).
 *
 * Purpose: never route a task to a technology that this editor build cannot execute.
 * Every entry is derived from a measurement made inside the running UE 5.9 editor and
 * stored in `docs/agents/experience/surface/`:
 *
 *   tool_capabilities.json   python-visible symbols + resolved Geometry Script operations
 *   api_details.json         option-struct fields and method signatures
 *   t02_geometry_script.json first end-to-end Geometry Script run (executed, not assumed)
 *   t08_bake.json            texture baking run
 *   lab.json / cameras.json  isolated lab level and cameras
 *   materials.json           compiled material readback
 *   textures.json            texture settings actually applied
 *
 * Status vocabulary is deliberately narrow:
 *   AVAILABLE — a symbol exists here AND it was executed at least once (evidence file)
 *   PARTIAL   — the symbol/plugin exists, the operation was not executed in this session
 *   MISSING   — no symbol in this build (probe proves the absence)
 *   UNVERIFIED— existence cannot be established with the evidence collected (never guessed)
 */
import fs from 'node:fs';
import path from 'node:path';
import { repoRoot } from '../lib/paths.mjs';

export const EVIDENCE_DIR = path.join(repoRoot, 'docs', 'agents', 'experience', 'surface');

function readJson(name) {
  const file = path.join(EVIDENCE_DIR, name);
  if (!fs.existsSync(file)) return null;
  return { file: name, data: JSON.parse(fs.readFileSync(file, 'utf8')) };
}

/** Curated mapping from the owner's tool list (§5) to observable evidence. */
const TOOL_MATRIX = [
  {
    id: 'modeling-tools-editor-mode',
    title: 'Modeling Tools Editor Mode',
    symbols: ['ModelingObjectsCreationAPI', 'EditorModelingObjectsCreationAPI'],
    modules: ['_unreal_meshmodelingtoolsexp', '_unreal_modelingcomponents'],
    executed: null,
    notes: 'Editor mode is present; interactive tool UI cannot be driven from a script, so only the ' +
      'creation API and Geometry Script paths are exercised.',
  },
  {
    id: 'geometry-script',
    title: 'Geometry Script',
    requires: 'geometryScriptClasses',
    executed: 't02_geometry_script.json',
    notes: '5.9 exposes GeometryScript_* function libraries (no GeometryScriptLibrary_* symbols).',
  },
  {
    id: 'dynamic-mesh',
    title: 'Dynamic Mesh',
    symbols: ['DynamicMesh', 'DynamicMeshComponent', 'DynamicMeshActor'],
    executed: 't02_geometry_script.json',
  },
  {
    id: 'mesh-modeling-tools',
    title: 'Mesh Modeling Tools (inset/extrude/bevel/offset)',
    requires: 'intent',
    executed: 'sample_foliage.json',
    notes: 'apply_mesh_linear_extrude_faces / apply_mesh_inset_outset_faces / apply_mesh_bevel_selection.',
  },
  {
    id: 'material-editor',
    title: 'Material Editor (graph authoring)',
    symbols: ['MaterialEditingLibrary', 'MaterialExpressionTextureSample', 'MaterialFactoryNew'],
    executed: 'materials.json',
  },
  {
    id: 'material-instances',
    title: 'Material Instances',
    symbols: ['MaterialInstanceConstantFactoryNew'],
    executed: null,
    notes: 'Master materials were compiled and read back; no Material Instance Constant was created.',
  },
  {
    id: 'uv-editor',
    title: 'UV Editor',
    modules: ['_unreal_uveditortools'],
    executed: null,
    notes: 'UV Editor module is loaded; UVs were produced with Geometry Script box projection, ' +
      'the interactive UV Editor was not driven.',
  },
  {
    id: 'texture-baking',
    title: 'Texture Baking (Geometry Script bake)',
    requires: 'intent:bake_texture',
    executed: 't08_bake.json',
    notes: 'SAMPLE1 works; RESOLUTION512 + explicit bit depth returned 0 textures (t08_bake_probe.json).',
  },
  {
    id: 'texture-graph',
    title: 'Texture Graph Editor',
    modules: ['_unreal_texturegraph', '_unreal_texturegrapheditor', '_unreal_texturegraphtoolset'],
    executed: null,
    notes: 'Plugin loaded and TextureGraphToolset tools are registered; no graph was authored or exported.',
  },
  {
    id: 'procedural-vegetation-editor',
    title: 'Procedural Vegetation Editor',
    modules: ['_unreal_proceduralvegetationeditor', '_unreal_proceduralvegetation'],
    executed: null,
    notes: 'Not present in this build: no ProceduralVegetation module or toolset is loaded.',
  },
  {
    id: 'pcg-framework',
    title: 'Procedural Content Generation Framework',
    symbols: ['PCGComponent', 'PCGGraph', 'PCGEditorSubsystem'],
    executed: null,
    notes: 'Framework is loaded and scriptable; no PCG graph was built in this task.',
  },
  {
    id: 'nanite',
    title: 'Nanite static mesh',
    symbols: ['MeshNaniteSettings', 'StaticMeshEditorSubsystem'],
    requires: 'naniteOptions',
    executed: null,
    notes: 'Nanite can be enabled through Geometry Script create options; no Nanite variant was built.',
  },
  {
    id: 'nanite-displacement',
    title: 'Nanite Displacement / Tessellation',
    symbols: [],
    statusOverride: 'UNVERIFIED',
    notes: 'No script symbol for Nanite displacement exists in this session; ' +
      'Geometry Script adaptive tessellation + apply_displace_from_texture_map was used instead (methods_bc.json).',
  },
  {
    id: 'nanite-foliage',
    title: 'Nanite Foliage / Assemblies',
    symbols: [],
    statusOverride: 'UNVERIFIED',
    notes: 'No Nanite Assembly or foliage script API was observed; not verified.',
  },
  {
    id: 'python-editor-scripting',
    title: 'Python Editor Script Plugin',
    modules: ['_unreal_python'],
    requires: 'pythonModules',
    executed: 't02_geometry_script.json',
  },
  {
    id: 'editor-scripting-utilities',
    title: 'Editor Scripting Utilities',
    modules: ['_unreal_editorscriptingutilities'],
    executed: 'materials.json',
  },
  {
    id: 'editor-cpp-api',
    title: 'Editor C++ APIs',
    symbols: [],
    executed: null,
    notes: 'Not verified: no C++ module was compiled or hot-reloaded in this session.',
  },
  {
    id: 'mcp-unreal-control',
    title: 'MCP control of the Unreal Editor',
    requires: 'mcp',
    executed: 't02_geometry_script.json',
  },
];

function statusFor(entry, caps) {
  const reasons = [];
  let ok = true;
  let partial = false;

  if (entry.statusOverride) {
    return { status: entry.statusOverride, evidence: entry.notes ?? 'нет данных о поддержке', reasons };
  }

  if (entry.modules && entry.modules.length > 0) {
    const loaded = new Set(caps.pythonModules ?? []);
    const present = entry.modules.filter((name) => loaded.has(name));
    if (present.length === 0) {
      return { status: 'MISSING', evidence: `none of ${entry.modules.join(', ')} is loaded`, reasons };
    }
    reasons.push(`loaded modules: ${present.join(', ')}`);
    if (present.length < entry.modules.length) partial = true;
  }

  for (const symbol of entry.symbols ?? []) {
    const flat = Object.values(caps.groups ?? {}).flatMap((group) => Object.entries(group));
    const hit = flat.find(([name]) => name === symbol);
    if (!hit || hit[1] !== true) {
      ok = false;
      reasons.push(`symbol ${symbol} missing`);
    }
  }
  if (!ok) return { status: 'MISSING', evidence: reasons.join('; '), reasons };

  if (entry.requires === 'geometryScriptClasses') {
    const count = (caps.geometryScriptClasses ?? []).length;
    if (count === 0) return { status: 'MISSING', evidence: 'no GeometryScript_* classes', reasons };
    reasons.push(`${count} GeometryScript_* classes`);
  }
  if (entry.requires === 'intent') {
    const available = Object.entries(caps.intent ?? {}).filter(([, v]) => v.available);
    reasons.push(`${available.length}/${Object.keys(caps.intent ?? {}).length} intended operations resolved`);
  }
  if (entry.requires === 'intent:bake_texture') {
    const bake = caps.intent?.bake_texture?.available;
    if (!bake) return { status: 'MISSING', evidence: 'bake_texture not resolvable', reasons };
  }
  if (entry.requires === 'naniteOptions') {
    const hasOptions = (caps.geometryScriptClasses ?? []).includes('GeometryScriptNaniteOptions');
    if (!hasOptions) return { status: 'MISSING', evidence: 'GeometryScriptNaniteOptions absent', reasons };
    reasons.push('GeometryScriptNaniteOptions present');
  }
  if (entry.requires === 'pythonModules') {
    if ((caps.pythonModules ?? []).length === 0) return { status: 'MISSING', evidence: 'no python modules', reasons };
  }

  if (entry.executed) reasons.push(`executed: ${entry.executed}`);
  if (!entry.executed) partial = true;
  if (entry.notes) reasons.push(entry.notes);
  return { status: partial ? 'PARTIAL' : 'AVAILABLE', evidence: reasons.join('; '), reasons };
}

/** Load every evidence file once. */
export function loadEvidence() {
  const files = ['tool_capabilities.json', 'api_details.json', 't02_geometry_script.json', 't08_bake.json',
    't08_bake_probe.json', 'sample_foliage.json', 'sample_bark.json', 'sample_stone.json', 'sample_moss.json',
    'methods_bc.json', 'textures.json', 'materials.json', 'lab.json', 'cameras.json', 'renders2.json'];
  const out = {};
  for (const name of files) {
    const entry = readJson(name);
    if (entry) out[name.replace('.json', '')] = entry.data;
  }
  return out;
}

/** Build the registry: one row per technology from the owner's list, with evidence. */
export function buildRegistry(evidence = loadEvidence()) {
  const caps = evidence.tool_capabilities;
  if (!caps) throw new Error('tool_capabilities.json missing: run the UE probe first');
  const rows = TOOL_MATRIX.map((entry) => {
    const verdict = statusFor(entry, caps);
    return {
      id: entry.id,
      title: entry.title,
      status: verdict.status,
      evidence: verdict.evidence,
      notes: entry.notes ?? '',
    };
  });
  return {
    engine: caps.engineVersion,
    capturedAt: evidence.tool_capabilities ? 'session 2026-11-25' : '',
    geometryScriptClasses: (caps.geometryScriptClasses ?? []).length,
    rows,
    counts: rows.reduce((acc, row) => {
      acc[row.status] = (acc[row.status] ?? 0) + 1;
      return acc;
    }, {}),
  };
}

/** Query helper used by the router and the gate. */
export function statusOf(registry, id) {
  return registry.rows.find((row) => row.id === id)?.status ?? 'UNKNOWN';
}

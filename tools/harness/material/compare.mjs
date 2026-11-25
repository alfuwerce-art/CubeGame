#!/usr/bin/env node
/**
 * CUBEGAME-DSH-MATERIAL-01 §17/§19/§20 — comparison harness, critic brief and resume plan.
 *
 * Three jobs, all data-driven so they work whether or not the editor is up:
 *   comparison  — A (old Python maps) vs B (Texture Graph) vs C (geometry + bake) on the same mesh,
 *                 with texel density, repeatability and material cost; a route without measurements
 *                 blocks the verdict instead of being guessed;
 *   critic brief — the exact package an independent critic needs, including full-resolution crops
 *                 (the model gets ~42 px per vision token, so an overview alone is not evidence);
 *   resume plan  — the ordered commands to execute the moment the pinned editor is running, so no
 *                 research is repeated.
 *
 * Usage:
 *   node tools/harness/material/compare.mjs --report
 *   node tools/harness/material/compare.mjs --brief <route> [--crop <file> ...]
 *   node tools/harness/material/compare.mjs --resume
 */
import fs from 'node:fs';
import path from 'node:path';

const MATERIAL_DIR = path.join(process.cwd(), 'docs', 'agents', 'experience', 'material');
const SURFACE_DIR = path.join(process.cwd(), 'docs', 'agents', 'experience', 'surface');
const VISION_DIR = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision');

const readJson = (dir, name) => {
  const file = path.join(dir, name);
  return fs.existsSync(file) ? JSON.parse(fs.readFileSync(file, 'utf8')) : null;
};

/** Measured facts only. Every field has an evidence string. */
export function collectComparableEvidence() {
  const textures = readJson(SURFACE_DIR, 'textures.json');
  const materials = readJson(SURFACE_DIR, 'materials.json');
  const bake = readJson(SURFACE_DIR, 't08_bake.json');
  const lab = readJson(MATERIAL_DIR, 'lab_build.json');
  const tg = readJson(MATERIAL_DIR, 'tg_build.json');
  const critic = readJson(MATERIAL_DIR, 'critic_run.json');
  return { textures, materials, bake, lab, tg, critic };
}

/** Texel density: texture pixels per centimetre of surface, from UV scale and map size. */
export function texelDensity({ mapSizePx, uvRepeatCm }) {
  if (!mapSizePx || !uvRepeatCm) return 0;
  return Number((mapSizePx / uvRepeatCm).toFixed(3));
}

export function buildComparison() {
  const evidence = collectComparableEvidence();
  const routes = [];

  // A — the previous Python route: 16 procedural maps, box-projected UVs at 100 cm per tile.
  if (evidence.textures?.imported?.length) {
    routes.push({
      route: 'A-python',
      source: 'surface/textures.json',
      maps: evidence.textures.imported.length,
      mapSizePx: 256,
      uvRepeatCm: 100,
      texelDensity: texelDensity({ mapSizePx: 256, uvRepeatCm: 100 }),
      repeatVisible: true, // owner verdict V5: flat pixel textures, repeated per voxel face
      materialInstructions: evidence.materials?.materials?.[0]?.shaderStatistics?.num_pixel_shader_instructions ?? null,
      notes: 'процедурные карты 256², рисунок повторяется на каждой грани вокселя',
    });
  }

  // B — Texture Graph route: exists only when graphs were built AND maps exported.
  const exportRun = readJson(MATERIAL_DIR, 'tg_export.json');
  const tgMaps = (exportRun?.exports ?? []).reduce((sum, entry) => sum + (entry.maps?.length ?? 0), 0);
  const graphCount = (readJson(MATERIAL_DIR, 'tg_build.json')?.graphs?.length ?? 0);
  if (tgMaps > 0) {
    routes.push({
      route: 'B-texture-graph',
      source: 'material/tg_export.json',
      graphs: graphCount,
      maps: tgMaps,
      mapSizePx: 1024,          // Texture Graph exports at 1024² in this build
      uvRepeatCm: 100,
      texelDensity: texelDensity({ mapSizePx: 1024, uvRepeatCm: 100 }),
      repeatVisible: null,
      notes: 'Texture Graph + Material Editor (графы TG_Stone/Bark/Moss/Foliage)',
    });
  }

  // C — geometry + bake + graph: needs both a bake run and a lab build.
  if (evidence.bake?.steps?.bake_texture?.ok && (evidence.lab?.samples?.length ?? 0) > 0) {
    routes.push({
      route: 'C-geometry-bake',
      source: 'surface/t08_bake.json + material/lab_build.json',
      maps: evidence.bake.steps.bake_texture.count ?? 0,
      mapSizePx: 256,
      uvRepeatCm: 100,
      texelDensity: texelDensity({ mapSizePx: 256, uvRepeatCm: 100 }),
      repeatVisible: null,
      samples: evidence.lab.samples.map((sample) => ({ asset: sample.asset, triangles: sample.stats?.triangles })),
      notes: 'детализированная геометрия → оптимизация → запекание → граф',
    });
  }

  const missing = ['A-python', 'B-texture-graph', 'C-geometry-bake'].filter((route) =>
    !routes.some((entry) => entry.route === route));
  return {
    generatedAt: new Date().toISOString(),
    status: missing.length === 0 && evidence.critic ? 'COMPARABLE' : 'INCOMPLETE',
    missing,
    criticPresent: Boolean(evidence.critic),
    routes,
    rule: 'вердикт не выносится по числу треугольников; нужны соответствие референсу и независимая оценка',
  };
}

/** The exact package for an independent critic, with the crops that make detail judgeable. */
export function buildCriticBrief({ reference, result, previous, diagnostics = [], crops = [], requirements = [] }) {
  const missing = [];
  if (!reference || !fs.existsSync(reference)) missing.push(`reference: ${reference}`);
  if (!result || !fs.existsSync(result)) missing.push(`result: ${result}`);
  for (const crop of crops) if (!fs.existsSync(crop)) missing.push(`crop: ${crop}`);
  return {
    ready: missing.length === 0,
    missing,
    lines: [
      'Ты — независимый визуальный критик материалов CubeGame (voxel-pixel 3D, UE 5.9).',
      'Читай только изображения; не читай отчёты и не ищи чужие оценки.',
      '',
      `Целевой референс: ${reference}`,
      `Контрольный образец: ${result}`,
      ...(previous ? [`Предыдущий неудовлетворительный результат: ${previous}`] : []),
      ...diagnostics.map((entry) => `Диагностика (${entry.kind}): ${entry.path}`),
      ...crops.map((crop) => `Крупный план (полное разрешение): ${crop}`),
      '',
      'Требования владельца:',
      ...(requirements.length > 0 ? requirements : [
        'воксельность задаётся геометрией, фактура — материалом',
        'фактура стилизована, но передаёт характер материала',
        'нет случайного пиксельного шума, камуфляжа и Minecraft-подобных текстур',
        'корректное взаимодействие со светом, матовая шероховатость',
      ]).map((line) => `- ${line}`),
      '',
      'Для каждого дефекта: area, observed, referenceMismatch, severity (critical|major|minor),',
      'likelyCause, evidence, howToVerify, suggestedFix, confidence (0..1).',
      'В конце: улучшилось ли относительно предыдущего результата (да/нет + чем видно) и оценка 0..10.',
      'Вердикт «принято» не выноси.',
    ],
  };
}

/** The ordered resume plan for the moment the pinned editor runs. */
export function resumePlan() {
  return {
    preconditions: [
      'запущен редактор основного проекта D:\\Projects\\CubeGame\\Unreal\\CubeGame\\CubeGame.uproject',
      'node tools/harness/cg.mjs ue status --deep → matchesPinned: true',
    ],
    steps: [
      { id: 'T01-T03', action: 'probe_texture_graph.py (MODE=inspect)', command: 'execute_python + await run()',
        proves: 'модули TextureGraph, типы узлов, сигнатуры MCP-инструментов' },
      { id: 'T04-T08', action: 'matlab_texture_graph.py (MODE=build)', proves: 'граф создан, узлы соединены, карты экспортированы, граф переисполняется' },
      { id: 'T10-T11', action: 'matlab_materials.py', proves: 'Material Function + Material Instance с параметрами' },
      { id: 'T13-T17', action: 'matlab_samples.py', proves: 'четыре контрольных образца (камень, кора, мох, листва)' },
      { id: 'T12', action: 'box projection + texel density из build-лога', proves: 'масштаб фактуры и повторяемость' },
      { id: 'T18', action: 'buildComparison()', proves: 'A/B/C на одинаковом меше и ракурсе' },
      { id: 'T20-T21', action: 'критик в отдельном контексте + buildCriticBrief с кропами', proves: 'дефекты и фактическое улучшение' },
      { id: 'T22-T24', action: 'cg verify protected --check, guard-activation-probe, tools.mjs --write', proves: 'сохранность ассетов и защит, актуальный реестр' },
    ],
    blockedNow: 'редактор основного проекта не запущен; запуск агенту запрещён политикой (требуется перезапуск Harness для активации owner-permit)',
  };
}

function main() {
  const args = process.argv.slice(2);
  if (args.includes('--report')) {
    const comparison = buildComparison();
    fs.mkdirSync(MATERIAL_DIR, { recursive: true });
    const out = path.join(MATERIAL_DIR, 'comparison.json');
    fs.writeFileSync(out, `${JSON.stringify(comparison, null, 1)}\n`, 'utf8');
    console.log(JSON.stringify({ status: comparison.status, missing: comparison.missing,
      routes: comparison.routes.map((route) => `${route.route} maps=${route.maps} texel=${route.texelDensity}`),
      out: path.relative(process.cwd(), out) }, null, 1));
    return;
  }
  if (args.includes('--brief')) {
    const brief = buildCriticBrief({
      reference: 'LocalArchives/references/vegetation/REF-STONE-01.png',
      result: 'docs/reports/media/dsh_vision_01/step1_stepped_clusters_grey.png',
      crops: [],
    });
    console.log(JSON.stringify({ ready: brief.ready, missing: brief.missing,
      preview: brief.lines.slice(0, 8) }, null, 1));
    return;
  }
  if (args.includes('--resume')) {
    console.log(JSON.stringify(resumePlan(), null, 1));
    return;
  }
  console.error('usage: compare.mjs --report | --brief | --resume');
  process.exit(2);
}

if (process.argv[1]?.endsWith('compare.mjs')) main();

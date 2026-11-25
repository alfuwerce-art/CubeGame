#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §8 — Visual Reference Registry.
 *
 * Scans the owner's local reference directory (never published), records a stable id, sha256,
 * purpose, category, version, status and the owner's requirements for every image, and reports
 * which *named* references the owner asked about but that are absent. It never copies images and
 * never invents content for a missing file.
 *
 * Usage: node tools/harness/vision/registry.mjs [--write]
 * Output (with --write): docs/agents/experience/vision/reference-registry.json
 */
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

const REF_ROOT = path.join(process.cwd(), 'LocalArchives', 'references');
const EXTERNAL_ROOT = 'D:\\Projects\\референсы для CudeGame';
const OUT = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision', 'reference-registry.json');

/** Owner-named references from the task; presence is checked, content is never guessed. */
export const EXPECTED = [
  { id: 'REF-TAMALA-VILLAGE', label: 'Tamala Village на закате', category: 'environment', status: 'MISSING' },
  { id: 'REF-WATER-ENV', label: 'Окружение с водоёмом', category: 'environment', status: 'TARGET' },
  { id: 'REF-CHARACTER-CREATION', label: 'Экран создания персонажа', category: 'ui', status: 'MISSING' },
  { id: 'REF-GAME-LOOK-01', label: 'Общий вид игры (внешний каталог владельца)', category: 'environment', status: 'TARGET' },
  { id: 'REF-FOLIAGE-01', label: 'Крупный план объёмной листвы', category: 'vegetation', status: 'TARGET' },
  { id: 'REF-BARK-01', label: 'Уточнённый референс коры', category: 'vegetation', status: 'TARGET' },
  { id: 'REF-STONE-01', label: 'Уточнённый референс камня', category: 'vegetation', status: 'TARGET' },
  { id: 'REF-MOSS-01', label: 'Уточнённый референс мха', category: 'vegetation', status: 'TARGET' },
  { id: 'REF-TREE-SHEET-01', label: 'Модель дерева, 5 ракурсов', category: 'vegetation', status: 'ACCEPTED_FORM' },
];

const PURPOSE = {
  'REF-GAME-LOOK-01': {
    purpose: 'общий вид игры: воксельные деревья с висячими листовыми прядями, террасы камня с мхом, вода с солнечной дорожкой, цветы',
    requirements: [
      'плотные лопастные кластеры с висячими цепочками листьев',
      'глубокие полости и контактные тени внутри кроны',
      'тональность задаётся светом: тёплые верхние грани, тёмные провалы',
      'камень — блоки с фаской, мох — мягкие подушки по кромкам',
    ],
    relatedAssets: ['SM_CG_GL_Tree_Broadleaf_01_Merged'],
  },
  'REF-FOLIAGE-01': {
    purpose: 'строение листовых групп: лопастные листья, слои, глубина, палитра зелёных',
    requirements: [
      'лист читается отдельным силуэтом, а не пятном',
      'листовые группы объёмные и перекрываются слоями',
      'палитра зелёных сдержанная, без камуфляжных контрастов',
    ],
    relatedAssets: ['SM_CG_GL_Tree_Broadleaf_01_Merged'],
  },
  'REF-BARK-01': {
    purpose: 'продольные древесные сегменты, фаски, неглубокие борозды, приглушённые коричневые оттенки',
    requirements: [
      'кора — крупные сегменты с фаской, не вертикальные полосы',
      'борозды неглубокие и угловатые, без оранжевой мозаики',
      'коричневый приглушённый, без пиксельного шума',
    ],
    relatedAssets: ['SM_CG_GL_Tree_Broadleaf_01_Merged'],
  },
  'REF-STONE-01': {
    purpose: 'крупные плоскости, фаски, сколы, трещины, сдержанная серая палитра',
    requirements: [
      'сколы геометрией, мелкие трещины материалом',
      'матовая шероховатая поверхность',
      'никакой сетки цветных квадратов',
    ],
    relatedAssets: ['SM_CG_GL_Tree_Broadleaf_01_Rocks'],
  },
  'REF-MOSS-01': {
    purpose: 'подушки, неравномерная высота, перекрытие края камня, яркая зелень',
    requirements: [
      'мох — отдельный слой с объёмом, не зелёный цвет поверхности',
      'граница слоя читается',
      'не тысячи отдельных объектов',
    ],
    relatedAssets: ['SM_CG_GL_Tree_Broadleaf_01_Merged'],
  },
  'REF-TREE-SHEET-01': {
    purpose: 'общая форма, пропорции, силуэт кроны, характер ствола и корней',
    requirements: ['крупная форма принята владельцем и не переделывается без указания'],
    relatedAssets: ['SM_CG_GL_Tree_Broadleaf_01_Merged'],
  },
};

function sha256(file) {
  return crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
}

function pngSize(file) {
  // Read only the 24-byte PNG signature/IHDR head; no full decode, no library.
  const fd = fs.openSync(file, 'r');
  const header = Buffer.alloc(24);
  fs.readSync(fd, header, 0, 24, 0);
  fs.closeSync(fd);
  if (header.length < 24 || header[0] !== 0x89) return null;
  return { width: header.readUInt32BE(16), height: header.readUInt32BE(20) };
}

/** References outside the repository (owner's local folder): read-only, never published. */
export function scanExternal() {
  const found = [];
  if (!fs.existsSync(EXTERNAL_ROOT)) return found;
  const walk = (dir, depth = 0) => {
    if (depth > 3) return;
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        walk(full, depth + 1);
        continue;
      }
      if (!/\.(png|jpe?g|webp)$/i.test(entry.name)) continue;
      const isGameLook = /чистый референс/i.test(entry.name);
      const isWater = /вода|water|рассвет/i.test(entry.name);
      const baseId = isGameLook ? 'REF-GAME-LOOK-01' : isWater ? 'REF-WATER-ENV' : null;
      const explicitDup = /чистый референс\.png$/i.test(entry.name) && !/игры/i.test(entry.name);
      found.push({
        id: baseId ? (explicitDup ? 'REF-GAME-LOOK-02' : baseId)
          : `EXT-${path.basename(entry.name, path.extname(entry.name)).replace(/[^\wа-яА-Я-]+/g, '-').slice(0, 40)}`,
        label: entry.name,
        category: path.basename(path.dirname(full)),
        path: full,
        external: true,
        published: false,
        sha256: sha256(full),
        bytes: fs.statSync(full).size,
        size: pngSize(full),
        version: 'v1',
        status: isGameLook || isWater ? 'TARGET' : 'CANDIDATE',
        purpose: isGameLook
          ? 'общий вид игры (внешний каталог владельца): деревья, вода, камень, мох, цветы'
          : isWater ? 'окружение с водоёмом / рассвет' : 'материал владельца, назначение уточняется',
        requirements: PURPOSE['REF-GAME-LOOK-01']?.requirements ?? [],
        relatedAssets: [],
        ownerNotes: 'внешний каталог владельца: не копировать, не публиковать',
      });
    }
  };
  walk(EXTERNAL_ROOT);
  return found;
}

export function scanReferences() {
  const found = [];
  if (!fs.existsSync(REF_ROOT)) return { root: REF_ROOT, found, missing: EXPECTED };
  const walk = (dir) => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        walk(full);
        continue;
      }
      if (!/\.(png|jpe?g|webp)$/i.test(entry.name)) continue;
      const id = path.basename(entry.name, path.extname(entry.name));
      const meta = PURPOSE[id] ?? {};
      found.push({
        id,
        label: EXPECTED.find((entry2) => entry2.id === id)?.label ?? id,
        category: path.basename(path.dirname(full)),
        path: path.relative(process.cwd(), full).replace(/\\/g, '/'),
        external: false,
        published: false,
        sha256: sha256(full),
        bytes: fs.statSync(full).size,
        size: pngSize(full),
        version: 'v1',
        status: EXPECTED.find((entry2) => entry2.id === id)?.status ?? 'CANDIDATE',
        purpose: meta.purpose ?? '',
        requirements: meta.requirements ?? [],
        relatedAssets: meta.relatedAssets ?? [],
        ownerNotes: 'локальный каталог: в GitHub не публикуется (AGENTS.md)',
      });
    }
  };
  walk(REF_ROOT);
  const missing = EXPECTED.filter((entry) => !found.some((file) => file.id === entry.id));
  return { root: path.relative(process.cwd(), REF_ROOT).replace(/\\/g, '/'), found, missing };
}

export function buildRegistry() {
  const scan = scanReferences();
  const external = scanExternal();
  const all = [...scan.found, ...external];
  const missing = EXPECTED.filter((entry) => !all.some((file) => file.id === entry.id));
  return {
    generatedAt: new Date().toISOString(),
    root: scan.root,
    externalRoot: fs.existsSync(EXTERNAL_ROOT) ? EXTERNAL_ROOT : null,
    published: false,
    referenceCount: all.length,
    repositoryReferences: scan.found.length,
    externalReferences: external.length,
    references: all,
    expectedButMissing: missing,
    note: 'Отсутствующие референсы перечислены по именам владельца; их содержание не выдумывается. Внешние файлы не копируются и не публикуются.',
  };
}

function main() {
  const registry = buildRegistry();
  if (process.argv.includes('--write')) {
    fs.mkdirSync(path.dirname(OUT), { recursive: true });
    fs.writeFileSync(OUT, `${JSON.stringify(registry, null, 1)}\n`, 'utf8');
  }
  console.log(JSON.stringify({
    root: registry.root,
    referenceCount: registry.referenceCount,
    ids: registry.references.map((entry) => `${entry.id}${entry.size ? ` ${entry.size.width}x${entry.size.height}` : ''}`),
    missing: registry.expectedButMissing.map((entry) => `${entry.id} (${entry.label})`),
    out: process.argv.includes('--write') ? path.relative(process.cwd(), OUT) : '(not written, use --write)',
  }, null, 1));
}

if (process.argv[1]?.endsWith('registry.mjs')) main();

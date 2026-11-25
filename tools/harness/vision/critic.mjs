#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §15/§18 — Visual Critic protocol and Correction Planner.
 *
 * The critic must run in a separate context, must not receive the executor's self-assessment, and
 * must return a fixed defect schema. The planner turns one defect into *candidate causes* that
 * are checked before any fix is chosen, and it refuses fixes that contradict the cause class
 * (no base-colour fixes for geometry defects, no geometry rewrites for texture defects).
 *
 * Nothing here decides art: it structures the loop and blocks the known wrong turns.
 */

/** Defect classes we have actually observed, with their diagnostic order and banned fixes. */
export const DEFECT_CLASSES = {
  'flat-relief': {
    label: 'листва/поверхность выглядит плоской, рельеф не читается',
    candidateCauses: [
      'рельеф вообще не создан в геометрии (только карта нормалей)',
      'элементы слишком тонкие относительно размера (толщина < 1/4 размера)',
      'элементы повёрнуты случайно и разрушают осевую воксельную логику',
      'детали слишком мелкие и превращаются в шум на игровой дистанции',
      'один плоский элемент на группу вместо ступенчатой группы из нескольких',
    ],
    diagnostics: [
      { id: 'mono-capture', how: 'кадр той же геометрии с однотонным серым материалом без normal map' },
      { id: 'wireframe', how: 'режим Wireframe: видно ли ступени/толщину' },
      { id: 'silhouette-diff', how: 'сравнение силуэта до и после детализации (валидатор cg surface validate)' },
      { id: 'element-scale', how: 'измерить размер и толщину элемента в пикселях кадра и в сантиметрах' },
    ],
    methods: {
      geometry: [
        'Geometry Script: осевые ступенчатые группы (append_box с кратными смещениями), без случайного поворота',
        'inset + linear extrude по граням блока; bevel только на крупных сегментах',
        'boolean только для врезов, не для выступов',
      ],
      banned: ['увеличение силы normal map', 'повышение контраста base color', 'добавление шума'],
    },
  },
  'painted-pattern': {
    label: 'рисунок материала читается как камуфляж/пятна',
    candidateCauses: [
      'структура живёт в base color, а не в геометрии',
      'контраст палитры слишком высокий для стиля',
      'масштаб пятна крупнее читаемого листа (пятно ~30 см при листе ~8 см)',
      'палитра взята не из референса (насыщенность/светлота не те)',
    ],
    diagnostics: [
      { id: 'basecolor-capture', how: 'кадр Base Color: структура видна без освещения?' },
      { id: 'map-histogram', how: 'разброс яркости и число цветовых кластеров в карте' },
      { id: 'tile-crops', how: 'фрагменты 256×256 из карты: масштаб пятна относительно листа' },
      { id: 'reference-palette', how: 'сравнение палитры с REF-FOLIAGE-01: hue/value диапазоны' },
    ],
    methods: {
      texture: [
        'снизить контраст base color до ±12% вокруг основного тона',
        'перенести структуру листа в геометрию, оставив в карте только мелкую фактуру',
        'палитру строить по референсу: тёмно-зелёный/средний/светло-жёлто-зелёный',
      ],
      banned: ['нарезка освещённого референса', 'повышение резкости/шума', 'TF_NEAREST вместо фильтрации'],
    },
  },
  'pixel-mosaic': {
    label: 'поверхность выглядит как сетка/мозаика пикселей',
    candidateCauses: [
      'карта нарисована блочным шумом без структуры материала',
      'разрешение карты не согласовано с UV-масштабом (тексель крупнее детали)',
      'нормали/шероховатость не согласованы с рисунком',
    ],
    diagnostics: [
      { id: 'texel-density', how: 'пиксели карты на сантиметр поверхности при текущем UV' },
      { id: 'roughness-capture', how: 'кадр Roughness: мозаика есть и там?' },
    ],
    methods: {
      texture: ['построить карту от структурной функции (кора: продольные борозды; камень: пласты)',
        'согласовать UV-масштаб с размером элемента', 'нормали из карты высоты'],
      banned: ['случайный шум', 'апскейл nearest'],
    },
  },
  'normalmap-hides-flat': {
    label: 'normal map имитирует объём на плоской геометрии',
    candidateCauses: ['заявленный рельеф существует только в карте', 'силуэт не меняется после «детализации»'],
    diagnostics: [
      { id: 'mono-capture', how: 'однотонный материал без normal map' },
      { id: 'silhouette-diff', how: 'изменение силуэта в % (ожидается > 0.5% при реальном рельефе)' },
    ],
    methods: {
      geometry: ['создать реальный рельеф Geometry Script', 'проверить выступ/врез по треугольникам'],
      banned: ['усиление normal map', 'добавление AO-карты вместо геометрии'],
    },
  },
  'lighting-confusion': {
    label: 'эффект объясняется освещением, а не материалом/геометрией',
    candidateCauses: ['съёмка в разном свете', 'экспозиция плавает', 'AO запечён в base color'],
    diagnostics: [
      { id: 'unlit-capture', how: 'Unlit/Base Color кадр' },
      { id: 'same-light-pair', how: 'два варианта в одном свете и ракурсе' },
    ],
    methods: {
      diagnostics: ['снимать пары в одинаковом свете', 'не менять игровое освещение ради кадра'],
      banned: ['правка игровых карт света', 'глобальная экспозиция ради красивого кадра'],
    },
  },
};

/** Build the brief for an independent critic context (subagent). */
export function buildCriticBrief({ reference, result, previous, requirements, diagnostics = [], defectIds = [] }) {
  return [
    'Ты — независимый визуальный критик результата CubeGame. Не читай отчёты и не ищи чужие оценки.',
    'Прочитай изображения инструментом read_image и опиши только то, что видно.',
    '',
    'Изображения:',
    `- целевой референс: ${reference}`,
    `- проверяемый результат: ${result}`,
    ...(previous ? [`- предыдущая версия результата: ${previous}`] : []),
    ...diagnostics.map((entry) => `- диагностический кадр (${entry.kind}): ${entry.path}`),
    '',
    'Обязательные художественные требования:',
    ...requirements.map((line) => `- ${line}`),
    '',
    'Для каждого дефекта верни строго поля: area, observed, referenceMismatch, severity (critical|major|minor),',
    'likelyCause, evidence, howToVerify, suggestedFix, confidence (0..1).',
    'Отдельно ответь: читается ли объём как геометрия или как рисунок; что совпадает с референсом;',
    'есть ли камуфляж или пиксельная мозаика. Если изображение недоступно — скажи прямо.',
    defectIds.length ? `Обрати внимание на классы: ${defectIds.join(', ')}` : '',
  ].filter(Boolean).join('\n');
}

const REQUIRED_FIELDS = ['area', 'observed', 'referenceMismatch', 'severity', 'likelyCause', 'evidence', 'howToVerify', 'suggestedFix', 'confidence'];

/** Parse a critic answer into defects and report what is missing (never invent fields). */
export function parseCriticReport(text) {
  const blocks = String(text ?? '').split(/\n(?=\s*(?:[-*]\s*)?(?:area|область)\s*[:：])/i).filter((block) => /area|область/i.test(block));
  const defects = [];
  const problems = [];
  for (const block of blocks) {
    const defect = {};
    for (const field of REQUIRED_FIELDS) {
      const patterns = {
        area: /(?:area|область)\s*[:：]\s*(.+)/i,
        observed: /(?:observed|наблюдаем\w*)\s*[:：]\s*(.+)/i,
        referenceMismatch: /(?:referenceMismatch|несоответств\w*)\s*[:：]\s*(.+)/i,
        severity: /(?:severity|серьёзност\w*)\s*[:：]\s*(.+)/i,
        likelyCause: /(?:likelyCause|причин\w*)\s*[:：]\s*(.+)/i,
        evidence: /(?:evidence|доказательств\w*)\s*[:：]\s*(.+)/i,
        howToVerify: /(?:howToVerify|как проверить)\s*[:：]\s*(.+)/i,
        suggestedFix: /(?:suggestedFix|исправлени\w*)\s*[:：]\s*(.+)/i,
        confidence: /(?:confidence|уверенност\w*)\s*[:：]\s*([0-9.]+)/i,
      };
      const match = block.match(patterns[field]);
      if (match) defect[field] = field === 'confidence' ? Number(match[1]) : match[1].trim();
    }
    const missing = REQUIRED_FIELDS.filter((field) => defect[field] === undefined);
    if (missing.length > 0) problems.push({ missing, area: defect.area ?? null });
    defects.push(defect);
  }
  const severity = { critical: 3, major: 2, minor: 1 };
  const worst = defects.reduce((best, defect) => Math.max(best, severity[String(defect.severity).toLowerCase()] ?? 0), 0);
  return {
    defects,
    problems,
    valid: blocks.length > 0 && problems.length === 0,
    worstSeverity: Object.keys(severity).find((key) => severity[key] === worst) ?? 'none',
  };
}

/** Map one defect to candidate causes, diagnostics and allowed methods. */
export function planCorrection(defectId, evidence = {}) {
  const defectClass = DEFECT_CLASSES[defectId];
  if (!defectClass) throw new Error(`unknown defect class: ${defectId}`);
  return {
    defectId,
    label: defectClass.label,
    evidence,
    candidateCauses: defectClass.candidateCauses,
    diagnostics: defectClass.diagnostics,
    methods: defectClass.methods.geometry ?? defectClass.methods.texture ?? defectClass.methods.diagnostics ?? [],
    bannedFixes: defectClass.methods.banned ?? [],
    rule: 'исправление выбирается только после диагностики причины; при двух неудачах одной стратегии метод меняется',
  };
}

/** The planner refuses a fix whose class contradicts the diagnosis. */
export function checkFixAllowed(defectId, fixKind) {
  const defectClass = DEFECT_CLASSES[defectId];
  if (!defectClass) throw new Error(`unknown defect class: ${defectId}`);
  const allowedKinds = Object.keys(defectClass.methods).filter((key) => key !== 'banned');
  return {
    allowed: allowedKinds.includes(fixKind),
    allowedKinds,
    reason: allowedKinds.includes(fixKind)
      ? ''
      : `для дефекта ${defectId} допустимы только ${allowedKinds.join('/')}: причина не в ${fixKind}`,
  };
}

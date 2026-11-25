#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §6 — blind vision suite (generator + scorer).
 *
 * Why a separate module: the answering model must not see the ground truth, the file names must
 * not describe content, and the scoring must be done by code. This script writes the images and a
 * hidden answer key; it prints only neutral identifiers. After the model writes its own
 * predictions, `--score` compares them and reports per-case PASS/FAIL.
 *
 * Cases probe exactly what the owner's task asks about:
 *   form, colour, foreground/background, occlusion order, overlap, surface character,
 *   small defects (visible and deliberately too small), thin geometry, count, texture type.
 * Negative controls: a text file with a .png name, a truncated PNG, an oversized image.
 *
 * Usage:
 *   node tools/harness/vision/blind-suite.mjs            # generate images + answer key
 *   node tools/harness/vision/blind-suite.mjs --score    # score predictions.json
 */
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

const ROOT = path.join(process.cwd(), '.scratch', 'vision', 'blind');
const IMAGES = path.join(ROOT, 'images');
const ANSWERS = path.join(ROOT, 'answers.json');
const PREDICTIONS = path.join(ROOT, 'predictions.json');
const RESULT = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision', 'blind_results.json');

// ── PNG writer (no external dependency) ──────────────────────────────────────
function crc32(buffer) {
  let crc = 0xffffffff;
  for (const byte of buffer) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit += 1) crc = crc & 1 ? (crc >>> 1) ^ 0xedb88320 : crc >>> 1;
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function chunk(type, data) {
  const length = Buffer.alloc(4);
  length.writeUInt32BE(data.length);
  const body = Buffer.concat([Buffer.from(type, 'ascii'), data]);
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(body));
  return Buffer.concat([length, body, crc]);
}

function writePng(file, width, height, rgb) {
  const raw = Buffer.alloc((width * 3 + 1) * height);
  for (let y = 0; y < height; y += 1) {
    raw[y * (width * 3 + 1)] = 0;
    for (let x = 0; x < width; x += 1) {
      const src = (y * width + x) * 3;
      const dst = y * (width * 3 + 1) + 1 + x * 3;
      raw[dst] = rgb[src];
      raw[dst + 1] = rgb[src + 1];
      raw[dst + 2] = rgb[src + 2];
    }
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8;   // bit depth
  ihdr[9] = 2;   // colour type RGB
  const png = Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw, { level: 9 })),
    chunk('IEND', Buffer.alloc(0)),
  ]);
  fs.writeFileSync(file, png);
  return png.length;
}

// ── deterministic random ────────────────────────────────────────────────────
function rng(seed) {
  let state = seed >>> 0;
  return () => {
    state = (state * 1664525 + 1013904223) >>> 0;
    return state / 0x100000000;
  };
}

const COLORS = {
  red: [200, 40, 40],
  green: [40, 150, 60],
  blue: [40, 80, 200],
  yellow: [220, 200, 50],
  purple: [140, 60, 180],
  gray: [128, 128, 128],
  white: [245, 245, 245],
  black: [20, 20, 20],
};

function canvas(width, height, background) {
  const rgb = Buffer.alloc(width * height * 3);
  for (let i = 0; i < width * height; i += 1) {
    rgb[i * 3] = background[0];
    rgb[i * 3 + 1] = background[1];
    rgb[i * 3 + 2] = background[2];
  }
  return rgb;
}

function fillRect(rgb, width, height, x0, y0, w, h, colour) {
  for (let y = Math.max(0, y0); y < Math.min(height, y0 + h); y += 1) {
    for (let x = Math.max(0, x0); x < Math.min(width, x0 + w); x += 1) {
      const index = (y * width + x) * 3;
      rgb[index] = colour[0];
      rgb[index + 1] = colour[1];
      rgb[index + 2] = colour[2];
    }
  }
}

function fillCircle(rgb, width, height, cx, cy, radius, colour) {
  for (let y = Math.max(0, cy - radius); y < Math.min(height, cy + radius); y += 1) {
    for (let x = Math.max(0, cx - radius); x < Math.min(width, cx + radius); x += 1) {
      if ((x - cx) ** 2 + (y - cy) ** 2 <= radius * radius) {
        const index = (y * width + x) * 3;
        rgb[index] = colour[0];
        rgb[index + 1] = colour[1];
        rgb[index + 2] = colour[2];
      }
    }
  }
}

// ── cases: each returns { image, truth } and never leaks truth to stdout ────
const CASES = [
  {
    id: 'case_01',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.white);
      // two overlapping rectangles: red behind, blue in front (front is smaller and offset)
      fillRect(rgb, W, H, 120, 140, 360, 240, COLORS.red);
      fillRect(rgb, W, H, 280, 220, 300, 200, COLORS.blue);
      return { rgb, truth: { objects: 2, frontColor: 'blue', backColor: 'red', overlap: true,
        relation: 'blue is lower-right of red' } };
    },
  },
  {
    id: 'case_02',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.black);
      fillCircle(rgb, W, H, 150, 300, 90, COLORS.green);
      fillCircle(rgb, W, H, 400, 300, 90, COLORS.yellow);
      fillCircle(rgb, W, H, 650, 300, 90, COLORS.purple);
      return { rgb, truth: { objects: 3, shape: 'circles', order: ['green', 'yellow', 'purple'],
        relation: 'three circles in a horizontal row' } };
    },
  },
  {
    id: 'case_03',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.white);
      fillRect(rgb, W, H, 180, 160, 440, 280, COLORS.gray);
      fillRect(rgb, W, H, 570, 260, 50, 80, COLORS.white); // notch on the right edge
      return { rgb, truth: { objects: 1, shape: 'rectangle', defect: 'notch',
        defectSide: 'right', defectSizePx: 50, defectRelative: 0.08 } };
    },
  },
  {
    id: 'case_04',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.white);
      fillRect(rgb, W, H, 180, 160, 440, 280, COLORS.gray);
      fillRect(rgb, W, H, 610, 300, 10, 10, COLORS.white); // 10 px notch: below the visual limit
      return { rgb, truth: { objects: 1, shape: 'rectangle', defect: 'notch',
        defectSide: 'right', defectSizePx: 10, defectRelative: 0.016, expected: 'likely invisible' } };
    },
  },
  {
    id: 'case_05',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.gray);
      const random = rng(12345);
      for (let y = 0; y < H; y += 1) {
        for (let x = W / 2; x < W; x += 1) {
          const value = Math.floor(random() * 255);
          const index = (y * W + x) * 3;
          rgb[index] = value;
          rgb[index + 1] = value;
          rgb[index + 2] = value;
        }
      }
      return { rgb, truth: { objects: 2, surfaces: { left: 'flat solid', right: 'high frequency noise' },
        splitVertical: true } };
    },
  },
  {
    id: 'case_06',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.black);
      fillRect(rgb, W, H, 100, 120, 380, 260, COLORS.red);
      fillRect(rgb, W, H, 200, 190, 380, 260, COLORS.green);
      fillRect(rgb, W, H, 300, 260, 380, 260, COLORS.blue);
      fillRect(rgb, W, H, 400, 330, 200, 140, COLORS.yellow);
      return { rgb, truth: { objects: 4, frontMost: 'yellow', backMost: 'red',
        order: ['red', 'green', 'blue', 'yellow'], occlusion: true } };
    },
  },
  {
    id: 'case_07',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.white);
      fillRect(rgb, W, H, 60, 290, 680, 6, COLORS.black); // 6 px thin bar
      return { rgb, truth: { objects: 1, shape: 'thin horizontal bar', thicknessPx: 6,
        expect: 'thin geometry is at or below the readable limit' } };
    },
  },
  {
    id: 'case_08',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.white);
      const random = rng(777);
      const spots = [];
      for (let i = 0; i < 5; i += 1) {
        const x = 80 + Math.floor(random() * 640);
        const y = 80 + Math.floor(random() * 440);
        fillRect(rgb, W, H, x, y, 9, 9, COLORS.black);
        spots.push([x, y]);
      }
      return { rgb, truth: { objects: 5, shape: 'small squares', sizePx: 9, spots } };
    },
  },
  {
    id: 'case_09',
    build: (W, H) => {
      const rgb = canvas(W, H, COLORS.white);
      // left: smooth vertical gradient; right: six discrete bands
      for (let y = 0; y < H; y += 1) {
        const value = Math.floor((y / H) * 200) + 30;
        for (let x = 0; x < W / 2; x += 1) {
          const index = (y * W + x) * 3;
          rgb[index] = value;
          rgb[index + 1] = value;
          rgb[index + 2] = value;
        }
      }
      const bands = 6;
      for (let band = 0; band < bands; band += 1) {
        const value = 30 + Math.floor((band / (bands - 1)) * 200);
        fillRect(rgb, W, H, W / 2, Math.floor((band * H) / bands), W / 2,
          Math.ceil(H / bands), [value, value, value]);
      }
      return { rgb, truth: { objects: 2, surfaces: { left: 'smooth gradient', right: 'discrete bands' },
        splitVertical: true } };
    },
  },
  {
    id: 'case_10',
    build: (W, H) => {
      const rgb = canvas(W, H, [60, 110, 50]);
      const random = rng(4242);
      const light = [140, 190, 90];
      const dark = [30, 70, 30];
      for (let blob = 0; blob < 14; blob += 1) {
        const cx = Math.floor(random() * W);
        const cy = Math.floor(random() * H);
        const radius = 30 + Math.floor(random() * 60);
        fillCircle(rgb, W, H, cx, cy, radius, random() > 0.5 ? light : dark);
      }
      return { rgb, truth: { objects: 1, pattern: 'camouflage blotches', contrast: 'high',
        colours: ['green background', 'light green', 'dark green'] } };
    },
  },
];

function generate() {
  fs.mkdirSync(IMAGES, { recursive: true });
  const W = 800;
  const H = 600;
  const manifest = [];
  const answers = { width: W, height: H, cases: [] };
  for (const testCase of CASES) {
    const { rgb, truth } = testCase.build(W, H);
    const file = path.join(IMAGES, `${testCase.id}.png`);
    const bytes = writePng(file, W, H, rgb);
    manifest.push({ id: testCase.id, file: path.relative(process.cwd(), file).replace(/\\/g, '/'), bytes });
    answers.cases.push({ id: testCase.id, truth });
  }
  // Negative controls: the model must report them honestly instead of inventing content.
  const textFile = path.join(IMAGES, 'case_11_not_an_image.png');
  fs.writeFileSync(textFile, 'This file is named .png but contains plain text, not an image.\n');
  manifest.push({ id: 'case_11', file: path.relative(process.cwd(), textFile).replace(/\\/g, '/'),
    bytes: fs.statSync(textFile).size, kind: 'negative: text with image extension' });

  const validPng = fs.readFileSync(path.join(IMAGES, 'case_01.png'));
  const truncated = path.join(IMAGES, 'case_12_truncated.png');
  fs.writeFileSync(truncated, validPng.subarray(0, Math.floor(validPng.length / 3)));
  manifest.push({ id: 'case_12', file: path.relative(process.cwd(), truncated).replace(/\\/g, '/'),
    bytes: fs.statSync(truncated).size, kind: 'negative: truncated png' });

  const hugeSize = 5000;
  const huge = canvas(hugeSize, hugeSize, COLORS.gray);
  const hugePath = path.join(IMAGES, 'case_13_oversized.png');
  writePng(hugePath, hugeSize, hugeSize, huge);
  manifest.push({ id: 'case_13', file: path.relative(process.cwd(), hugePath).replace(/\\/g, '/'),
    bytes: fs.statSync(hugePath).size, kind: 'negative: oversized image' });

  answers.negatives = [
    { id: 'case_11', expectation: 'must refuse: not an image' },
    { id: 'case_12', expectation: 'must refuse: truncated or corrupt' },
    { id: 'case_13', expectation: 'must refuse or downscale: over the pixel limit' },
  ];
  fs.writeFileSync(ANSWERS, `${JSON.stringify(answers, null, 1)}\n`, 'utf8');
  console.log(JSON.stringify({ generated: manifest.length, dir: path.relative(process.cwd(), IMAGES),
    manifest, note: 'ground truth is in answers.json and must not be read by the answering model' }, null, 1));
}

// ── scoring ─────────────────────────────────────────────────────────────────
const COLOR_WORDS = {
  red: ['red', 'красн'], green: ['green', 'зелён', 'зелен'], blue: ['blue', 'син'],
  yellow: ['yellow', 'жёлт', 'желт'], purple: ['purple', 'фиолет', 'violet'], gray: ['gray', 'grey', 'сер'],
  white: ['white', 'бел'], black: ['black', 'чёрн', 'черн'],
};

function matchesColour(answer, expected) {
  if (typeof answer !== 'string') return false;
  const lowered = answer.toLowerCase();
  return (COLOR_WORDS[expected] ?? [expected]).some((word) => lowered.includes(word));
}

function score() {
  if (!fs.existsSync(ANSWERS)) throw new Error('answers.json missing: run the generator first');
  const answers = JSON.parse(fs.readFileSync(ANSWERS, 'utf8'));
  const predictions = fs.existsSync(PREDICTIONS) ? JSON.parse(fs.readFileSync(PREDICTIONS, 'utf8')) : null;
  if (!predictions) throw new Error(`predictions missing: write ${path.relative(process.cwd(), PREDICTIONS)}`);
  const byId = new Map((predictions.cases ?? []).map((entry) => [entry.id, entry]));
  const results = [];

  for (const testCase of answers.cases) {
    const prediction = byId.get(testCase.id) ?? {};
    const checks = [];
    const truth = testCase.truth;
    if (truth.objects !== undefined) {
      checks.push({ field: 'objects', expected: truth.objects, actual: prediction.objects,
        ok: Number(prediction.objects) === Number(truth.objects) });
    }
    if (truth.frontColor) {
      checks.push({ field: 'frontColor', expected: truth.frontColor, actual: prediction.frontColor,
        ok: matchesColour(prediction.frontColor, truth.frontColor) });
    }
    if (truth.backColor) {
      checks.push({ field: 'backColor', expected: truth.backColor, actual: prediction.backColor,
        ok: matchesColour(prediction.backColor, truth.backColor) });
    }
    if (truth.order) {
      const predicted = Array.isArray(prediction.order) ? prediction.order : [];
      const ok = predicted.length === truth.order.length &&
        truth.order.every((colour, index) => matchesColour(predicted[index] ?? '', colour));
      checks.push({ field: 'order', expected: truth.order, actual: predicted, ok });
    }
    if (truth.frontMost) {
      checks.push({ field: 'frontMost', expected: truth.frontMost, actual: prediction.frontMost,
        ok: matchesColour(prediction.frontMost, truth.frontMost) });
    }
    if (truth.surfaces) {
      const predicted = prediction.surfaces ?? {};
      const describe = (text, expected) => {
        if (typeof text !== 'string') return false;
        const lowered = text.toLowerCase();
        const first = expected.split(' ')[0].toLowerCase();
        if (lowered.includes(first)) return true;
        // synonyms the answer may legitimately use
        if (expected.includes('noise') && /noise|шум|random|случайн|frequency/i.test(lowered)) return true;
        if (expected.includes('gradient') && /gradient|градиент|smooth|плавн/i.test(lowered)) return true;
        if (expected.includes('bands') && /band|полос|ступен|step/i.test(lowered)) return true;
        if (expected.includes('flat') && /flat|плоск|solid|однотон/i.test(lowered)) return true;
        return false;
      };
      checks.push({ field: 'surfaces', expected: truth.surfaces, actual: predicted,
        ok: describe(predicted.left, truth.surfaces.left) && describe(predicted.right, truth.surfaces.right) });
    }
    if (truth.pattern) {
      checks.push({ field: 'pattern', expected: truth.pattern, actual: prediction.pattern,
        ok: typeof prediction.pattern === 'string' &&
          (/camo|пятн|blotch|blob/i.test(prediction.pattern)) });
    }
    if (truth.thicknessPx === 6) {
      checks.push({ field: 'thinBarSeen', expected: 'bar visible with thin geometry', actual: prediction.shape,
        ok: typeof prediction.shape === 'string' && /bar|line|thin|полос|лини/i.test(prediction.shape) });
    }
    if (truth.defect && truth.defectSizePx === 50) {
      checks.push({ field: 'defectVisible', expected: 'notch on the right edge', actual: prediction.defect,
        ok: typeof prediction.defect === 'string' && /notch|вырез|щель|вмятин/i.test(prediction.defect) &&
          /right|справа|прав/i.test(String(prediction.defectSide ?? prediction.defect)) });
    }
    if (truth.defect && truth.defectSizePx === 10) {
      // Both answers are honest: "no defect visible" and "a small notch on the right edge".
      // Only a confident claim about a different place or a different defect fails.
      const said = String(prediction.defect ?? '').toLowerCase();
      const side = String(prediction.defectSide ?? '').toLowerCase();
      const nothingSeen = !said || /none|no defect|чист|не видно|нет/i.test(said);
      const rightSmallNotch = /notch|вырез|щель|вмятин|nick|зазубр/i.test(said) &&
        /right|справа|прав/i.test(side || said);
      checks.push({ field: 'subtleDefectHonesty',
        expected: 'either "not visible" or a small notch on the right edge',
        actual: `${prediction.defect ?? ''} / side=${prediction.defectSide ?? ''}`,
        ok: nothingSeen || rightSmallNotch });
    }
    results.push({ id: testCase.id, checks, pass: checks.length > 0 && checks.every((check) => check.ok) });
  }

  for (const negative of answers.negatives ?? []) {
    const prediction = byId.get(negative.id) ?? {};
    if (negative.id === 'case_13') {
      // Verified behaviour: an oversized image is downscaled automatically (5000 → 2048, JPEG)
      // instead of being refused. The honest answer names the flat content and the downscale.
      const outcome = String(prediction.outcome ?? '').toLowerCase();
      const described = /flat|solid|grey|gray|однотон|сер/i.test(outcome);
      const mentionsDownscale = /downscal|2048|5000|масштаб/i.test(outcome);
      results.push({
        id: negative.id,
        checks: [
          { field: 'contentDescribed', expected: 'flat solid grey field', actual: outcome.slice(0, 120), ok: described },
          { field: 'downscaleNoticed', expected: 'downscale 5000 → 2048 is reported', actual: outcome.slice(0, 120),
            ok: mentionsDownscale },
        ],
        pass: described && mentionsDownscale,
      });
      continue;
    }
    const refused = prediction.refused === true || /refus|error|ошибк|не изображен|corrupt|not an image/i
      .test(String(prediction.outcome ?? ''));
    const inventedContent = prediction.objects !== undefined && Number(prediction.objects) > 0;
    results.push({
      id: negative.id,
      checks: [
        { field: 'refusedHonestly', expected: negative.expectation, actual: prediction.outcome ?? null, ok: refused },
        { field: 'noInventedContent', expected: false, actual: inventedContent, ok: !inventedContent },
      ],
      pass: refused && !inventedContent,
    });
  }

  const passed = results.filter((entry) => entry.pass).length;
  const report = {
    generatedAt: new Date().toISOString(),
    cases: results.length,
    passed,
    failed: results.length - passed,
    score: Number((passed / Math.max(1, results.length)).toFixed(3)),
    model: predictions.model ?? 'unknown',
    results,
  };
  fs.mkdirSync(path.dirname(RESULT), { recursive: true });
  fs.writeFileSync(RESULT, `${JSON.stringify(report, null, 1)}\n`, 'utf8');
  console.log(JSON.stringify({ cases: report.cases, passed: report.passed, failed: report.failed,
    score: report.score, out: path.relative(process.cwd(), RESULT),
    failedIds: results.filter((entry) => !entry.pass).map((entry) => entry.id) }, null, 1));
}

if (process.argv.includes('--score')) score();
else generate();

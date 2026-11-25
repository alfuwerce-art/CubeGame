#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §12 — visual diagnostics evidence.
 *
 * The previous attempt produced black frames twice and wasted the budget. This module records an
 * evidence package with a *verification* step: every capture is checked for size, luminance and
 * flatness (pixels.mjs), and only verified captures may support a claim. It also produces
 * full-resolution detail tiles, because the model receives roughly one vision token per 42 px.
 *
 * The capture itself is performed in Unreal through the working path
 * (OpenEditorForAsset → ListEditorViewports → CaptureEditorViewport), which is recorded here by
 * the caller; this module does not invent a second capture route.
 *
 * Usage:
 *   node tools/harness/vision/diagnostics.mjs --collect           # verify all recorded captures
 *   node tools/harness/vision/diagnostics.mjs --tiles <file> ...  # cut 2x2 detail tiles
 */
import fs from 'node:fs';
import path from 'node:path';

import { cropPng, imageStats, readPng } from './pixels.mjs';

const EVIDENCE = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision', 'diagnostic_evidence.json');
const TILES = path.join(process.cwd(), '.scratch', 'vision', 'tiles');

/** Capture contract: what must be produced for each view state, using the verified route. */
export const CAPTURE_PLAN = [
  { state: 'A', viewMode: 'lit', material: 'single tone grey', purpose: 'крупная форма без материала' },
  { state: 'B', viewMode: 'lit', material: 'single tone grey, no normal map', purpose: 'реальный геометрический рельеф' },
  { state: 'C', viewMode: 'lit', material: 'finished', purpose: 'итоговый вид с материалами' },
  { state: 'D', viewMode: 'lit', distance: 'game distance', purpose: 'читаемость с игровой дистанции' },
  { state: 'basecolor', viewMode: 'BaseColor', purpose: 'структура в карте или в геометрии' },
  { state: 'normal', viewMode: 'WorldNormal', purpose: 'согласованность нормалей' },
  { state: 'wireframe', viewMode: 'Wireframe', purpose: 'ступени, толщина, плотность треугольников' },
  { state: 'detailLighting', viewMode: 'DetailLighting', purpose: 'нейтральное освещение для сравнения' },
];

export function loadEvidence() {
  if (!fs.existsSync(EVIDENCE)) return { captures: [], verified: false };
  return JSON.parse(fs.readFileSync(EVIDENCE, 'utf8'));
}

/** Verify every recorded capture: exists, has size, is not black, is not a flat fill. */
export function collect() {
  const evidence = loadEvidence();
  const captures = (evidence.captures ?? []).map((capture) => {
    const absolute = path.join(process.cwd(), capture.file);
    const entry = { ...capture, exists: fs.existsSync(absolute) };
    if (!entry.exists) return { ...entry, valid: false, reason: 'файл отсутствует' };
    try {
      const stats = imageStats(readPng(absolute));
      const valid = stats.nonBlack && stats.nonFlat;
      return {
        ...entry,
        stats,
        valid,
        reason: valid ? '' : (!stats.nonBlack ? 'чёрный кадр' : 'однотонная заливка без содержимого'),
      };
    } catch (error) {
      return { ...entry, valid: false, reason: `не читается: ${error.message}` };
    }
  });
  const valid = captures.filter((capture) => capture.valid);
  const required = ['A', 'B', 'C', 'D'];
  const missingStates = required.filter((state) => !valid.some((capture) => capture.state === state));
  const result = {
    ...evidence,
    captures,
    verified: valid.length,
    invalid: captures.filter((capture) => !capture.valid).map((capture) => ({ state: capture.state, reason: capture.reason })),
    missingStates,
    readyForGate: missingStates.length === 0 && captures.every((capture) => capture.valid),
    generatedAt: new Date().toISOString(),
  };
  fs.mkdirSync(path.dirname(EVIDENCE), { recursive: true });
  fs.writeFileSync(EVIDENCE, `${JSON.stringify(result, null, 1)}\n`, 'utf8');
  return result;
}

/** Cut a 3x3 overlap grid of full-resolution tiles for detail judgement. */
export function makeTiles(file, grid = 3, overlap = 0.12) {
  const image = readPng(file);
  const base = path.basename(file, '.png');
  const tileW = Math.ceil((image.width / grid) * (1 + overlap));
  const tileH = Math.ceil((image.height / grid) * (1 + overlap));
  const tiles = [];
  for (let row = 0; row < grid; row += 1) {
    for (let column = 0; column < grid; column += 1) {
      const x = Math.min(image.width - tileW, Math.round((column * image.width) / grid));
      const y = Math.min(image.height - tileH, Math.round((row * image.height) / grid));
      const out = path.join(TILES, `${base}_r${row}c${column}.png`);
      const cropped = cropPng(file, { x, y, width: tileW, height: tileH }, out);
      tiles.push({ ...cropped, row, column, sourceRect: { x, y, width: tileW, height: tileH } });
    }
  }
  return { source: file, width: image.width, height: image.height, grid, tiles };
}

function main() {
  const args = process.argv.slice(2);
  if (args.includes('--collect')) {
    const result = collect();
    console.log(JSON.stringify({
      captures: result.captures.length,
      verified: result.verified,
      invalid: result.invalid,
      missingStates: result.missingStates,
      readyForGate: result.readyForGate,
      out: path.relative(process.cwd(), EVIDENCE),
    }, null, 1));
    return;
  }
  if (args.includes('--tiles')) {
    const file = args[args.indexOf('--tiles') + 1];
    const grid = Number(args.includes('--grid') ? args[args.indexOf('--grid') + 1] : 3);
    const result = makeTiles(file, grid);
    console.log(JSON.stringify({ source: result.source, grid: result.grid, tiles: result.tiles.map((tile) => tile.file) }, null, 1));
    return;
  }
  console.error('usage: diagnostics.mjs --collect | --tiles <png> [--grid N]');
  process.exit(2);
}

if (process.argv[1]?.endsWith('diagnostics.mjs')) main();

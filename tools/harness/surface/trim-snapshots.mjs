#!/usr/bin/env node
/**
 * Trim measurement snapshots for version control.
 *
 * The UE-side scripts store up to 6000 triangles per sample so a validator can recompute
 * relief and silhouette from real geometry. Committing every sample's triangles would add
 * megabytes of JSON, so this keeps the full triangle list for the reference foliage sample
 * (the one the validators are tested against) and replaces it with a marker elsewhere.
 *
 * Usage: node tools/harness/surface/trim-snapshots.mjs [--check]
 */
import fs from 'node:fs';
import path from 'node:path';
import { repoRoot } from '../lib/paths.mjs';

const SNAPSHOT_DIR = path.join(repoRoot, 'docs', 'agents', 'experience', 'surface');
const KEEP_TRIANGLES = new Set(['sample_foliage.json', 'sample_bark.json', 'sample_stone.json', 'sample_moss.json']);

export function trimValue(value, keep) {
  if (Array.isArray(value)) return value.map((entry) => trimValue(entry, keep));
  if (!value || typeof value !== 'object') return value;
  const out = {};
  for (const [key, entry] of Object.entries(value)) {
    // Only vertex data (`triangles: [[[x,y,z],...], ...]`) is stripped. `stats.triangles` is a
    // number and must survive: it is the measured triangle count.
    const isVertexData = key === 'triangles' && Array.isArray(entry) && Array.isArray(entry[0]);
    if (isVertexData && !keep) {
      out.triangles = [];
      out.trianglesOmitted = true;
      continue;
    }
    out[key] = trimValue(entry, keep);
  }
  return out;
}

function main() {
  const check = process.argv.includes('--check');
  const files = fs.readdirSync(SNAPSHOT_DIR).filter((name) => name.endsWith('.json'));
  const report = [];
  for (const name of files) {
    const file = path.join(SNAPSHOT_DIR, name);
    const before = fs.statSync(file).size;
    const data = JSON.parse(fs.readFileSync(file, 'utf8'));
    const trimmed = trimValue(data, KEEP_TRIANGLES.has(name));
    const text = `${JSON.stringify(trimmed, null, 1)}\n`;
    const changed = text.length !== before;
    if (!check && changed) fs.writeFileSync(file, text, 'utf8');
    report.push({ file: name, before, after: text.length, changed });
  }
  const total = report.reduce((sum, entry) => sum + (entry.changed && !check ? entry.after : entry.before), 0);
  console.log(JSON.stringify({ mode: check ? 'check' : 'write', totalBytes: total, report }, null, 1));
}

if (import.meta.url === `file://${process.argv[1]?.replace(/\\/g, '/')}` || process.argv[1]?.endsWith('trim-snapshots.mjs')) {
  main();
}

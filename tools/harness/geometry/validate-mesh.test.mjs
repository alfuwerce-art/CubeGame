/**
 * Geometry control-set tests (ETAP 10 / T11, T12).
 *
 * The point of this suite is the false-positive case: a correct concave or
 * branching mesh must PASS, because the VEGETATION-01 failure was caused by a
 * validator that flagged valid non-convex geometry as broken.
 */
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import { validateObjText, weldVertices, parseObj } from './validate-mesh.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const fixture = (name) => validateObjText(fs.readFileSync(path.join(here, 'fixtures', `${name}.obj`), 'utf8'), { name });

test('T11 correct convex mesh passes', () => {
  const report = fixture('cube_ok');
  assert.equal(report.verdict, 'PASS');
  assert.equal(report.orientation, 'outward');
});

test('T11 correct concave mesh passes (no bounding-box heuristic)', () => {
  const report = fixture('concave_ok');
  assert.equal(report.verdict, 'PASS', `problems: ${report.problems.join('; ')}`);
  assert.equal(report.orientation, 'outward');
});

test('T11 correct branching tree mesh passes', () => {
  const report = fixture('tree_branching_ok');
  assert.equal(report.verdict, 'PASS', `problems: ${report.problems.join('; ')}`);
});

test('T12 fully flipped mesh is defective', () => {
  const cube = fixture('cube_flipped');
  assert.equal(cube.verdict, 'FAIL');
  assert.equal(cube.orientation, 'inward');

  const tree = fixture('tree_flipped_all');
  assert.equal(tree.verdict, 'FAIL');
  assert.equal(tree.orientation, 'inward');
});

test('T12 partially flipped patch is defective', () => {
  const report = fixture('tree_partial_flip');
  assert.equal(report.verdict, 'FAIL');
  assert.ok(report.consistency.sameDirectionPairs > 0);
});

test('T12 duplicated geometry is defective', () => {
  const report = fixture('duplicate_faces');
  assert.equal(report.verdict, 'FAIL');
  assert.ok(report.duplicates > 0);
});

test('T12 degenerate triangles are defective', () => {
  const report = fixture('degenerate_triangle');
  assert.equal(report.verdict, 'FAIL');
  assert.ok(report.degenerate > 0);
});

test('welding restores adjacency of vertex-split exports', () => {
  // A single quad exported with four unique vertices has four boundary edges;
  // welded by position it has four edges, each traversed once.
  const text = 'v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n';
  const mesh = parseObj(text);
  const weld = weldVertices(mesh.positions, 1e-3);
  assert.equal(weld.positions.length, 4);
  const report = validateObjText(text, { name: 'single_quad', expectedOrientation: 'unknown' });
  assert.equal(report.consistency.boundaryEdges, 4);
});

test('authored normal disagreement is reported', () => {
  // Cube with outward winding but authored normals pointing inward.
  const text = fs
    .readFileSync(path.join(here, 'fixtures', 'cube_ok.obj'), 'utf8')
    .replace(/\nv /g, '\nvn 0 0 -1\nv');
  const withNormals = text
    .split('\n')
    .map((line) => (line.startsWith('f ') ? `${line} ${line.split(' ').slice(1).map((token) => `//${token.split('/')[0]}`).join(' ')}` : line))
    .join('\n');
  const report = validateObjText(withNormals, { name: 'cube_opposed_normals' });
  assert.equal(report.normalAgreement.available, true);
  assert.ok(report.normalAgreement.ratio < 0.5);
  assert.equal(report.verdict, 'FAIL');
});

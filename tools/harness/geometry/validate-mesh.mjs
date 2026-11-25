#!/usr/bin/env node
/**
 * Mesh validation for CubeGame assets — OBJ (and the same rules apply after import).
 *
 * Why it exists: CUBEGAME-VEGETATION-01 corrupted a correct mesh because the check
 * used "does the face normal point away from the bounding-box centre?". That test is
 * only valid for convex closed bodies:
 *   - a hollow crown has legitimate downward faces above the centre,
 *   - an L-shaped trunk has legitimate faces pointing toward the centre,
 *   - and inside Unreal the MeshDescription vertex order is the *render* order
 *     (front face is clockwise), so cross(e1,e2) points opposite the visible side —
 *     the same measurement then reads 1 - r and "confirms" the flip it caused.
 *
 * This validator never uses the bounding-box centre. Orientation is decided by
 * evidence that survives concavity:
 *   1. topological consistency — in a correctly oriented mesh every interior edge is
 *      traversed once in each direction; a flipped patch breaks that locally;
 *   2. signed volume of a closed shell — a global flip negates it;
 *   3. agreement with authored vertex normals (`vn`), when present.
 *
 * Usage:
 *   node tools/harness/geometry/validate-mesh.mjs <file.obj> [--json] [--quiet]
 * Importable:
 *   import { validateObjText, summarize } from './validate-mesh.mjs'
 */
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const EPS = 1e-9;

/** Parse a Wavefront OBJ subset: v, vn, vt, f (triangles and quads). */
export function parseObj(text) {
  const positions = [];
  const normals = [];
  const faces = [];
  let objectCount = 0;
  for (const rawLine of text.split(/\r?\n/)) {
    const line = rawLine.trim();
    if (line === '' || line.startsWith('#')) continue;
    const parts = line.split(/\s+/);
    const head = parts[0];
    if (head === 'v') positions.push(parts.slice(1, 4).map(Number));
    else if (head === 'vn') normals.push(parts.slice(1, 4).map(Number));
    else if (head === 'o' || head === 'g') objectCount += 1;
    else if (head === 'f') {
      const corners = [];
      for (const token of parts.slice(1)) {
        const [v, vt, vn] = token.split('/');
        corners.push({
          v: Number.parseInt(v, 10),
          vt: vt ? Number.parseInt(vt, 10) : 0,
          vn: vn ? Number.parseInt(vn, 10) : 0,
        });
      }
      if (corners.length < 3) continue;
      // Fan triangulation for quads/ngons preserves winding.
      for (let index = 2; index < corners.length; index += 1) {
        faces.push([corners[0], corners[index - 1], corners[index]]);
      }
    }
  }
  return { positions, normals, faces, objectCount };
}

const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const len = (a) => Math.sqrt(dot(a, a));

/** Triangle geometry: area vector, unit normal, centroid. */
function triangle(positions, face) {
  const [i0, i1, i2] = face.map((corner) => corner.v - 1);
  const p0 = positions[i0];
  const p1 = positions[i1];
  const p2 = positions[i2];
  if (!p0 || !p1 || !p2) return null;
  const areaVector = cross(sub(p1, p0), sub(p2, p0));
  const area = len(areaVector) / 2;
  const centroid = [(p0[0] + p1[0] + p2[0]) / 3, (p0[1] + p1[1] + p2[1]) / 3, (p0[2] + p1[2] + p2[2]) / 3];
  return { p0, p1, p2, areaVector, area, normal: area > EPS ? areaVector.map((c) => c / (area * 2)) : [0, 0, 0], centroid };
}

/**
 * Weld vertices that share a position within `tolerance`.
 *
 * Exported voxel meshes are usually vertex-split (flat normals, per-face UVs), so
 * every edge looks like a boundary edge and pure index topology proves nothing.
 * Welding by position restores the real adjacency that the orientation test needs.
 */
export function weldVertices(positions, tolerance = 1e-3) {
  const map = new Map();
  const welded = [];
  const indices = new Array(positions.length);
  for (let index = 0; index < positions.length; index += 1) {
    const point = positions[index];
    const key = point.map((value) => Math.round(value / tolerance)).join(',');
    const existing = map.get(key);
    if (existing === undefined) {
      map.set(key, welded.length);
      indices[index] = welded.length;
      welded.push(point);
    } else {
      indices[index] = existing;
    }
  }
  return { positions: welded, indices };
}

/**
 * Topological orientation consistency over welded indices.
 * For every undirected edge the two directed traversals must balance: one each way.
 * A missing direction with two or more total traversals means a flipped neighbour;
 * a single traversal means a genuine boundary edge (open surface).
 */
export function edgeConsistency(weldedIndices, faces) {
  const directed = new Map();
  for (const face of faces) {
    const indices = face.map((corner) => weldedIndices[corner.v - 1]);
    for (let index = 0; index < indices.length; index += 1) {
      const a = indices[index];
      const b = indices[(index + 1) % indices.length];
      if (a === b) continue;
      const key = `${a}>${b}`;
      directed.set(key, (directed.get(key) ?? 0) + 1);
    }
  }
  let boundaryEdges = 0;
  let nonManifoldEdges = 0;
  let sameDirectionPairs = 0;
  const visited = new Set();
  for (const [key, count] of directed) {
    if (visited.has(key)) continue;
    const [a, b] = key.split('>');
    const reverse = `${b}>${a}`;
    const opposite = directed.get(reverse) ?? 0;
    visited.add(key);
    visited.add(reverse);
    const total = count + opposite;
    if (total === 1) {
      boundaryEdges += 1;
      continue;
    }
    if (total > 2) nonManifoldEdges += 1;
    sameDirectionPairs += Math.abs(count - opposite);
    void a;
  }
  return { boundaryEdges, nonManifoldEdges, sameDirectionPairs };
}

/** Signed volume of the closed shell (zero when the mesh is not closed). */
export function signedVolume(weldedPositions, weldedIndices, faces) {
  let volume = 0;
  for (const face of faces) {
    const [i0, i1, i2] = face.map((corner) => weldedIndices[corner.v - 1]);
    const p0 = weldedPositions[i0];
    const p1 = weldedPositions[i1];
    const p2 = weldedPositions[i2];
    if (!p0 || !p1 || !p2) continue;
    volume += dot(p0, cross(p1, p2)) / 6;
  }
  return volume;
}

/** Count degenerate triangles and duplicate faces (ignoring orientation). */
export function degenerateAndDuplicates(positions, faces) {
  let degenerate = 0;
  const seen = new Map();
  let duplicates = 0;
  for (const face of faces) {
    const tri = triangle(positions, face);
    if (!tri || tri.area <= 1e-12) {
      degenerate += 1;
      continue;
    }
    const key = face
      .map((corner) => corner.v)
      .slice()
      .sort((a, b) => a - b)
      .join(',');
    const count = (seen.get(key) ?? 0) + 1;
    seen.set(key, count);
    if (count > 1) duplicates += 1;
  }
  return { degenerate, duplicates };
}

/** Agreement between geometric face normals and authored `vn` (when present). */
export function normalAgreement(positions, normals, faces) {
  let compared = 0;
  let agree = 0;
  let oppose = 0;
  const usesAuthored = faces.some((face) => face.some((corner) => corner.vn > 0));
  if (!usesAuthored) return { available: false, compared, agree, oppose, ratio: null };
  for (const face of faces) {
    const tri = triangle(positions, face);
    if (!tri || tri.area <= 1e-12) continue;
    const authored = face.map((corner) => normals[corner.vn - 1]).filter(Boolean);
    if (authored.length === 0) continue;
    const average = authored
      .reduce((acc, entry) => [acc[0] + entry[0], acc[1] + entry[1], acc[2] + entry[2]], [0, 0, 0])
      .map((c) => c / authored.length);
    const magnitude = len(average);
    if (magnitude < EPS) continue;
    const unit = average.map((c) => c / magnitude);
    const facing = dot(unit, tri.normal);
    compared += 1;
    if (facing > 0.5) agree += 1;
    else if (facing < -0.5) oppose += 1;
  }
  return { available: true, compared, agree, oppose, ratio: compared > 0 ? agree / compared : null };
}

/** Bounding box and size. */
export function bounds(positions) {
  if (positions.length === 0) return { min: [0, 0, 0], max: [0, 0, 0], size: [0, 0, 0] };
  const min = [Infinity, Infinity, Infinity];
  const max = [-Infinity, -Infinity, -Infinity];
  for (const point of positions) {
    for (let axis = 0; axis < 3; axis += 1) {
      if (point[axis] < min[axis]) min[axis] = point[axis];
      if (point[axis] > max[axis]) max[axis] = point[axis];
    }
  }
  return { min, max, size: [max[0] - min[0], max[1] - min[1], max[2] - min[2]] };
}

/**
 * Validate parsed OBJ data.
 * @param {{positions: number[][], normals: number[][], faces: object[]}} mesh
 * @param {{expectedOrientation?: 'outward'|'inward'|'unknown', requireClosed?: boolean, name?: string}} [options]
 */
export function validateMesh(mesh, options = {}) {
  const { positions, normals, faces } = mesh;
  const weld = weldVertices(positions, options.weldTolerance ?? 1e-3);
  const consistency = edgeConsistency(weld.indices, faces);
  const volume = signedVolume(weld.positions, weld.indices, faces);
  const { degenerate, duplicates } = degenerateAndDuplicates(positions, faces);
  const agreement = normalAgreement(positions, normals, faces);
  const bounding = bounds(positions);
  const closed = consistency.boundaryEdges === 0 && consistency.sameDirectionPairs === 0;

  const problems = [];
  if (degenerate > 0) problems.push(`${degenerate} вырожденных треугольников`);
  if (duplicates > 0) problems.push(`${duplicates} дублирующихся граней`);
  if (consistency.sameDirectionPairs > 0) {
    problems.push(`${consistency.sameDirectionPairs} рёбер с несогласованной ориентацией смежных граней`);
  }
  if (agreement.available && agreement.ratio !== null && agreement.ratio < 0.99) {
    problems.push(`нормали согласуются с авторскими только на ${(agreement.ratio * 100).toFixed(1)}% граней`);
  }
  if (options.requireClosed && !closed) problems.push('меш не замкнут, а по контракту требуется замкнутая оболочка');

  // Global orientation: meaningful for a consistent shell. Non-manifold junctions
  // (more than two faces on one edge) are normal in voxel geometry and do not
  // invalidate the signed volume, so they are reported but not fatal here.
  let orientation = 'unknown';
  if (closed && Math.abs(volume) > EPS) {
    orientation = volume > 0 ? 'outward' : 'inward';
    const expected = options.expectedOrientation ?? 'outward';
    if (expected !== 'unknown' && orientation !== expected) {
      problems.push(`глобальная ориентация ${orientation === 'outward' ? 'наружу' : 'внутрь'}, ожидалась ${expected === 'outward' ? 'наружу' : 'внутрь'}`);
    }
  }

  const verdict = problems.length === 0 ? 'PASS' : 'FAIL';
  return {
    name: options.name ?? 'mesh',
    verdict,
    problems,
    triangles: faces.length,
    vertices: positions.length,
    weldedVertices: weld.positions.length,
    bounds: bounding,
    closed,
    orientation,
    signedVolume: Number(volume.toFixed(3)),
    consistency,
    degenerate,
    duplicates,
    normalAgreement: agreement,
  };
}

/** Validate OBJ text. */
export function validateObjText(text, options = {}) {
  const mesh = parseObj(text);
  return validateMesh(mesh, options);
}

/** One-line human summary. */
export function summarize(report) {
  const bits = [
    `${report.verdict}`,
    `${report.name}`,
    `tri=${report.triangles}`,
    `closed=${report.closed}`,
    `orientation=${report.orientation}`,
    `flippedEdges=${report.consistency.sameDirectionPairs}`,
    `boundaryEdges=${report.consistency.boundaryEdges}`,
    `degenerate=${report.degenerate}`,
    `duplicates=${report.duplicates}`,
    `normalAgreement=${report.normalAgreement.ratio === null ? 'n/a' : report.normalAgreement.ratio.toFixed(3)}`,
  ];
  if (report.problems.length > 0) bits.push(`problems=[${report.problems.join('; ')}]`);
  return bits.join(' ');
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const args = process.argv.slice(2);
  const file = args.find((a) => !a.startsWith('--'));
  if (!file) {
    console.error('usage: node tools/harness/geometry/validate-mesh.mjs <file.obj> [--json] [--require-closed] [--expected outward|inward]');
    process.exit(2);
  }
  const expectedIndex = args.indexOf('--expected');
  const report = validateObjText(fs.readFileSync(file, 'utf8'), {
    name: path.basename(file),
    requireClosed: args.includes('--require-closed'),
    expectedOrientation: expectedIndex >= 0 ? args[expectedIndex + 1] : 'outward',
  });
  if (args.includes('--json')) console.log(JSON.stringify(report, null, 2));
  else console.log(summarize(report));
  process.exit(report.verdict === 'PASS' ? 0 : 1);
}

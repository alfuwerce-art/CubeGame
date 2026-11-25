/**
 * Tests for the surface infrastructure (CUBEGAME-DSH-HARDENING-02 В§22, T16/T17/T22).
 *
 * They run on the real measurement snapshots in docs/agents/experience/surface/, plus forged
 * negative controls, so a validator that would accept painted relief fails this suite.
 *
 *   node --test tools/harness/surface/surface.test.mjs
 */
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { buildRegistry, loadEvidence, statusOf } from './registry.mjs';
import { route, routeAll } from './route.mjs';
import { computeRelief, forgedPaintedRelief, silhouetteArea, validateGeometry } from './validate-geometry.mjs';
import { validateMaterials, validateTextures } from './validate-material.mjs';
import { compareMethods, instanceScaling } from './performance.mjs';
import { qualityGate } from './quality-gate.mjs';

const evidence = loadEvidence();
const registry = buildRegistry(evidence);
const findings = JSON.parse(fs.readFileSync(
  path.join(import.meta.dirname, '..', '..', '..', 'docs', 'agents', 'experience', 'surface', 'visual-findings.json'),
  'utf8',
));

test('registry derives statuses from measured evidence, not from documentation', () => {
  assert.equal(registry.engine, '5.9.0-60738873+++UE5+Release-5.9');
  assert.ok(registry.geometryScriptClasses > 100, 'Geometry Script classes must be discovered');
  assert.equal(statusOf(registry, 'geometry-script'), 'AVAILABLE');
  assert.equal(statusOf(registry, 'python-editor-scripting'), 'AVAILABLE');
  assert.equal(statusOf(registry, 'dynamic-mesh'), 'AVAILABLE');
});

test('a plugin absent from this build is reported MISSING with its reason', () => {
  const row = registry.rows.find((entry) => entry.id === 'procedural-vegetation-editor');
  assert.equal(row.status, 'MISSING');
  assert.match(row.evidence, /none of/);
});

test('technologies that exist but were not executed are PARTIAL, not AVAILABLE', () => {
  for (const id of ['material-instances', 'uv-editor', 'texture-graph', 'nanite', 'pcg-framework', 'editor-cpp-api']) {
    assert.equal(statusOf(registry, id), 'PARTIAL', `${id} must not be claimed as verified`);
  }
});

test('foliage route is allowed and forbids replacing the voxel crown with PVE', () => {
  const plan = route('foliage', registry);
  assert.equal(plan.status, 'OK');
  assert.ok(plan.warnings.some((warning) => warning.includes('procedural-vegetation-editor')));
  assert.ok(plan.pipeline.some((step) => step.includes('geometry-validator')));
});

test('route is BLOCKED when a required capability is missing', () => {
  const withoutBaking = {
    ...registry,
    rows: registry.rows.map((row) => (row.id === 'texture-baking' ? { ...row, status: 'MISSING' } : row)),
  };
  const plan = route('foliage', withoutBaking);
  assert.equal(plan.status, 'BLOCKED');
  assert.ok(plan.missing.some((entry) => entry.id === 'texture-baking'));
});

test('every surface task has a route', () => {
  const plans = routeAll(registry);
  assert.equal(plans.length, 4);
  for (const plan of plans) assert.ok(plan.pipeline.length >= 4, `${plan.task} pipeline too short`);
});

test('real control sample passes the geometry validator', () => {
  const result = validateGeometry(evidence.sample_foliage.base, evidence.sample_foliage);
  assert.equal(result.status, 'PASS', JSON.stringify(result.findings.filter((f) => !f.ok), null, 1));
  assert.ok(result.relief.protrusionMax >= 3, `relief ${result.relief.protrusionMax} cm`);
  assert.ok(result.relief.protrusionFraction > 0.02);
});

test('negative control: painted relief on an unchanged mesh is rejected (T16)', () => {
  const forged = forgedPaintedRelief(evidence.sample_foliage);
  const result = validateGeometry(forged.base, forged);
  assert.equal(result.status, 'FAIL');
  assert.equal(result.relief.protrusionMax, 0);
  assert.ok(
    result.findings.some((finding) => ['relief-depth', 'relief-present'].includes(finding.id) && !finding.ok),
    'a painted-only relief must be rejected as having no geometry',
  );
});

test('negative control: a collapsed large form is rejected (T11)', () => {
  const shrunk = JSON.parse(JSON.stringify(evidence.sample_foliage));
  shrunk.detailed.triangles = shrunk.detailed.triangles.map((triangle) =>
    triangle.map((vertex) => [vertex[0] * 0.5, vertex[1] * 0.5, vertex[2]]));
  const result = validateGeometry(shrunk.base, shrunk);
  const failedLargeForm = result.findings.filter((finding) => finding.id.startsWith('large-form') && !finding.ok);
  assert.ok(failedLargeForm.length > 0, 'a half-size silhouette must fail the large-form rule');
});

test('relief and silhouette are recomputed from triangles, not taken from the report', () => {
  const triangles = evidence.sample_foliage.detailed.triangles;
  const box = evidence.sample_foliage.voxels.baseBBox;
  const relief = computeRelief(triangles, box);
  const area = silhouetteArea(triangles, 1);
  assert.ok(relief.protrusionMax > 0);
  assert.ok(area > 10000);
  const shifted = computeRelief(triangles.map((triangle) => triangle.map((vertex) => [vertex[0], vertex[1], vertex[2] + 400])), box);
  assert.ok(shifted.protrusionMax > relief.protrusionMax, 'moving the mesh must change the measurement');
});

test('bark, stone and moss samples pass their own geometry checks', () => {
  for (const id of ['sample_bark', 'sample_stone', 'sample_moss']) {
    const sample = evidence[id];
    const result = validateGeometry(sample.base, sample, { minProtrusionCm: 0 });
    assert.equal(result.status, 'PASS', `${id}: ${JSON.stringify(result.findings.filter((f) => !f.ok))}`);
  }
});

test('stone relief without protrusion still proves geometry through surface variety', () => {
  const result = validateGeometry(evidence.sample_stone.base, evidence.sample_stone, { minProtrusionCm: 0 });
  assert.ok(result.findings.some((finding) => finding.id === 'surface-variety' && finding.ok));
});

test('texture settings are checked against colour space and compression rules', () => {
  const result = validateTextures(evidence.textures);
  assert.equal(result.status, 'PASS', JSON.stringify(result.findings.filter((f) => !f.ok), null, 1));
  assert.equal(result.textures.length, 16);
});

test('negative control: a base colour map marked linear fails the texture check', () => {
  const broken = JSON.parse(JSON.stringify(evidence.textures));
  const bc = broken.imported.find((entry) => entry.asset.endsWith('_BC'));
  bc.srgbNow = false;
  const result = validateTextures(broken);
  assert.equal(result.status, 'FAIL');
  assert.ok(result.findings.some((finding) => finding.id.startsWith('srgb:') && !finding.ok));
});

test('negative control: a normal map with wrong compression fails', () => {
  const broken = JSON.parse(JSON.stringify(evidence.textures));
  const normal = broken.imported.find((entry) => entry.asset.endsWith('_N'));
  normal.compressionNow = '<TextureCompressionSettings.TC_DEFAULT: 0>';
  const result = validateTextures(broken);
  assert.equal(result.status, 'FAIL');
});

test('materials are validated on compiled inputs, not on intent', () => {
  const result = validateMaterials(evidence.materials);
  assert.equal(result.status, 'PASS', JSON.stringify(result.findings.filter((f) => !f.ok), null, 1));
  const foliage = result.materials.find((material) => material.asset === 'M_SurfaceFoliage');
  assert.ok(foliage.textures >= 3);
});

test('negative control: a material with an unconnected base colour fails', () => {
  const broken = JSON.parse(JSON.stringify(evidence.materials));
  const entry = broken.materials.find((material) => material.asset.includes('M_SurfaceBark'));
  entry.inputs = entry.inputs.filter((input) => input.input !== 'MP_BASE_COLOR');
  const result = validateMaterials(broken);
  assert.equal(result.status, 'FAIL');
});

test('method comparison reports the cheapest relief per triangle', () => {
  const comparison = compareMethods(evidence);
  assert.equal(comparison.methods.length, 3);
  const byId = Object.fromEntries(comparison.methods.map((method) => [method.id, method]));
  assert.ok(byId['B-displacement'].triangles > byId['A-geometry'].triangles,
    'displacement must cost more triangles than stamped geometry on the same form');
  assert.equal(comparison.cheapest, 'C-combined', 'coarse geometry + baked maps measured cheapest per triangle');
});

test('instance groups 1/100/500 exist but frame timings are not claimed', () => {
  const scaling = instanceScaling(evidence);
  assert.equal(scaling.complete, true);
  assert.deepEqual(scaling.rows.map((row) => row.count), [1, 100, 500]);
  assert.match(scaling.note, /не сняты/);
});

test('quality gate refuses READY while a known visual defect is open (T17)', () => {
  const gate = qualityGate({ evidence, findingsFile: findings });
  assert.notEqual(gate.status, 'READY_FOR_OWNER_REVIEW');
  assert.ok(gate.blockers.some((blocker) => blocker.id === 'visual-defects'));
  assert.equal(gate.status, 'PARTIAL');
});

test('quality gate blocks when the geometry evidence is missing', () => {
  const gate = qualityGate({ evidence: { ...evidence, sample_foliage: null }, findingsFile: { defects: [], visualEvidence: [] } });
  assert.equal(gate.status, 'BLOCKED');
});

test('quality gate reaches READY only with all defects closed and all states captured', () => {
  const closed = {
    ...findings,
    defects: findings.defects.map((defect) => ({ ...defect, status: 'CLOSED' })),
    visualEvidence: ['A', 'B', 'C', 'D'].map((state) => ({ state, exists: true, file: `${state}.png` })),
  };
  const gate = qualityGate({ evidence, findingsFile: closed });
  assert.equal(gate.status, 'READY_FOR_OWNER_REVIEW', JSON.stringify(gate.blockers));
});

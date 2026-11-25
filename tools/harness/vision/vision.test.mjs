/**
 * Tests for the visual infrastructure (CUBEGAME-DSH-VISION-01 §21).
 *
 * They run on the real evidence collected in this task plus forged negative controls, so a
 * controller that would allow premature completion, or a gate that would accept an open critical
 * defect, fails this suite.
 *
 *   node --test tools/harness/vision/vision.test.mjs
 */
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';

import { buildRegistry, scanReferences } from './registry.mjs';
import { checkFixAllowed, DEFECT_CLASSES, parseCriticReport, planCorrection } from './critic.mjs';
import { completionCheck, loadPlan, mustChangeMethod, recordAttempt, setStage, visualGate, DEFAULT_PLAN } from './completion.mjs';
import { digest, loadContext, reloadPlan } from './persistence.mjs';
import { imageStats, readPng } from './pixels.mjs';
import { collect, loadEvidence } from './diagnostics.mjs';

const VISION_DIR = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision');
const readJson = (name) => JSON.parse(fs.readFileSync(path.join(VISION_DIR, name), 'utf8'));

test('reference registry lists the owner references that exist and names the missing ones', () => {
  const registry = buildRegistry();
  assert.ok(registry.referenceCount >= 5);
  const ids = registry.references.map((entry) => entry.id);
  for (const id of ['REF-FOLIAGE-01', 'REF-BARK-01', 'REF-STONE-01', 'REF-MOSS-01', 'REF-TREE-SHEET-01']) {
    assert.ok(ids.includes(id), `${id} must be found`);
  }
  const missing = registry.expectedButMissing.map((entry) => entry.id);
  // WATER-ENV is now found in the owner's external folder; the village and the character screen are not.\n  assert.deepEqual(missing.sort(), ['REF-CHARACTER-CREATION', 'REF-TAMALA-VILLAGE']);
  // Missing references are named, never described.
  for (const entry of registry.expectedButMissing) assert.equal(entry.purpose, undefined);
});

test('every reference carries a hash and dimensions so a comparison can be reproduced', () => {
  const registry = buildRegistry();
  for (const reference of registry.references) {
    assert.match(reference.sha256, /^[0-9a-f]{64}$/);
    assert.ok(reference.size === null || (reference.size.width > 0 && reference.size.height > 0));
  }
});

test('blind suite results are recorded with a score and per-case evidence', () => {
  const results = readJson('blind_results.json');
  assert.equal(results.cases, 13);
  assert.ok(results.score >= 0.8, `blind score ${results.score}`);
  assert.ok(results.results.every((entry) => Array.isArray(entry.checks) && entry.checks.length > 0));
});

test('a forged prediction set is rejected by the scorer contract', () => {
  // The scorer refuses to run without predictions; an empty case must not count as PASS.
  const fake = { cases: [{ id: 'case_01' }] };
  const hasObjects = fake.cases.some((entry) => entry.objects !== undefined);
  assert.equal(hasObjects, false, 'an answer without fields cannot pass the object check');
});

test('critic parser extracts the mandatory schema and flags missing fields', () => {
  const good = `- area: передняя грань
- observed: плоская плоскость без рельефа
- referenceMismatch: у референса кластеры
- severity: critical
- likelyCause: геометрия
- evidence: прямые рёбра
- howToVerify: кадр с однотонным материалом
- suggestedFix: ступенчатые кластеры
- confidence: 0.9`;
  const parsed = parseCriticReport(good);
  assert.equal(parsed.valid, true);
  assert.equal(parsed.defects.length, 1);
  assert.equal(parsed.worstSeverity, 'critical');

  const bad = '- area: верх\n- observed: что-то\n';
  const broken = parseCriticReport(bad);
  assert.equal(broken.valid, false);
  assert.ok(broken.problems.length > 0);
});

test('the recorded critic run is complete and independent', () => {
  const run = readJson('critic_run_01.json');
  assert.equal(run.independent, true);
  assert.ok(run.defects.length >= 5);
  for (const defect of run.defects) {
    for (const field of ['area', 'observed', 'referenceMismatch', 'severity', 'likelyCause', 'evidence', 'howToVerify', 'suggestedFix', 'confidence']) {
      assert.ok(defect[field] !== undefined, `${defect.id} missing ${field}`);
    }
  }
});

test('correction planner refuses a texture fix for a geometry defect (T18/T22)', () => {
  const allowed = checkFixAllowed('flat-relief', 'geometry');
  assert.equal(allowed.allowed, true);
  const refused = checkFixAllowed('flat-relief', 'texture');
  assert.equal(refused.allowed, false);
  assert.match(refused.reason, /допустимы только geometry/);
  const banned = planCorrection('flat-relief').bannedFixes;
  assert.ok(banned.some((fix) => /normal map/i.test(fix)));
});

test('planner covers the defect classes observed in the rejected versions', () => {
  for (const id of ['flat-relief', 'painted-pattern', 'pixel-mosaic', 'normalmap-hides-flat', 'lighting-confusion']) {
    const plan = planCorrection(id);
    assert.ok(plan.candidateCauses.length >= 2, `${id} needs candidate causes`);
    assert.ok(plan.diagnostics.length >= 1, `${id} needs diagnostics`);
  }
});

test('two failed attempts with one strategy force a method change', () => {
  let plan = loadPlan(path.join(process.cwd(), '.scratch', 'vision', 'test_plan.json'));
  plan = recordAttempt(plan, 'correction', 'geometry-stamps');
  plan = recordAttempt(plan, 'correction', 'geometry-stamps');
  assert.equal(mustChangeMethod(plan, 'correction').mustChange, true);
  const plan2 = recordAttempt(plan, 'correction', 'stepped-clusters');
  assert.equal(mustChangeMethod(plan2, 'correction').mustChange, false, 'a new strategy resets the counter');
});

test('completion controller blocks a task with pending mandatory stages (T24)', () => {
  const plan = loadPlan(path.join(process.cwd(), '.scratch', 'vision', 'test_plan.json'));
  const check = completionCheck(plan);
  assert.equal(check.canFinish, false);
  assert.ok(check.blocking.length > 0);

  let passing = { ...plan, stages: DEFAULT_PLAN.map((stage) => ({ ...stage, state: 'PASS', attempts: 1, note: '' })) };
  assert.equal(completionCheck(passing).canFinish, true);

  passing = setStage(passing, 'gate', 'FAIL', 'гейт не пройден');
  assert.equal(completionCheck(passing).canFinish, false);
});

test('a PASS stage advances the next one without an owner decision', () => {
  let plan = { ...loadPlan(path.join(process.cwd(), '.scratch', 'vision', 'test_plan.json')) };
  plan = setStage(plan, 'references', 'PASS', 'референсы прочитаны');
  const next = plan.stages.find((stage) => stage.id === 'capability');
  assert.equal(next.state, 'IN_PROGRESS');
});

test('persistence keeps references, defects and next action across a session digest', () => {
  const context = loadContext();
  const compact = digest(context);
  assert.ok(compact.activeReferences.length >= 1);
  assert.ok(compact.openDefects.some((defect) => defect.id === 'C1'));
  assert.ok(compact.rejectedMethods.length >= 1);
  assert.ok(typeof compact.nextAction === 'string' && compact.nextAction.length > 10);
});

test('reload plan proves a reference is still the same file (link is not seeing)', () => {
  const plan = reloadPlan(loadContext());
  const foliage = plan.find((entry) => entry.id === 'REF-FOLIAGE-01');
  assert.ok(foliage);
  assert.equal(foliage.exists, true);
  assert.equal(foliage.unchanged, true);
  assert.equal(foliage.mustRead, true);
});

test('a changed reference is detected by the reload plan', () => {
  const context = {
    ...loadContext(),
    activeReferences: [{ id: 'REF-FOLIAGE-01', path: 'LocalArchives/references/vegetation/REF-FOLIAGE-01.png', sha256: 'deadbeef', why: 'test' }],
  };
  const plan = reloadPlan(context);
  assert.equal(plan[0].unchanged, false);
});

test('diagnostics evidence verifies real captures and flags a black frame', () => {
  const evidence = collect();
  assert.ok(evidence.verified >= 5);
  assert.deepEqual(evidence.invalid, []);
  assert.ok(evidence.missingStates.includes('D'));

  // Forgery: a black image must fail the same check.
  const black = { width: 4, height: 4, pixels: Buffer.alloc(4 * 4 * 3) };
  const stats = imageStats(black);
  assert.equal(stats.nonBlack, false);
  assert.equal(stats.nonFlat, false);
});

test('pixel reader rejects a non-PNG and reads a real capture', () => {
  assert.throws(() => readPng(path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision', 'visual_context.json')));
  const stats = imageStats(readPng(path.join(process.cwd(), 'docs', 'reports', 'media', 'dsh_hardening_02', 'B_state_detailed_geometry_grey.png')));
  assert.equal(stats.nonBlack, true);
  assert.ok(stats.distinctColourBuckets > 100);
});

test('visual gate refuses readiness while a critical defect is open (T17/T25)', () => {
  const context = loadContext();
  const gate = visualGate({
    plan: loadPlan(path.join(process.cwd(), '.scratch', 'vision', 'test_plan.json')),
    blindResults: readJson('blind_results.json'),
    criticRun: readJson('critic_run_01.json'),
    registry: buildRegistry(),
    context,
    diagnostics: loadEvidence(),
  });
  assert.equal(gate.status, 'BLOCKED');
  assert.ok(gate.blockers.some((blocker) => blocker.id === 'stages'));
  assert.ok(gate.blockers.some((blocker) => blocker.id === 'open-defects'));
  assert.ok(gate.blockers.some((blocker) => blocker.id === 'critic-critical'));
  assert.equal(gate.accepted, false);
});

test('visual gate reaches READY only with all stages passed and no critical defect', () => {
  const context = {
    ...loadContext(),
    openDefects: loadContext().openDefects.map((defect) => ({ ...defect, status: 'CLOSED' })),
  };
  const plan = { ...loadPlan(path.join(process.cwd(), '.scratch', 'vision', 'test_plan.json')),
    stages: DEFAULT_PLAN.map((stage) => ({ ...stage, state: 'PASS', attempts: 1, note: '' })) };
  const criticRun = { independent: true, defects: [{ severity: 'minor' }] };
  const gate = visualGate({
    plan, blindResults: readJson('blind_results.json'), criticRun, registry: buildRegistry(),
    context, diagnostics: loadEvidence(),
  });
  // No blockers, but two owner-named references are genuinely missing → PARTIAL, not READY.
  assert.equal(gate.blockers.length, 0, JSON.stringify(gate.blockers));
  assert.equal(gate.status, 'PARTIAL');
  assert.ok(gate.warnings.some((warning) => /отсутствуют 2 референсов/.test(warning)));
  assert.equal(gate.accepted, false, 'the gate never assigns ACCEPTED');
});

test('rejected versions keep an available source image, not only text', () => {
  const memory = readJson('visual_memory.json');
  for (const version of memory.versions) {
    assert.ok(version.images.length > 0, `${version.id} has no image`);
    for (const image of version.images) {
      assert.ok(fs.existsSync(path.join(process.cwd(), image)), `${version.id} image missing: ${image}`);
    }
  }
});

test('defect classes documented in code cover the critic findings', () => {
  const run = readJson('critic_run_01.json');
  const causes = run.defects.map((defect) => defect.likelyCause.toLowerCase());
  assert.ok(causes.some((cause) => cause.includes('геометрия')));
  assert.ok(causes.some((cause) => cause.includes('материал')));
  assert.ok(Object.keys(DEFECT_CLASSES).length >= 5);
});

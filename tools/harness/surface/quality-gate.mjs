/**
 * Visual Quality Gate (CUBEGAME-DSH-HARDENING-02 §22, T17).
 *
 * The gate is the only place allowed to produce a "ready" status, and it must be impossible
 * to reach that status while a known visual defect is open or while the mandatory evidence
 * is missing. It never judges art: it enforces that the owner's art criteria were checked by
 * someone who could see the result, and that the technical checks passed.
 *
 * Status vocabulary:
 *   BLOCKED  — a mandatory technical check failed or the evidence is absent
 *   PARTIAL  — technical checks pass, but a known visual defect or missing visual review
 *   READY_FOR_OWNER_REVIEW — everything mandatory passed, no open defect
 */
import { validateGeometry } from './validate-geometry.mjs';
import { validateMaterials, validateTextures } from './validate-material.mjs';
import { compareMethods } from './performance.mjs';

export const MANDATORY_EVIDENCE = ['A', 'B', 'C', 'D'];

export function qualityGate({ evidence, findingsFile, rules = {} }) {
  const blockers = [];
  const warnings = [];
  const sections = {};

  if (!evidence.sample_foliage) {
    blockers.push({ id: 'geometry-sample', detail: 'нет снимка контрольного образца (sample_foliage.json)' });
  } else {
    const geometry = validateGeometry(evidence.sample_foliage.base, evidence.sample_foliage, rules.geometry);
    sections.geometry = { status: geometry.status, relief: geometry.relief, silhouette: geometry.silhouette,
      failed: geometry.findings.filter((f) => !f.ok && f.weight === 'error').map((f) => f.id) };
    if (geometry.status !== 'PASS') blockers.push({ id: 'geometry', detail: `провалены проверки: ${sections.geometry.failed.join(', ')}` });
  }

  const material = validateMaterials(evidence.materials);
  sections.material = { status: material.status,
    failed: material.findings.filter((f) => !f.ok && f.weight === 'error').map((f) => f.id) };
  if (material.status !== 'PASS') blockers.push({ id: 'material', detail: `провалены проверки: ${sections.material.failed.join(', ')}` });

  const textures = validateTextures(evidence.textures);
  sections.textures = { status: textures.status,
    failed: textures.findings.filter((f) => !f.ok && f.weight === 'error').map((f) => f.id),
    warnings: textures.findings.filter((f) => !f.ok && f.weight === 'warning').map((f) => f.id) };
  if (textures.status !== 'PASS') blockers.push({ id: 'textures', detail: `провалены проверки: ${sections.textures.failed.join(', ')}` });
  warnings.push(...sections.textures.warnings);

  const performance = compareMethods(evidence);
  sections.performance = { methods: performance.methods, cheapest: performance.cheapest,
    warnings: performance.findings.filter((f) => !f.ok).map((f) => f.id) };
  warnings.push(...sections.performance.warnings);

  // Visual evidence: the four view states must exist as files and be non-trivial.
  const visual = findingsFile?.visualEvidence ?? [];
  const captured = new Set(visual.filter((entry) => entry.exists).map((entry) => entry.state));
  const missingStates = MANDATORY_EVIDENCE.filter((state) => !captured.has(state));
  sections.visualEvidence = { captured: [...captured], missing: missingStates };
  if (missingStates.length > 0) {
    warnings.push(`нет визуальных доказательств состояний: ${missingStates.join(', ')}`);
  }

  const defects = (findingsFile?.defects ?? []).filter((defect) => defect.status !== 'CLOSED');
  if (defects.length > 0) {
    blockers.push({ id: 'visual-defects', detail: defects.map((defect) => `${defect.id}: ${defect.detail}`).join(' | ') });
  }

  let status = 'READY_FOR_OWNER_REVIEW';
  if (blockers.length > 0) {
    const onlyVisual = blockers.every((blocker) => blocker.id === 'visual-defects') && sections.geometry?.status === 'PASS';
    status = onlyVisual ? 'PARTIAL' : 'BLOCKED';
  } else if (missingStates.length > 0) {
    status = 'PARTIAL';
  }

  return {
    status,
    blockers,
    warnings,
    sections,
    requiresOwnerReview: true,
    note: 'Гейт не присваивает ACCEPTED и не оценивает художественное качество вместо владельца.',
  };
}

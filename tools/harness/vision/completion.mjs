#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §19/§20/§22 — Task Completion Controller and Visual Quality Gate.
 *
 * The controller exists because the real failure of the previous iterations was premature
 * completion: the task ended while mandatory stages were unstarted. It keeps a compact stage
 * plan, auto-advances after PASS, and refuses "done" while any mandatory stage is not PASS.
 *
 * Usage (through `cg visual plan ...`): see tools/harness/cg.mjs.
 */
import fs from 'node:fs';
import path from 'node:path';

export const STAGE_STATES = ['PENDING', 'IN_PROGRESS', 'PASS', 'FAIL', 'BLOCKED', 'NOT_RUN'];

export const DEFAULT_PLAN = [
  { id: 'references', title: 'актуальные референсы получены и проверены', mandatory: true },
  { id: 'capability', title: 'возможности зрения проверены слепым тестом', mandatory: true },
  { id: 'method', title: 'метод реализации выбран по измеренной причине', mandatory: true },
  { id: 'sample', title: 'изолированный контрольный образец создан', mandatory: true },
  { id: 'evidence', title: 'фактические визуальные данные получены (кадры)', mandatory: true },
  { id: 'critic', title: 'независимая визуальная оценка выполнена', mandatory: true },
  { id: 'defects', title: 'дефекты зафиксированы с причинами', mandatory: true },
  { id: 'correction', title: 'локальное исправление выполнено и проверено', mandatory: true },
  { id: 'improvement', title: 'улучшение подтверждено повторной оценкой', mandatory: true },
  { id: 'gate', title: 'финальный визуальный гейт пройден', mandatory: true },
];

const PLAN_FILE = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision', 'task_plan.json');

export function loadPlan(file = PLAN_FILE) {
  if (!fs.existsSync(file)) {
    return {
      taskId: 'CUBEGAME-DSH-VISION-01',
      createdAt: new Date().toISOString(),
      stages: DEFAULT_PLAN.map((stage) => ({ ...stage, state: 'PENDING', note: '', attempts: 0, strategy: '' })),
    };
  }
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

export function savePlan(plan, file = PLAN_FILE) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, `${JSON.stringify(plan, null, 1)}\n`, 'utf8');
  return plan;
}

export function setStage(plan, id, state, note = '', extra = {}) {
  if (!STAGE_STATES.includes(state)) throw new Error(`bad stage state: ${state}`);
  const stages = plan.stages.map((stage) =>
    (stage.id === id ? { ...stage, state, note, updatedAt: new Date().toISOString(), ...extra } : stage));
  if (!stages.some((stage) => stage.id === id)) throw new Error(`unknown stage: ${id}`);
  // autoAdvance returns a plan, not a stage list: take its stages, otherwise `stages` becomes
  // the whole plan object (caught by the "plan.stages.filter is not a function" test failure).
  return autoAdvance({ ...plan, stages });
}

/** After a PASS, the next mandatory stage becomes IN_PROGRESS — no owner decision needed. */
export function autoAdvance(plan) {
  const stages = [...plan.stages];
  for (let index = 0; index < stages.length; index += 1) {
    if (stages[index].state !== 'PASS') {
      if (stages[index].state === 'PENDING') stages[index] = { ...stages[index], state: 'IN_PROGRESS', startedAt: new Date().toISOString() };
      break;
    }
  }
  return { ...plan, stages };
}

/** Record one attempt at a stage with a named strategy (used for the "two failures → change method"). */
export function recordAttempt(plan, id, strategy) {
  const stages = plan.stages.map((stage) => {
    if (stage.id !== id) return stage;
    const sameStrategy = stage.strategy === strategy;
    return {
      ...stage,
      attempts: sameStrategy ? stage.attempts + 1 : 1,
      strategy,
      updatedAt: new Date().toISOString(),
    };
  });
  return { ...plan, stages };
}

export function mustChangeMethod(plan, id) {
  const stage = plan.stages.find((entry) => entry.id === id);
  if (!stage) throw new Error(`unknown stage: ${id}`);
  return { mustChange: stage.attempts >= 2, attempts: stage.attempts, strategy: stage.strategy };
}

/** The controller's refusal: what is missing before a task can be reported finished. */
export function completionCheck(plan) {
  const blocking = plan.stages.filter((stage) => stage.mandatory && stage.state !== 'PASS');
  return {
    canFinish: blocking.length === 0,
    blocking: blocking.map((stage) => ({ id: stage.id, state: stage.state, title: stage.title })),
    message: blocking.length === 0
      ? 'все обязательные этапы PASS'
      : `нельзя завершать: обязательные этапы не PASS — ${blocking.map((stage) => `${stage.id}=${stage.state}`).join(', ')}`,
  };
}

/** Summary for the report and for the gate. */
export function planSummary(plan) {
  return {
    taskId: plan.taskId,
    stages: plan.stages.map((stage) => ({ id: stage.id, state: stage.state, attempts: stage.attempts, note: stage.note })),
    counts: plan.stages.reduce((acc, stage) => {
      acc[stage.state] = (acc[stage.state] ?? 0) + 1;
      return acc;
    }, {}),
    completion: completionCheck(plan),
  };
}

/**
 * Final visual gate. It never grants acceptance; it decides whether the *evidence package* is
 * complete, and refuses readiness while a critical visual defect is open.
 */
export function visualGate({ plan, blindResults, criticRun, registry, context, diagnostics }) {
  const blockers = [];
  const warnings = [];

  const completion = completionCheck(plan);
  if (!completion.canFinish) blockers.push({ id: 'stages', detail: completion.message });

  if (!blindResults) blockers.push({ id: 'blind', detail: 'нет результатов слепого теста зрения' });
  else if (blindResults.score < 0.8) warnings.push(`слепой тест ${(blindResults.score * 100).toFixed(0)}% — ниже 80%`);

  if (!criticRun) blockers.push({ id: 'critic', detail: 'независимая визуальная оценка не выполнялась' });
  else {
    if (criticRun.independent !== true) warnings.push('критик работал в том же контексте — независимость не подтверждена');
    const critical = (criticRun.defects ?? []).filter((defect) => /critical/i.test(String(defect.severity)));
    if (critical.length > 0) blockers.push({ id: 'critic-critical', detail: `критических дефектов: ${critical.length}` });
  }

  const missingRefs = (registry?.expectedButMissing ?? []).length;
  if (missingRefs > 0) warnings.push(`отсутствуют ${missingRefs} референсов, названных владельцем`);

  const openDefects = (context?.openDefects ?? []).filter((defect) => defect.status !== 'CLOSED');
  const criticalOpen = openDefects.filter((defect) => /critical|major/i.test(String(defect.severity)));
  if (criticalOpen.length > 0) {
    blockers.push({ id: 'open-defects', detail: criticalOpen.map((defect) => `${defect.id}:${defect.severity}`).join(', ') });
  }

  if (!diagnostics || (diagnostics.captures ?? []).length === 0) {
    warnings.push('нет зафиксированных диагностических кадров UE');
  } else if ((diagnostics.captures ?? []).some((capture) => capture.nonBlack === false)) {
    blockers.push({ id: 'diagnostics', detail: 'есть чёрный кадр — доказательство недействительно' });
  }

  const status = blockers.length > 0 ? 'BLOCKED' : warnings.length > 0 ? 'PARTIAL' : 'READY_FOR_OWNER_REVIEW';
  return {
    status,
    blockers,
    warnings,
    accepted: false,
    note: 'Гейт не присваивает ACCEPTED: художественную приёмку делает владелец.',
  };
}

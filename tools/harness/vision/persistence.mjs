#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §9 — Visual Context Persistence.
 *
 * A link to an image is not the same as seeing it. This module keeps the compact state a new
 * step or a new session needs (which references are active, the owner's latest remarks, rejected
 * methods, open defects, next action) and produces an explicit *reload plan*: the list of files
 * that must be read again with `read_image` before any artistic comparison.
 *
 * State file: docs/agents/experience/vision/visual_context.json
 * Usage: node tools/harness/vision/persistence.mjs [--show] [--reload] [--set key=json]
 */
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

const STATE = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision', 'visual_context.json');

const DEFAULTS = {
  taskId: 'CUBEGAME-DSH-VISION-01',
  updatedAt: null,
  ownerRemarks: [],
  activeReferences: [],
  acceptedDecisions: [],
  rejectedMethods: [],
  openDefects: [],
  nextAction: '',
  lastCriticRun: null,
  reloadProtocol: [
    'Перед художественным сравнением прочитать каждое активное изображение через read_image.',
    'Не полагаться на текстовое описание референса: описание не заменяет изображение.',
    'После сокращения контекста или новой сессии выполнить reload; шаг без reload считается непроверенным.',
  ],
};

export function loadContext() {
  if (!fs.existsSync(STATE)) return { ...DEFAULTS };
  const raw = JSON.parse(fs.readFileSync(STATE, 'utf8'));
  return { ...DEFAULTS, ...raw };
}

export function saveContext(context) {
  const next = { ...context, updatedAt: new Date().toISOString() };
  fs.mkdirSync(path.dirname(STATE), { recursive: true });
  fs.writeFileSync(STATE, `${JSON.stringify(next, null, 1)}\n`, 'utf8');
  return next;
}

/** Register a reference as active for the current artistic work. */
export function activateReference(context, entry) {
  const active = context.activeReferences.filter((item) => item.id !== entry.id);
  active.push({ id: entry.id, path: entry.path, sha256: entry.sha256, why: entry.why ?? '' });
  return { ...context, activeReferences: active };
}

export function addOwnerRemark(context, remark) {
  return { ...context, ownerRemarks: [...context.ownerRemarks, { at: new Date().toISOString(), text: remark }].slice(-40) };
}

export function addDefect(context, defect) {
  const openDefects = context.openDefects.filter((item) => item.id !== defect.id);
  openDefects.push({ ...defect, at: new Date().toISOString() });
  return { ...context, openDefects };
}

export function closeDefect(context, id, note) {
  return {
    ...context,
    openDefects: context.openDefects.map((defect) =>
      (defect.id === id ? { ...defect, status: 'CLOSED', closedAt: new Date().toISOString(), closeNote: note ?? '' } : defect)),
  };
}

export function rejectMethod(context, method) {
  return { ...context, rejectedMethods: [...context.rejectedMethods, { at: new Date().toISOString(), method }].slice(-30) };
}

/** Which files must be read again before comparing, and whether they still match their hash. */
export function reloadPlan(context) {
  return context.activeReferences.map((entry) => {
    const absolute = path.join(process.cwd(), entry.path);
    const exists = fs.existsSync(absolute);
    let currentSha = null;
    if (exists) currentSha = crypto.createHash('sha256').update(fs.readFileSync(absolute)).digest('hex');
    return {
      id: entry.id,
      path: entry.path,
      mustRead: true,
      exists,
      unchanged: currentSha !== null && currentSha === entry.sha256,
      sha256: entry.sha256,
      why: entry.why,
    };
  });
}

/** Compact digest for a new session: small enough to paste, complete enough to act. */
export function digest(context) {
  return {
    taskId: context.taskId,
    updatedAt: context.updatedAt,
    activeReferences: context.activeReferences.map((entry) => ({ id: entry.id, path: entry.path, why: entry.why })),
    openDefects: context.openDefects.filter((defect) => defect.status !== 'CLOSED').map((defect) => ({
      id: defect.id, detail: defect.detail, severity: defect.severity, cause: defect.likelyCause ?? null,
    })),
    ownerRemarks: context.ownerRemarks.slice(-3).map((remark) => remark.text),
    rejectedMethods: context.rejectedMethods.slice(-5).map((entry) => entry.method),
    nextAction: context.nextAction,
    reloadRequired: context.activeReferences.length,
  };
}

function main() {
  const args = process.argv.slice(2);
  const context = loadContext();
  if (args.includes('--reload')) {
    console.log(JSON.stringify({ reload: reloadPlan(context), note: 'прочитать каждое изображение через read_image' }, null, 1));
    return;
  }
  if (args.includes('--set')) {
    const index = args.indexOf('--set');
    const pair = args[index + 1] ?? '';
    const [key, raw] = pair.split('=');
    if (!key || raw === undefined) throw new Error('usage: --set nextAction="..."');
    let value;
    try {
      value = JSON.parse(raw);
    } catch {
      value = raw;
    }
    const saved = saveContext({ ...context, [key]: value });
    console.log(JSON.stringify({ saved: key, updatedAt: saved.updatedAt }, null, 1));
    return;
  }
  if (!fs.existsSync(STATE)) saveContext(context);
  console.log(JSON.stringify(digest(context), null, 1));
}

if (process.argv[1]?.endsWith('persistence.mjs')) main();

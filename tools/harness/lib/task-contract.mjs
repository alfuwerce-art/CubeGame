/**
 * Task Scope Contract — the machine-readable boundary of one task.
 *
 * The agent writes this contract itself from an ordinary owner message (ETAP 5);
 * the owner never has to author it. The contract is the only thing that widens what
 * the guard permits, so it must stay narrow, explicit and reviewable.
 *
 * Scope of a contract (all optional except `taskId` and `goal`):
 *   allowedPaths      workspace-relative or absolute file/dir prefixes for writes
 *   allowedTools      glob patterns of DSH tool names allowed to mutate
 *   ue.allowedToolsets  toolset names whose tools may be called on the UE MCP surface
 *   ue.allowedTools     explicit `Toolset.Tool` entries / globs
 *   ue.allowedPackages  `/Game/...` prefixes that may be created or modified
 *   ue.allowedLevels    levels that may be current while mutating (open map allowlist)
 *   ue.allowLighting    true only when the owner asked for lighting work
 *   protected         extra protected entries for this task
 *   checks            mandatory checks before completion
 *   stopConditions    when to stop instead of improvising
 */
import fs from 'node:fs';
import path from 'node:path';
import { repoRoot } from './paths.mjs';

/** Fields every contract must carry. */
const REQUIRED = ['taskId', 'goal'];

/** Build a contract with defaults; validation is separate so callers can report. */
export function makeContract(input = {}) {
  return {
    taskId: input.taskId ?? '',
    goal: input.goal ?? '',
    createdAt: input.createdAt ?? new Date().toISOString(),
    branch: input.branch ?? '',
    allowedPaths: input.allowedPaths ?? [],
    forbiddenPaths: input.forbiddenPaths ?? [],
    allowedTools: input.allowedTools ?? [],
    ue: {
      allowedToolsets: input.ue?.allowedToolsets ?? [],
      allowedTools: input.ue?.allowedTools ?? [],
      allowedPackages: input.ue?.allowedPackages ?? [],
      allowedLevels: input.ue?.allowedLevels ?? [],
      allowLighting: input.ue?.allowLighting === true,
      allowForeignProject: input.ue?.allowForeignProject === true,
    },
    protected: input.protected ?? { packagePrefixes: [], actorClasses: [] },
    checks: input.checks ?? [],
    stopConditions: input.stopConditions ?? [],
    visualReview: input.visualReview ?? false,
    notes: input.notes ?? '',
  };
}

/** @returns {string[]} list of problems; empty means valid */
export function validateContract(contract) {
  const problems = [];
  if (!contract || typeof contract !== 'object') return ['контракт отсутствует или не объект'];
  for (const field of REQUIRED) {
    if (typeof contract[field] !== 'string' || contract[field].trim() === '') problems.push(`обязательное поле ${field} пусто`);
  }
  if (contract.ue && contract.ue.allowedPackages && !Array.isArray(contract.ue.allowedPackages)) problems.push('ue.allowedPackages должен быть массивом');
  for (const pkg of contract.ue?.allowedPackages ?? []) {
    if (typeof pkg !== 'string' || !pkg.startsWith('/Game/')) problems.push(`пакет вне /Game/: ${pkg}`);
  }
  for (const tool of contract.ue?.allowedToolsets ?? []) {
    if (typeof tool !== 'string' || tool.trim() === '') problems.push('пустое имя toolset в ue.allowedToolsets');
  }
  return problems;
}

/** Convert a glob (`*`, `**`, `?`) into a RegExp. */
export function globToRegExp(glob) {
  const escaped = String(glob)
    .replace(/[.+^${}()|[\]\\]/g, '\\$&')
    .replace(/\*\*/g, '\u0000')
    .replace(/\*/g, '[^/]*')
    .replace(/\u0000/g, '.*')
    .replace(/\?/g, '.');
  return new RegExp(`^${escaped}$`, 'i');
}

/** True when `value` matches any pattern (exact match or glob). */
export function matchesAny(value, patterns = []) {
  if (!value) return false;
  const target = String(value);
  return patterns.some((pattern) => {
    if (typeof pattern !== 'string') return false;
    if (pattern === target) return true;
    if (!pattern.includes('*') && !pattern.includes('?')) {
      // Prefix match for paths: "/Game/A/" allows "/Game/A/B".
      return target.toLowerCase().startsWith(pattern.toLowerCase());
    }
    return globToRegExp(pattern).test(target);
  });
}

/** Resolve a possibly relative path against the workspace root. */
export function resolveInWorkspace(filePath) {
  if (typeof filePath !== 'string' || filePath.trim() === '') return '';
  return path.win32.isAbsolute(filePath) ? path.win32.normalize(filePath) : path.win32.resolve(repoRoot, filePath);
}

/** Persist a contract for humans and tools (`docs/agents/tasks/<taskId>.json`). */
export function contractPath(taskId) {
  return path.join(repoRoot, 'docs', 'agents', 'tasks', `${taskId}.json`);
}

export function saveContractFile(contract) {
  const file = contractPath(contract.taskId);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, `${JSON.stringify(contract, null, 2)}\n`, 'utf8');
  return file;
}

/**
 * Filesystem layout of the CubeGame harness guard.
 *
 * Versioned rules live in `.dsh/guard.config.json`; volatile runtime state (task
 * contract, UE snapshot, retry counters, checkpoints) lives in `.dsh/state/`, which
 * is local-only and never committed.
 */
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));

/** Repository root (`D:\Projects\CubeGame`) — two levels above `tools/harness/lib`. */
export const repoRoot = path.resolve(here, '..', '..', '..');

export const dshDir = path.join(repoRoot, '.dsh');
export const configPath = path.join(dshDir, 'guard.config.json');
export const stateDir = path.join(dshDir, 'state');
export const statePath = path.join(stateDir, 'harness-state.json');
export const auditPath = path.join(stateDir, 'audit.jsonl');
export const checkpointDir = path.join(stateDir, 'checkpoints');

/** Normalise a Windows path for comparison: lowercase, forward slashes, no trailing slash. */
export function normalizePath(value) {
  if (typeof value !== 'string') return '';
  return value.replace(/\\/g, '/').replace(/\/+$/, '').toLowerCase();
}

/** True when `candidate` equals `base` or sits inside it. */
export function isInside(candidate, base) {
  const a = normalizePath(candidate);
  const b = normalizePath(base);
  if (!a || !b) return false;
  return a === b || a.startsWith(`${b}/`);
}

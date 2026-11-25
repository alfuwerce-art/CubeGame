/**
 * Runtime state of the CubeGame guard.
 *
 * The state file is the only channel shared by three consumers that must agree:
 *   1. the DSH plugin inside the Harness host process (`plugins/cubegame-dev-preset/enforce`),
 *   2. the `cg` command line used by the agent and by tests,
 *   3. the report/audit trail.
 *
 * Reads are tolerant: a missing or corrupt file yields the default state instead of
 * crashing the Host process. Writes are atomic (tmp + rename) to survive a crash
 * mid-write and to keep concurrent readers from seeing a half-written file.
 */
import fs from 'node:fs';
import path from 'node:path';
import { statePath, stateDir } from './paths.mjs';

export const STATE_VERSION = 2;

/** @returns {object} a fresh default state */
export function defaultState() {
  return {
    version: STATE_VERSION,
    updatedAt: null,
    /** Active task contract, or null when no task has been started. */
    contract: null,
    /** Last owner instruction seen by the plugin (survives compaction). */
    owner: { text: '', at: null, source: '' },
    /** Stop mode: mutating operations and UE calls are refused until resumed. */
    stop: { active: false, reason: '', at: null },
    /** Cached UE facts used by the synchronous guard (see lib/ue-process.mjs). */
    ue: {
      at: null,
      ok: false,
      error: '',
      mcpUrl: null,
      mcpPid: null,
      project: null,
      engine: null,
      level: null,
      editors: [],
    },
    /** Auxiliary-operation budget bookkeeping. */
    retry: { ops: {} },
    /** Blocked/denied decisions, newest last (bounded). */
    denials: [],
    /** Counters for the report: tool calls, blocks, retries, editor launches. */
    counters: { calls: 0, blocked: 0, ueLaunches: 0, retries: 0 },
  };
}

/** @returns {object} current state (never throws) */
export function readState() {
  try {
    const raw = fs.readFileSync(statePath, 'utf8');
    const parsed = JSON.parse(raw);
    if (!parsed || typeof parsed !== 'object') return defaultState();
    return { ...defaultState(), ...parsed };
  } catch {
    return defaultState();
  }
}

/** Atomically persist state. */
export function writeState(state) {
  const next = { ...state, version: STATE_VERSION, updatedAt: new Date().toISOString() };
  fs.mkdirSync(stateDir, { recursive: true });
  const tmp = path.join(stateDir, `.harness-state.${process.pid}.tmp`);
  fs.writeFileSync(tmp, `${JSON.stringify(next, null, 2)}\n`, 'utf8');
  fs.renameSync(tmp, statePath);
  return next;
}

/** Read-modify-write helper. Mutator receives the state and may change it in place. */
export function updateState(mutator) {
  const state = readState();
  const result = mutator(state);
  const saved = writeState(state);
  return result === undefined ? saved : result;
}

/** Append one audit record (JSONL). Never throws: auditing must not break policy. */
export function appendAudit(record) {
  try {
    fs.mkdirSync(stateDir, { recursive: true });
    fs.appendFileSync(
      path.join(stateDir, 'audit.jsonl'),
      `${JSON.stringify({ at: new Date().toISOString(), ...record })}\n`,
      'utf8',
    );
  } catch {
    // Silent by design.
  }
}

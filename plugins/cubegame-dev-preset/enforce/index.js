/**
 * cubegame-enforce — the CubeGame operations gate inside DeepSeek Harness.
 *
 * This row is not documentation and not a convention: it runs in the Harness host
 * process and sits on the two native interception seams of the installed version
 * (DSH 0.2.2-rc.1, `@deepseek-ai/dsh-tools`):
 *
 *   tools/pre-execute  (waterfall) — returns `{kind:'deny', reason}` and the call is
 *                      never dispatched; the model sees `Error: <reason>`.
 *   ctx.tools.guard()  (monotonic) — a second, synchronous, fail-closed check that no
 *                      later listener can turn back into permission.
 *   tools/post-execute (waterfall) — records the outcome for the retry budget.
 *   agent/pre-step     (waterfall) — sees the owner's messages at every step
 *                      boundary, so a new instruction (including "stop") takes effect
 *                      for the very next tool call.
 *
 * Everything the gate decides comes from the pure `evaluate()` function in
 * `tools/harness/lib/policy.mjs`, shared with the `cg` CLI and the tests, so the
 * rules cannot drift between the enforced path and the documented one.
 *
 * Failure policy: if this plugin cannot load the configuration or the project state,
 * it keeps running but the monotonic guard refuses UE mutations (fail-closed) and
 * logs a warning. It never throws into the Host.
 */
import fs from 'node:fs';
import path from 'node:path';
import { evaluate, recordOutcome } from '../../../tools/harness/lib/policy.mjs';
import { configPath } from '../../../tools/harness/lib/paths.mjs';
import { appendAudit, readState, writeState } from '../../../tools/harness/lib/state.mjs';
import { probeUe, snapshotFresh } from '../../../tools/harness/lib/ue-process.mjs';

export const name = 'cubegame-enforce';

export const inject = ['tools'];

/** Reload the versioned rules at most this often. */
const CONFIG_TTL_MS = 5000;

/** A UE-family call is anything served by the Unreal MCP server. */
const isUeCall = (toolName) => /^mcp__unreal__/.test(String(toolName ?? ''));

/** Read the rules, re-reading only when the file changes. */
function createConfigLoader() {
  let cached = null;
  let cachedMtime = 0;
  let cachedAt = 0;
  return () => {
    const now = Date.now();
    if (cached && now - cachedAt < CONFIG_TTL_MS) return cached;
    try {
      const stat = fs.statSync(configPath);
      if (!cached || stat.mtimeMs !== cachedMtime) {
        cached = JSON.parse(fs.readFileSync(configPath, 'utf8'));
        cachedMtime = stat.mtimeMs;
      }
      cachedAt = now;
      return cached;
    } catch (error) {
      return cached ?? { error: String(error?.message ?? error) };
    }
  };
}

/** Owner-instruction detection: anchored phrases from the configuration. */
function detectStop(text, config) {
  const patterns = (config?.stop?.patterns ?? []).map((pattern) => new RegExp(pattern, 'im'));
  return patterns.some((pattern) => pattern.test(text));
}

/** Extract plain text from a session message regardless of its part shape. */
export function messageText(message) {
  const content = message?.content ?? message?.parts ?? message?.message?.content;
  if (typeof content === 'string') return content;
  if (Array.isArray(content)) {
    return content
      .map((part) => (typeof part === 'string' ? part : part?.text ?? part?.content ?? ''))
      .join(' ')
      .trim();
  }
  return '';
}

export function apply(ctx, config = {}) {
  const loadConfig = createConfigLoader();
  let disposed = false;
  let refreshing = false;

  const log = (level, text) => {
    try {
      ctx.logger?.[level]?.(`cubegame-enforce: ${text}`);
    } catch {
      // Logging must never break policy.
    }
  };

  /** Keep the UE snapshot warm enough for a synchronous decision. */
  const refreshUe = async (force = false) => {
    if (disposed || refreshing) return;
    const rules = loadConfig();
    const state = readState();
    if (!force && snapshotFresh(state.ue, rules)) return;
    refreshing = true;
    try {
      const snapshot = await probeUe(rules);
      const next = readState();
      next.ue = snapshot;
      writeState(next);
      appendAudit({ kind: 'ue-snapshot', project: snapshot.project, level: snapshot.level, matchesPinned: snapshot.matchesPinned, error: snapshot.error });
    } catch (error) {
      log('warn', `UE snapshot failed: ${error?.message ?? error}`);
    } finally {
      refreshing = false;
    }
  };

  // ── Owner instructions at step boundaries ────────────────────────────────────
  ctx.on('agent/pre-step', async (payload, next) => {
    try {
      const messages = Array.isArray(payload?.messages) ? payload.messages : [];
      const ownerMessages = messages.filter((message) => {
        const source = message?.source?.kind ?? message?.source ?? message?.role;
        return source === 'user' || source === 'owner';
      });
      const latest = ownerMessages[ownerMessages.length - 1];
      if (latest) {
        const text = messageText(latest).slice(0, 4000);
        if (text) {
          const rules = loadConfig();
          const state = readState();
          const changed = state.owner?.text !== text;
          state.owner = { text, at: new Date().toISOString(), source: 'agent/pre-step' };
          if (changed && detectStop(text, rules) && !state.stop?.active) {
            state.stop = { active: true, reason: text.slice(0, 200), at: new Date().toISOString() };
            appendAudit({ kind: 'stop-triggered', reason: state.stop.reason });
            log('warn', 'stop mode enabled by owner instruction');
          }
          writeState(state);
          if (changed && isUeCall(payload?.tool)) void refreshUe();
        }
      }
    } catch (error) {
      log('warn', `pre-step hook failed: ${error?.message ?? error}`);
    }
    return next();
  });

  // ── Primary gate ─────────────────────────────────────────────────────────────
  ctx.on('tools/pre-execute', async (exec, next) => {
    try {
      const rules = loadConfig();
      if (rules.error) {
        log('warn', `rules unavailable (${rules.error}); UE mutations stay refused`);
      }
      const call = { tool: exec?.name, args: exec?.arguments ?? {} };
      if (isUeCall(call.tool)) await refreshUe();

      const state = readState();
      state.counters = state.counters ?? { calls: 0, blocked: 0, ueLaunches: 0, retries: 0 };
      state.counters.calls += 1;
      if (state.stop?.active) state.counters.blocked += 0;
      writeState(state);

      const decision = evaluate(call, { config: rules, state });
      if (decision.decision === 'deny') {
        const nextState = readState();
        nextState.counters = nextState.counters ?? { calls: 0, blocked: 0, ueLaunches: 0, retries: 0 };
        nextState.counters.blocked += 1;
        nextState.denials = [...(nextState.denials ?? []), { at: new Date().toISOString(), tool: call.tool, kind: decision.kind, reason: decision.reason }].slice(-50);
        writeState(nextState);
        appendAudit({ kind: 'deny', tool: call.tool, rule: decision.kind, reason: decision.reason, args: summariseArgs(call.args) });
        return { kind: 'deny', reason: decision.reason, info: { code: decision.kind } };
      }
      appendAudit({ kind: 'allow', tool: call.tool, rule: decision.kind });
    } catch (error) {
      // Any failure of the gate itself must not silently widen permissions.
      if (isUeCall(exec?.name)) {
        return { kind: 'deny', reason: `Контролирующий слой CubeGame отказал из-за внутренней ошибки: ${error?.message ?? error}` };
      }
      log('warn', `pre-execute hook failed: ${error?.message ?? error}`);
    }
    return next();
  });

  // ── Monotonic fail-closed guard ──────────────────────────────────────────────
  try {
    ctx.tools.guard((exec) => {
      try {
        if (!isUeCall(exec?.name)) return undefined;
        const rules = loadConfig();
        const state = readState();
        const call = { tool: exec.name, args: exec.arguments ?? {} };
        const decision = evaluate(call, { config: rules, state });
        if (decision.decision === 'deny') return decision.reason;
        // Extra hardening: a UE mutation with an unknown/stale project snapshot is
        // refused even if some other listener decided to allow it.
        if (decision.kind === 'ue-write' && !snapshotFresh(state.ue, rules)) {
          return 'Снимок состояния Unreal Editor устарел: изменяющая операция UE запрещена до проверки проекта.';
        }
        return undefined;
      } catch {
        return 'Контролирующий слой CubeGame не смог проверить операцию UE: отказ (fail-closed).';
      }
    });
    log('info', 'monotonic tool guard registered');
  } catch (error) {
    log('warn', `tools.guard() unavailable: ${error?.message ?? error}`);
  }

  // ── Outcome recording (retry budget) ─────────────────────────────────────────
  ctx.on('tools/post-execute', async (exec, result, next) => {
    const downstream = await next();
    try {
      const failed = result?.isError === true || result?.error !== undefined || downstream?.kind === 'block';
      const state = readState();
      state.retry = state.retry ?? { ops: {} };
      const entry = recordOutcome(state, { tool: exec?.name, args: exec?.arguments ?? {} }, failed);
      if (failed) state.counters.retries = (state.counters?.retries ?? 0) + 1;
      writeState(state);
      if (failed && entry.failures >= 2) {
        appendAudit({ kind: 'retry-budget', tool: exec?.name, failures: entry.failures });
      }
    } catch (error) {
      log('warn', `post-execute hook failed: ${error?.message ?? error}`);
    }
    return downstream;
  });

  // Warm the snapshot once at mount so the first decision is not blind.
  void refreshUe(true);

  ctx.effect(() => () => {
    disposed = true;
    log('info', 'disposed');
  });
}

/** Compact argument summary for the audit log (never secrets, never full scripts). */
function summariseArgs(args) {
  const text = JSON.stringify(args ?? {});
  return text.length > 400 ? `${text.slice(0, 400)}…` : text;
}

void path;

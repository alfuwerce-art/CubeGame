/**
 * cubegame-tool-guard — preset-scoped denial of Host-global tools for the CubeGame preset.
 *
 * The Rogalik plugins (`@local/rogalik-env-check`, `@local/rogalik-pixel-pipeline`)
 * register `rogalik_env_check` and `rogalik_pixel_pipeline` in the Host-global tool
 * layer of the `desktop` profile, so every agent inherits them regardless of preset.
 * This row runs inside the `cubegame-dev` preset scope and calls
 * `ctx.tools.restrict({ deny })`, the supported per-agent mask:
 *
 *   - the mask is stored in this preset revision's scope layer, which is a parent
 *     of each CubeGame agent scope (`agent-preset-registry.join` binds the agent
 *     scope under the preset generation scope), so it applies to every CubeGame
 *     agent and to no other preset;
 *   - `ToolsService.view()` intersects the mask for both the model-facing
 *     `definitions()` (prompt assembly, executor description) and the step
 *     admission used by dispatch, so hidden tools are neither presented nor
 *     executable;
 *   - the restriction is plugin-owned through `ctx.tools.restrict()`, so it lifts
 *     when this row unloads.
 *
 * No global bundle is disabled, no Rogalik package is removed or edited, and the
 * Rogalik preset keeps its tools.
 *
 * Activation order is not guaranteed relative to the Host-global rows, and
 * `tools.restrict()` rejects names that are not registered yet. The guard
 * therefore retries on `tools/change` and on a short timer instead of failing the
 * preset mount. A context without a scope (a defect in the preset wiring, not a
 * normal state) disables the guard with a warning rather than breaking the preset.
 */

export const name = 'cubegame-tool-guard';

export const inject = ['tools'];

/** Delay between attempts while the denied tools are not registered yet. */
const RETRY_MS = 250;

/** Maximum number of attempts before the guard reports and stops. */
const MAX_ATTEMPTS = 40;

/**
 * Normalise the configured deny list: strings only, trimmed, order preserved.
 * @param value - raw `config.deny` from cordis.patch.yml.
 * @returns the tool names to deny, without duplicates or empty entries.
 */
export function normalizeDeny(value) {
  if (!Array.isArray(value)) return [];
  const seen = new Set();
  const deny = [];
  for (const entry of value) {
    if (typeof entry !== 'string') continue;
    const tool = entry.trim();
    if (tool === '' || seen.has(tool)) continue;
    seen.add(tool);
    deny.push(tool);
  }
  return deny;
}

/**
 * Register the preset-scoped denial.
 * @param ctx - context of this preset row (inherits the preset scope tag).
 * @param config - `{ deny: string[] }` from cordis.patch.yml.
 */
export function apply(ctx, config = {}) {
  const deny = normalizeDeny(config.deny);
  if (deny.length === 0) return;

  let restriction;
  let timer;
  let attempts = 0;
  let disposed = false;
  let inFlight = false;

  const stopRetrying = () => {
    if (timer !== undefined) {
      clearTimeout(timer);
      timer = undefined;
    }
  };

  const log = (level, text) => {
    try {
      ctx.logger?.[level]?.(text);
    } catch {
      // Logging must never break tool policy.
    }
  };

  const schedule = () => {
    if (disposed || restriction !== undefined || timer !== undefined) return;
    timer = setTimeout(() => {
      timer = undefined;
      attempt();
    }, RETRY_MS);
    // Do not hold the Host process open for a retry.
    timer?.unref?.();
  };

  const attempt = () => {
    if (disposed || restriction !== undefined || inFlight) return;
    inFlight = true;
    attempts += 1;
    try {
      // Emits `tools/change` synchronously, hence the re-entrancy guard above.
      restriction = ctx.tools.restrict({ deny });
      stopRetrying();
      log('info', `cubegame tool guard: hidden global tools for preset cubegame-dev: ${deny.join(', ')}`);
    } catch (error) {
      const message = String(error?.message ?? error);
      const pending = message.includes('unknown global tool');
      const unscoped = message.includes('requires a scoped context');
      if (!pending && !unscoped) {
        stopRetrying();
        log('warn', `cubegame tool guard: restrict() failed, guard inactive: ${message}`);
      } else if (unscoped) {
        stopRetrying();
        log('warn', `cubegame tool guard: inactive - ${message}`);
      } else if (attempts >= MAX_ATTEMPTS) {
        stopRetrying();
        log('warn', `cubegame tool guard: gave up after ${attempts} attempts - ${message}`);
      } else {
        schedule();
      }
    } finally {
      inFlight = false;
    }
  };

  // Retry as soon as the Host-global rows register the denied tools.
  // `attempt()` is a no-op once the restriction exists, so this listener stops
  // mattering after success and stays harmless until the row unloads.
  if (typeof ctx.on === 'function') ctx.on('tools/change', () => attempt());

  ctx.effect(() => () => {
    disposed = true;
    stopRetrying();
    try {
      restriction?.();
    } catch {
      // Disposal is best effort; the preset scope teardown removes the layer.
    }
    restriction = undefined;
  });

  attempt();
}

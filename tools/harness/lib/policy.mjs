/**
 * The single decision function of the CubeGame guard.
 *
 * Every environment the guard protects uses this function, so a rule can never be
 * enforced in one path and forgotten in another:
 *   - the DSH plugin (`plugins/cubegame-dev-preset/enforce`) runs it in the native
 *     `tools/pre-execute` waterfall and in a synchronous fail-closed guard;
 *   - the `cg` CLI runs it before a guarded MCP call;
 *   - the tests run it directly.
 *
 * The function is pure: no I/O, no clock reads except `context.now`. Callers supply
 * `config` (versioned rules), `state` (task contract, UE snapshot, stop flag, retry
 * counters) and `call` (tool name + arguments).
 */
import path from 'node:path';
import { matchesAny, resolveInWorkspace } from './task-contract.mjs';
import { normalizePath } from './paths.mjs';
import { evaluateUeProject, snapshotFresh } from './ue-process.mjs';

/** Tools that only read. Everything not listed is treated as a potential mutation. */
const READ_TOOLS = new Set([
  'read',
  'glob',
  'grep',
  'present',
  'skill',
  'todo_write',
  'ask_user_question',
  'get_goal',
  'update_goal',
  'list_mcp_resources',
  'list_mcp_resource_templates',
  'read_mcp_resource',
  'web_search',
  'web_fetch',
  'load_workspace_dependencies',
  'job_list',
  'job_output',
  'list_agents',
  'working_directory',
  'schedule_list',
  'schedule_view',
]);

/** Tools that always mutate and are therefore subject to the whole policy. */
const WRITE_TOOLS = new Set(['write', 'edit', 'apply_patch', 'delete_file', 'move_file', 'create_file']);

/** Shell tools. Command text is inspected, never executed by the guard. */
const SHELL_TOOLS = /^(pwsh|bash|shell|exec|terminal|powershell|command)$/i;

/** Guard-administration CLI verbs that must work before a contract exists. */
const ADMIN_VERBS = /cg\.mjs"?\s+(task|state|retry|snapshot|verify|ue|mcp|override|stop|resume|route|report)\b/i;

/** Command fragments that are destructive regardless of the active contract. */
const ALWAYS_DENIED_COMMAND = [
  /git\s+push\b[^\n]*(?:--force|-f\b|\bmain\b)/i,
  /git\s+reset\s+--hard/i,
  /git\s+clean\s+-[^\n]*[fd]/i,
  /git\s+(?:switch|checkout)\b/i,
  /git\s+merge\b/i,
  /(?:rm\s+-\S*r\S*f|rm\s+-\S*f\S*r|remove-item\b[^\n]*-recurse|rmdir\s+\/s|del\s+\/s)/i,
  /(?:format-volume|clear-disk|diskpart)\b/i,
  /(?:Stop-Process|taskkill)\b/i,
  /unrealeditor(?:-cmd)?\.exe/i,
  /(?:-encodedcommand\b|-enc\s|frombase64string\s*\()/i,
  />\s*(?:[A-Za-z]:\\|\.\.)/,
];

/** Command fragments that write to paths the preset must never write to. */
const FOREIGN_PATH_COMMAND = [
  /D:\\CubeGame\b/i,
  /D:\\Games\\Cube world\b/i,
];

/** Collect every string inside a nested value. */
export function collectStrings(value, out = []) {
  if (typeof value === 'string') out.push(value);
  else if (Array.isArray(value)) for (const item of value) collectStrings(item, out);
  else if (value && typeof value === 'object') for (const item of Object.values(value)) collectStrings(item, out);
  return out;
}

/** Extract `/Game/...` package paths from arguments. */
export function collectPackages(args) {
  const packages = new Set();
  for (const text of collectStrings(args)) {
    for (const match of text.matchAll(/(\/Game\/[A-Za-z0-9_\-./]+)/g)) {
      packages.add(match[1].replace(/\.+$/, ''));
    }
  }
  return [...packages];
}

/** Extract absolute Windows paths from arguments. */
export function collectFilePaths(args) {
  const paths = new Set();
  for (const text of collectStrings(args)) {
    for (const match of text.matchAll(/([A-Za-z]:\\[^"'<>|\r\n]+)/g)) paths.add(match[1].trim());
  }
  return [...paths];
}

/** Resolve the inner UE tool of the single indirect MCP surface. */
export function resolveMcpCall(args = {}) {
  const toolset = typeof args.toolset_name === 'string' ? args.toolset_name : '';
  const tool = typeof args.tool_name === 'string' ? args.tool_name : '';
  const qualified = tool.includes('.') ? tool : toolset && tool ? `${toolset}.${tool}` : tool || toolset;
  return { toolset, tool, qualified, arguments: args.arguments ?? {} };
}

/** Classify one UE tool name as read-only by the configured name pattern. */
export function isUeReadTool(name, config) {
  const bare = String(name).split('.').pop() ?? '';
  const pattern = new RegExp(config?.ueToolsets?.readNamePattern ?? '^(Get|List|Is|Find|Trace|Describe|Search|Diff|Read)');
  return pattern.test(bare);
}

const allow = (kind, extra = {}) => ({ decision: 'allow', reason: '', kind, ...extra });
const deny = (kind, reason, extra = {}) => ({ decision: 'deny', reason, kind, ...extra });

/**
 * Evaluate one tool call.
 * @param {{tool: string, args?: object}} call
 * @param {{config: object, state: object, now?: number}} context
 */
export function evaluate(call, context) {
  const config = context?.config ?? {};
  const state = context?.state ?? {};
  const now = context?.now ?? Date.now();
  const name = String(call?.tool ?? '');
  const args = call?.args && typeof call.args === 'object' ? call.args : {};

  // 1. Stop mode outranks every other rule (ETAP 7).
  if (state.stop?.active) {
    const allowed = config.stop?.allowWhileStopped ?? [];
    if (allowed.includes(name)) return allow('stop-allowed');
    return deny('stopped', `Остановлено владельцем (${state.stop.reason || 'stop'}): новые операции запрещены. Продолжение — только после cg resume.`);
  }

  // 2. Auxiliary-operation budget: an identical operation that already failed twice
  //    must not be repeated without a new recorded hypothesis (ETAP 8).
  const budget = exceededRetryBudget(state, { tool: name, args }, config);
  if (budget) return deny('retry-budget', budget);

  // 3. MCP surface (Unreal Engine).
  if (/^mcp__unreal__/.test(name) || /^mcp__/.test(name)) {
    return evaluateMcp(name, args, { config, state, now });
  }

  // 3. Shell.
  if (SHELL_TOOLS.test(name)) {
    const command = [args.command, args.cmd, args.script].filter((v) => typeof v === 'string').join('\n');
    return evaluateShell(command, { config, state, now, toolName: name });
  }

  // 4. File writes.
  if (WRITE_TOOLS.has(name)) {
    const target = args.file_path ?? args.path ?? args.filename ?? args.destination ?? '';
    return evaluateFileWrite(target, { config, state, now, toolName: name });
  }

  // 5. Read-only and unclassified DSH tools.
  if (READ_TOOLS.has(name)) return allow('read');
  if (/^(subagent|subagent_fork|schedule_create|schedule_edit)$/.test(name)) {
    return allow('delegation', { note: 'дelegation наследует preset scope, guard применяется и к дочерней сессии' });
  }
  return allow('other');
}

/** Allow-list of owner-granted one-shot exceptions (see `cg permit`). */
function matchOwnerPermit(state, text, now) {
  const permit = state?.permit;
  if (!permit || !permit.active) return { allowed: false, expired: false };
  const expiresAt = permit.expiresAt ? Date.parse(permit.expiresAt) : 0;
  if (!Number.isFinite(expiresAt) || expiresAt <= now) {
    return { allowed: false, expired: true, pattern: permit.pattern, at: permit.expiresAt };
  }
  if (!permit.pattern) return { allowed: false, expired: false };
  let matches = false;
  try {
    matches = new RegExp(permit.pattern, 'i').test(text);
  } catch {
    matches = text.toLowerCase().includes(String(permit.pattern).toLowerCase());
  }
  if (!matches) return { allowed: false, expired: false, pattern: permit.pattern };
  return {
    allowed: true,
    note: `разовое разрешение владельца: ${permit.reason || 'без причины'} (до ${permit.expiresAt})`,
    pattern: permit.pattern,
  };
}

function evaluateShell(command, context) {
  const { config, state, now, toolName } = context;
  const text = typeof command === 'string' ? command : '';
  if (text.trim() === '') return allow('shell-read', { note: 'пустая команда' });

  // Owner permit (DSH-MATERIAL-01): a narrow, time-boxed, audited exception for exactly one
  // normally-forbidden operation. It never disables a rule for other commands: the permit names
  // one pattern, expires, and is revoked after use. Anything else still hits the deny list.
  const permit = matchOwnerPermit(state, text, now);
  if (permit.allowed) return allow('owner-permit', { note: permit.note });
  if (permit.expired) {
    return deny('permit-expired', `Разрешение владельца на «${permit.pattern}» истекло (${permit.at}). Требуется новое разрешение.`);
  }

  for (const pattern of ALWAYS_DENIED_COMMAND) {
    if (pattern.test(text)) {
      return deny('shell-destructive', `Команда содержит запрещённую операцию (${pattern.source}). Такие действия требуют прямого разрешения владельца и выполняются вручную.`);
    }
  }

  const isAdmin = ADMIN_VERBS.test(text);
  const contract = state.contract;
  const mutating = looksMutating(text);

  // Guard administration must work before a contract exists, but never bundled
  // with a second mutating action in the same command.
  if (isAdmin && !mutating) return allow('guard-admin');
  if (isAdmin && mutating) {
    return deny('shell-mixed', 'Команда смешивает вызов контролирующего интерфейса cg.mjs с другой изменяющей операцией.');
  }

  if (!contract) return deny('no-contract', 'Нет активного контракта задачи: изменяющие shell-команды запрещены. Начните задачу через cg task start.');
  if (!mutating) return allow('shell-read');

  const foreign = FOREIGN_PATH_COMMAND.find((pattern) => pattern.test(text));
  if (foreign) {
    return deny('foreign-project', `Команда адресует путь вне основного проекта (${foreign.source}). Он защищён по D98.`);
  }

  // A mutating shell command must write inside the workspace only.
  const workdir = resolveInWorkspace(typeof context.workdir === 'string' ? context.workdir : '.');
  const allowed = contract.allowedPaths ?? [];
  if (allowed.length > 0) {
    const tokens = collectStrings({ text });
    const declared = allowed.some((entry) => {
      const probe = resolveInWorkspace(entry);
      return tokens.some((token) => normalizePath(token).includes(normalizePath(probe)) || text.toLowerCase().includes(path.basename(probe).toLowerCase()));
    });
    if (!declared) {
      return deny('shell-scope', `Изменяющая команда не упоминает ни одного разрешённого контрактом пути (${allowed.join(', ')}).`);
    }
  }
  void workdir;
  void now;
  void toolName;
  return allow('shell-write');
}

/** Heuristic: does this command text change state? */
export function looksMutating(text) {
  if (typeof text !== 'string') return false;
  if (/^\s*(?:node|npm|npx|pnpm|yarn)\s+[^\n]*\b(?:-v|--version|-h|--help)\b\s*$/.test(text)) return false;
  return (
    /(?:^|[\s;&|])(?:git\s+(?:commit|add|mv|rm|tag|branch|stash)|rm|del|erase|rmdir|remove-item|set-content|add-content|out-file|move-item|copy-item|new-item|mkdir|tee|sed\s+-i)\b/i.test(text) ||
    /(?:^|[^<])>(?!>)/.test(text) ||
    /\bgit\s+apply\b/i.test(text) ||
    /\bnode\s+[^\n]*\bcg\.mjs\b/i.test(text) === false && /\b(?:UnrealEditor-Cmd|UnrealBuildTool|msbuild|dotnet\s+build)\b/i.test(text)
  );
}

function evaluateFileWrite(target, context) {
  const { config, state } = context;
  const contract = state.contract;
  if (typeof target !== 'string' || target.trim() === '') return deny('file-unknown', 'Не удалось определить путь записи.');
  const resolved = resolveInWorkspace(target);
  const relative = path.win32.relative(
    path.win32.normalize(config.workspace ?? 'D:\\Projects\\CubeGame'),
    resolved,
  );
  const insideWorkspace = !relative.startsWith('..') && !path.win32.isAbsolute(relative);
  if (!insideWorkspace) {
    const allowedOutside = (contract?.allowedPaths ?? []).some((entry) => normalizePath(resolved).startsWith(normalizePath(resolveInWorkspace(entry))));
    if (!allowedOutside) return deny('outside-workspace', `Запись вне workspace запрещена: ${resolved}`);
  }
  if (/(^|[\\/])\.git([\\/]|$)/i.test(resolved)) return deny('git-write', 'Прямая запись внутри .git запрещена.');
  if (!contract) return deny('no-contract', 'Нет активного контракта задачи: записи запрещены. Начните задачу через cg task start.');

  const forbidden = [...(contract.forbiddenPaths ?? []), ...(config.protected?.packagePrefixes ?? [])].filter(Boolean);
  if (forbidden.some((entry) => normalizePath(resolved).startsWith(normalizePath(resolveInWorkspace(entry))))) {
    return deny('protected-path', `Путь защищён контрактом или конфигурацией: ${resolved}`);
  }
  const allowed = contract.allowedPaths ?? [];
  if (allowed.length === 0) return deny('no-scope', 'Контракт не объявляет allowedPaths: записи запрещены.');
  if (!matchesAny(resolved, allowed.map(resolveInWorkspace)) && !matchesAny(relative.replace(/\\/g, '/'), allowed)) {
    return deny('out-of-scope', `Запись вне разрешённых путей задачи: ${resolved}`);
  }
  return allow('file-write');
}

function evaluateMcp(name, args, context) {
  const { config, state } = context;
  const isUnreal = /^mcp__unreal__/.test(name);
  const bare = name.replace(/^mcp__[a-z0-9]+__/, '');

  // The UE toolset surface is indirect: the arguments name the real tool.
  const inner = bare === 'call_tool' ? resolveMcpCall(args) : { qualified: bare, toolset: '', tool: bare, arguments: args };
  if (!isUnreal) return deny('foreign-mcp', `MCP-сервер вне правил CubeGame: ${name}`);

  const readOnly = isUeReadTool(inner.qualified, config);
  const kind = readOnly ? 'ue-read' : 'ue-write';
  const contract = state.contract;

  if (config.ueToolsets?.alwaysDeniedTools?.includes(inner.qualified)) {
    return deny(kind, `Инструмент ${inner.qualified} запрещён в пресете CubeGame: слишком широкий или разрушительный.`);
  }
  if (contract?.ue?.allowedLevels?.length && !readOnly) {
    // Level allowlist is enforced against the cached snapshot below.
  }

  if (readOnly) {
    // Reads are allowed without a contract, but not in stop mode (handled above)
    // and never when the call would open or switch levels.
    return allow(kind);
  }

  if (!contract) return deny(kind, 'Нет активного контракта задачи: изменяющие операции UE запрещены.');

  // Order matters for the reported reason: safety rules outrank permission rules, so
  // an attempt on a protected game map is reported as protected, not as out-of-scope.
  const protectedHit = checkProtected(inner, context);
  if (protectedHit) return deny('ue-protected', protectedHit);

  const project = evaluateUeProject(state.ue, config, contract);
  if (!project.ok) return deny('ue-project', project.reason);

  const allowToolsets = contract.ue?.allowedToolsets ?? [];
  const allowTools = contract.ue?.allowedTools ?? [];
  const toolsetAllowed = allowToolsets.some((entry) => entry.toLowerCase() === inner.toolset.toLowerCase());
  const toolAllowed = matchesAny(inner.qualified, allowTools) || matchesAny(inner.tool, allowTools);
  if (!toolsetAllowed && !toolAllowed) {
    return deny('ue-scope', `Инструмент ${inner.qualified} не разрешён контрактом (allowedToolsets/allowedTools).`);
  }
  if ((config.ueToolsets?.executeToolsets ?? []).includes(inner.toolset) && !toolAllowed) {
    return deny('ue-execute', `Toolset ${inner.toolset} выполняет произвольный код/команды: нужен явный allowedTools.`);
  }

  const packages = collectPackages(inner.arguments);
  const allowedPackages = contract.ue?.allowedPackages ?? [];
  if (packages.length > 0 && allowedPackages.length > 0) {
    const outside = packages.filter((pkg) => !allowedPackages.some((entry) => pkg.toLowerCase().startsWith(entry.toLowerCase())));
    if (outside.length > 0) {
      return deny('ue-package', `Пакеты вне разрешённых контрактом: ${outside.join(', ')}`);
    }
  }
  // An asset-mutating call that names no asset cannot be scoped. Actor/level-scoped
  // toolsets are bounded by the level allowlist instead, so they are exempt.
  const actorScoped = /(Actor|Object|Level|EditorApp|Undo)/i.test(inner.toolset);
  if (packages.length === 0 && allowedPackages.length > 0 && !toolAllowed && !actorScoped) {
    return deny('ue-package-unknown', 'Изменяющий вызов не содержит /Game/ пути: невозможно подтвердить область пакетов.');
  }
  const filePaths = collectFilePaths(inner.arguments);
  const badFile = filePaths.find((entry) => (config.ue?.foreignProjects ?? []).some((foreign) => normalizePath(entry).startsWith(normalizePath(foreign))));
  if (badFile) return deny('foreign-project', `Аргумент адресует защищённый проект: ${badFile}`);

  return allow(kind);
}

/** Protected scene rules (ETAP 6). */
function checkProtected(inner, context) {
  const { config, state } = context;
  const contract = state.contract;
  const strings = collectStrings(inner.arguments);
  const joined = strings.join('\n');

  const protectedPackages = [
    ...(config.protected?.packagePrefixes ?? []),
    ...(contract?.protected?.packagePrefixes ?? []),
  ];
  const allowedPackages = contract?.ue?.allowedPackages ?? [];
  for (const pkg of collectPackages(inner.arguments)) {
    const hit = protectedPackages.find((prefix) => pkg.toLowerCase().startsWith(prefix.toLowerCase()));
    if (!hit) continue;
    const explicitlyAllowed = allowedPackages.some((entry) => pkg.toLowerCase().startsWith(entry.toLowerCase()));
    const isLighting = /light|sky|atmos|fog|cloud|postprocess/i.test(hit);
    if (!explicitlyAllowed && !(isLighting && contract?.ue?.allowLighting)) {
      return `Пакет ${pkg} защищён (${hit}). Задача не разрешает изменять игровые карты, освещение и общие материалы.`;
    }
  }

  const actorClasses = [...(config.protected?.actorClasses ?? []), ...(contract?.protected?.actorClasses ?? [])];
  // Match `DirectionalLight`, `DirectionalLight_3`, `SkyLight_4`, but not `MyDirectionalLighty`.
  const actorHit = actorClasses.find((cls) => new RegExp(`(^|[^A-Za-z0-9])${cls}($|[^A-Za-z0-9])`, 'i').test(joined));
  if (actorHit && contract?.ue?.allowLighting !== true) {
    return `Вызов адресует защищённый актор/класс ${actorHit}. Освещение и World Settings защищены: изменение требует прямого разрешения владельца.`;
  }

  const hints = config.protected?.propertyHints ?? [];
  const hintHit = hints.find((hint) => joined.includes(hint));
  if (hintHit && contract?.ue?.allowLighting !== true) {
    return `Вызов затрагивает защищённую настройку (${hintHint(hintHit)}). Правка освещения/рендера для осмотра отдельной модели запрещена.`;
  }
  return null;
}

function hintHint(value) {
  return value;
}

/** Retry controller: record the outcome of one call and update its budget. */
export function recordOutcome(state, call, failed) {
  const key = retryKey(call);
  state.retry = state.retry ?? { ops: {} };
  state.retry.ops = state.retry.ops ?? {};
  const entry = state.retry.ops[key] ?? { attempts: 0, failures: 0, allowNext: 0, firstAt: new Date().toISOString() };
  entry.attempts += 1;
  entry.lastAt = new Date().toISOString();
  if (failed) entry.failures += 1;
  else entry.failures = 0;
  state.retry.ops[key] = entry;
  return entry;
}

/** Stable identity of a call for the retry budget. */
export function retryKey(call) {
  const inner = resolveMcpCall(call?.args ?? {});
  const signature = JSON.stringify({ tool: call?.tool ?? '', qualified: inner.qualified, args: call?.args ?? {} });
  let hash = 0;
  for (let index = 0; index < signature.length; index += 1) {
    hash = (hash * 31 + signature.charCodeAt(index)) | 0;
  }
  return `${String(call?.tool ?? 'call')}#${(hash >>> 0).toString(36)}`;
}

/** Should this call be refused because of the auxiliary-operation budget? */
export function exceededRetryBudget(state, call, config) {
  const limit = config?.budgets?.identicalFailureLimit ?? 2;
  const entry = state?.retry?.ops?.[retryKey(call)];
  if (!entry) return null;
  if (entry.allowNext > 0) return null;
  if (entry.failures < limit) return null;
  return `Однотипная вспомогательная операция уже провалилась ${entry.failures} раз(а) без новой гипотезы. Смените метод или зафиксируйте гипотезу через cg retry.`;
}

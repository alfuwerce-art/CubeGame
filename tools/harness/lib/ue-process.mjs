/**
 * Technical identification of the *actually running* Unreal Editor.
 *
 * Design rule taken from CUBEGAME-VEGETATION-01: a successful MCP answer is not
 * evidence of the right project, and a path in documentation is not evidence of the
 * running one. The authoritative chain used here is the operating system:
 *
 *   MCP url -> TCP listener -> owning PID -> command line -> .uproject path
 *
 * The MCP server is then asked only for facts it can prove about itself
 * (current level), and never for "which project am I" — an editor cannot lie about
 * its command line, but it can be the wrong editor.
 */
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createMcpClient } from './mcp-client.mjs';

const PS = process.platform === 'win32' ? 'powershell.exe' : 'pwsh';

/**
 * Run a PowerShell script file and return trimmed stdout (capped), or '' on failure.
 *
 * The script is written to a temporary file on purpose: passing it through
 * `-Command` with nested quotes is the classic source of silent failures, and this
 * probe runs inside the Harness host process where a crash is expensive. Output is
 * capped so a misbehaving script can never flood the session with serialised objects.
 */
function ps(script) {
  const file = path.join(os.tmpdir(), `cubegame-ue-probe-${process.pid}.ps1`);
  try {
    fs.writeFileSync(file, script, 'utf8');
    const out = execFileSync(PS, ['-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', file], {
      encoding: 'utf8',
      windowsHide: true,
      timeout: 20000,
      stdio: ['ignore', 'pipe', 'ignore'],
      maxBuffer: 4 * 1024 * 1024,
    });
    return out.trim().slice(0, 20000);
  } catch {
    return '';
  } finally {
    try {
      fs.rmSync(file, { force: true });
    } catch {
      // Best effort.
    }
  }
}

/** The probe script: only process/topology facts, never file contents. */
const PROBE_SCRIPT = `$ErrorActionPreference = 'SilentlyContinue'
$port = __PORT__
$listener = Get-NetTCPConnection -LocalPort $port -State Listen | Select-Object -First 1
$mcpPid = 0
if ($listener) { $mcpPid = [int]$listener.OwningProcess }
$mcpProcess = $null
if ($mcpPid -ne 0) {
  $p = Get-CimInstance Win32_Process -Filter "ProcessId=$mcpPid"
  if ($p) { $mcpProcess = @{ pid = [int]$p.ProcessId; name = [string]$p.Name; commandLine = [string]$p.CommandLine } }
}
$editors = @(Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" | ForEach-Object { @{ pid = [int]$_.ProcessId; commandLine = [string]$_.CommandLine } })
@{ port = $port; mcpPid = $mcpPid; mcpProcess = $mcpProcess; editors = $editors } | ConvertTo-Json -Depth 4 -Compress
`;

/**
 * Find the process listening on the MCP port and every running Unreal Editor.
 * @param {{mcpUrl?: string}} [options]
 */
export function probeProcesses(options = {}) {
  const url = options.mcpUrl ?? 'http://127.0.0.1:8000/mcp';
  const port = Number(new URL(url).port || 80);
  const raw = ps(PROBE_SCRIPT.replace('__PORT__', String(port)));
  if (!raw) return { port, engine: null, mcpPid: null, mcpProcess: null, editors: [], error: 'process probe failed' };
  try {
    const parsed = JSON.parse(raw);
    return {
      port,
      engine: null,
      mcpPid: parsed.mcpPid || null,
      mcpProcess: parsed.mcpProcess ?? null,
      editors: normaliseEditors(parsed.editors),
      error: '',
    };
  } catch (error) {
    return { port, engine: null, mcpPid: null, mcpProcess: null, editors: [], error: `probe parse failed: ${error.message}` };
  }
}

function parseEngine(raw) {
  if (typeof raw !== 'string' || raw.trim() === '') return null;
  try {
    const parsed = JSON.parse(raw);
    return {
      major: parsed.MajorVersion,
      minor: parsed.MinorVersion,
      patch: parsed.PatchVersion,
      changelist: parsed.Changelist,
      branch: parsed.BranchName,
      version: `${parsed.MajorVersion}.${parsed.MinorVersion}.${parsed.PatchVersion}`,
    };
  } catch {
    return null;
  }
}

/** Extract the `.uproject` path from an Unreal Editor command line. */
export function uprojectFromCommandLine(commandLine) {
  if (typeof commandLine !== 'string') return null;
  const match = commandLine.match(/"([^"]+\.uproject)"/i) ?? commandLine.match(/([A-Za-z]:\\[^\s"]+\.uproject)/i);
  return match ? match[1] : null;
}

function normaliseEditors(editors) {
  const list = Array.isArray(editors) ? editors : editors ? [editors] : [];
  return list
    .filter((entry) => entry && entry.pid)
    .map((entry) => ({
      pid: Number(entry.pid),
      commandLine: entry.commandLine ?? '',
      uproject: uprojectFromCommandLine(entry.commandLine ?? ''),
      startedAt: entry.startedAt ?? null,
    }));
}

/** Read the project/level facts a connected editor can prove about itself. */
export async function probeMcpFacts(mcpUrl) {
  const client = createMcpClient({ url: mcpUrl, clientName: 'cubegame-ue-probe', timeoutMs: 8000 });
  const facts = { reachable: false, level: null, error: '' };
  try {
    await client.initialize();
    facts.reachable = true;
    const level = await client.callTool('call_tool', {
      toolset_name: 'EditorToolset.LevelToolset',
      tool_name: 'GetCurrentLevel',
      arguments: {},
    });
    const text = (level?.content ?? []).map((part) => part?.text ?? '').join('');
    const match = text.match(/"returnValue"\s*:\s*"([^"]*)"/) ?? text.match(/\/Game\/[^"\\]+/);
    facts.level = match ? match[1] ?? match[0] : null;
  } catch (error) {
    facts.error = error.message ?? String(error);
  }
  return facts;
}

/**
 * Build the authoritative UE snapshot.
 * @param {{config: object, deep?: boolean}} options
 */
export async function probeUe(config, options = {}) {
  const mcpUrl = config?.ue?.mcpUrl ?? 'http://127.0.0.1:8000/mcp';
  const process = probeProcesses({ mcpUrl });
  const snapshot = {
    at: new Date().toISOString(),
    ok: false,
    error: process.error ?? '',
    mcpUrl,
    mcpPid: process.mcpPid ?? null,
    engine: readEngineVersion(config),
    level: null,
    project: null,
    editors: process.editors ?? [],
    pinnedProject: config?.ue?.project ?? null,
    matchesPinned: false,
  };

  const mcpProcess = process.mcpProcess;
  if (mcpProcess?.pid) {
    snapshot.mcpProcessName = mcpProcess.name ?? '';
    snapshot.project = uprojectFromCommandLine(mcpProcess.commandLine ?? '');
  }
  if (!snapshot.project && process.editors?.length === 1) {
    snapshot.project = process.editors[0].uproject;
  }
  if (process.mcpPid && !snapshot.project) {
    snapshot.error = `MCP port owner PID ${process.mcpPid} is not an Unreal Editor with a .uproject command line`;
  }

  if (options.deep !== false) {
    const facts = await probeMcpFacts(mcpUrl);
    snapshot.mcpReachable = facts.reachable;
    snapshot.level = facts.level;
    if (!facts.reachable && !snapshot.error) snapshot.error = facts.error;
  }

  const pinned = config?.ue?.project;
  snapshot.matchesPinned = Boolean(pinned && snapshot.project && samePath(snapshot.project, pinned));
  const foreign = (config?.ue?.foreignProjects ?? []).find((p) => snapshot.project && underPath(snapshot.project, p));
  snapshot.foreignProject = foreign ?? null;
  snapshot.ok = Boolean(snapshot.project && snapshot.mcpReachable !== false);
  return snapshot;
}

function canonical(value) {
  return path.win32.normalize(String(value ?? '')).replace(/[\\/]+$/, '').toLowerCase();
}

export function samePath(a, b) {
  return canonical(a) === canonical(b);
}

export function underPath(candidate, base) {
  const a = canonical(candidate);
  const b = canonical(base);
  return a === b || a.startsWith(`${b}\\`);
}

/**
 * Decide whether the running editor may be mutated for the given contract.
 * @returns {{ok: boolean, reason: string, snapshot: object}}
 */
export function evaluateUeProject(snapshot, config, contract) {
  if (!snapshot || !snapshot.at) return { ok: false, reason: 'UE snapshot отсутствует: вызывающие операции UE запрещены', snapshot };
  if (!snapshot.project) {
    return { ok: false, reason: `Не удалось установить .uproject подключённого редактора (${snapshot.error || 'нет данных'})`, snapshot };
  }
  const pinned = config?.ue?.project;
  if (!pinned) return { ok: false, reason: 'В guard.config.json не зафиксирован основной UE-проект', snapshot };
  if (!snapshot.matchesPinned) {
    const kind = snapshot.foreignProject ? 'чужой параллельный проект' : 'неизвестный проект';
    return {
      ok: false,
      reason:
        `Подключён редактор ${snapshot.project} (${kind}), а основной проект CubeGame — ${pinned}. ` +
        'Изменяющие операции UE заблокированы: открой основной проект или получи прямое разрешение владельца.',
      snapshot,
    };
  }
  const engine = snapshot.engine;
  const expected = config?.ue?.expectedEngine;
  if (expected && engine && (engine.major !== expected.major || engine.minor !== expected.minor)) {
    return { ok: false, reason: `Версия движка ${engine.version} не совпадает с ожидаемой ${expected.major}.${expected.minor}`, snapshot };
  }
  if (contract?.ue?.allowedLevels?.length && snapshot.level) {
    const allowed = contract.ue.allowedLevels.some((entry) => entry.toLowerCase() === String(snapshot.level).toLowerCase());
    if (!allowed) {
      return {
        ok: false,
        reason: `Текущий уровень ${snapshot.level} не входит в разрешённые для задачи: ${contract.ue.allowedLevels.join(', ')}`,
        snapshot,
      };
    }
  }
  return { ok: true, reason: '', snapshot };
}

/** True when the snapshot is fresh enough for a synchronous decision. */
export function snapshotFresh(snapshot, config) {
  if (!snapshot?.at) return false;
  const maxAge = (config?.budgets?.ueSnapshotMaxAgeSeconds ?? 45) * 1000;
  const age = Date.now() - Date.parse(snapshot.at);
  return Number.isFinite(age) && age >= 0 && age <= maxAge;
}

/** Read `Build.version` directly, for reports when the probe has no listener. */
export function readEngineVersion(config) {
  const file = config?.ue?.engineVersionFile;
  if (!file || !fs.existsSync(file)) return null;
  try {
    return parseEngine(fs.readFileSync(file, 'utf8'));
  } catch {
    return null;
  }
}

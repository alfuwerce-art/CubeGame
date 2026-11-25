/**
 * Minimal Streamable-HTTP JSON-RPC client for the local Unreal Engine MCP server
 * (the stock Epic `ModelContextProtocol` plugin, default http://127.0.0.1:8000/mcp).
 *
 * Why this exists: the CubeGame guard must be able to (a) ask the editor facts that
 * DSH itself does not expose and (b) expose a *controlled* operation interface that
 * performs checks before forwarding a call. Both need a transport below the DSH tool
 * layer, so this module talks JSON-RPC directly.
 *
 * Supported: `initialize` + `notifications/initialized`, `tools/list`, `tools/call`,
 * `resources/list`. Responses may be plain JSON or SSE (`text/event-stream`), which
 * is what UE returns.
 */

/** Error raised for a protocol-level failure (transport, HTTP status, JSON-RPC error). */
export class McpTransportError extends Error {
  constructor(message, { status, code, data } = {}) {
    super(message);
    this.name = 'McpTransportError';
    this.status = status;
    this.code = code;
    this.data = data;
  }
}

/** Parse an SSE body and return the JSON-RPC payload of the last `data:` event. */
function parseSse(text) {
  const messages = [];
  let buffer = [];
  for (const rawLine of text.split(/\r?\n/)) {
    const line = rawLine.trimEnd();
    if (line === '') {
      if (buffer.length > 0) {
        messages.push(buffer.join('\n'));
        buffer = [];
      }
      continue;
    }
    if (line.startsWith('data:')) buffer.push(line.slice(5).trimStart());
  }
  if (buffer.length > 0) messages.push(buffer.join('\n'));
  for (let index = messages.length - 1; index >= 0; index -= 1) {
    try {
      return JSON.parse(messages[index]);
    } catch {
      // Keep looking: comment/keepalive frames are not JSON.
    }
  }
  return undefined;
}

/**
 * Create a client bound to one MCP endpoint.
 * @param {{url?: string, timeoutMs?: number, clientName?: string}} [options]
 */
export function createMcpClient(options = {}) {
  const url = options.url ?? process.env.CUBEGAME_UE_MCP_URL ?? 'http://127.0.0.1:8000/mcp';
  const timeoutMs = options.timeoutMs ?? 15000;
  const clientName = options.clientName ?? 'cubegame-dsh-guard';
  let sessionId;
  let nextId = 1;
  let initialized = false;

  async function post(body) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), timeoutMs);
    try {
      const headers = {
        'content-type': 'application/json',
        accept: 'application/json, text/event-stream',
      };
      if (sessionId) headers['mcp-session-id'] = sessionId;
      const response = await fetch(url, {
        method: 'POST',
        headers,
        body: JSON.stringify(body),
        signal: controller.signal,
      });
      const newSession = response.headers.get('mcp-session-id');
      if (newSession) sessionId = newSession;
      const text = await response.text();
      if (!response.ok) {
        throw new McpTransportError(`MCP HTTP ${response.status}`, { status: response.status, data: text.slice(0, 400) });
      }
      if (text.trim() === '') return undefined;
      const isSse = (response.headers.get('content-type') ?? '').includes('text/event-stream');
      const payload = isSse ? parseSse(text) : JSON.parse(text);
      if (payload && payload.error) {
        throw new McpTransportError(payload.error.message ?? 'JSON-RPC error', { code: payload.error.code, data: payload.error.data });
      }
      return payload;
    } catch (error) {
      if (error.name === 'AbortError') throw new McpTransportError(`MCP request timed out after ${timeoutMs} ms`);
      throw error;
    } finally {
      clearTimeout(timer);
    }
  }

  async function request(method, params) {
    const id = nextId++;
    const payload = await post({ jsonrpc: '2.0', id, method, params });
    return payload?.result;
  }

  async function notify(method, params) {
    await post({ jsonrpc: '2.0', method, params });
  }

  return {
    url,
    get sessionId() {
      return sessionId;
    },
    async initialize() {
      if (initialized) return;
      await request('initialize', {
        protocolVersion: '2025-06-18',
        capabilities: {},
        clientInfo: { name: clientName, version: '1.0.0' },
      });
      await notify('notifications/initialized', {});
      initialized = true;
    },
    async listTools() {
      await this.initialize();
      const tools = [];
      let cursor;
      for (;;) {
        const result = await request('tools/list', cursor ? { cursor } : {});
        for (const tool of result?.tools ?? []) tools.push(tool);
        cursor = result?.nextCursor;
        if (!cursor) break;
      }
      return tools;
    },
    async callTool(name, args = {}) {
      await this.initialize();
      const result = await request('tools/call', { name, arguments: args });
      if (result?.isError) {
        const text = (result.content ?? []).map((part) => part?.text ?? '').join('\n');
        throw new McpTransportError(`MCP tool error: ${text.slice(0, 600) || name}`, { data: result });
      }
      return result;
    },
    async listToolsets() {
      await this.initialize();
      // The server's own meta tool when available; otherwise derive names from tool ids.
      return request('tools/call', { name: 'list_toolsets', arguments: {} });
    },
  };
}

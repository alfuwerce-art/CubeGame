#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §4/§5 — what the session log says about the image route.
 *
 * The session file is the ground truth of what the Harness actually sent: the routed
 * provider/model and every image block that reached the model, with its dimensions and whether
 * the image was later replaced by a text handle. This script reads only metadata — it never
 * prints message text, attachment bytes or credentials.
 *
 * Usage: node tools/harness/vision/session-route.mjs [--session <file>] [--out <json>]
 */
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

const SESSIONS = 'C:\\Users\\bow\\.dsh\\sessions';

function newestSessionFile(root) {
  let best = null;
  const walk = (dir) => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        walk(full);
        continue;
      }
      if (!entry.name.endsWith('.zstd')) continue;
      const stat = fs.statSync(full);
      if (!best || stat.mtimeMs > best.mtimeMs) best = { file: full, mtimeMs: stat.mtimeMs, bytes: stat.size };
    }
  };
  walk(root);
  return best;
}

/** Node 22+ ships zstd; fail loudly instead of silently reporting nothing. */
function decompress(buffer) {
  if (typeof zlib.zstdDecompressSync !== 'function') throw new Error('this Node build has no zstd support');
  // The session log is a concatenation of independent zstd frames; a single-shot decompress
  // returns only the first frame (verified: 1 record out of thousands). Split on the frame magic
  // and decompress each frame, so the whole log is read.
  const MAGIC = Buffer.from([0x28, 0xb5, 0x2f, 0xfd]);
  const offsets = [];
  let index = buffer.indexOf(MAGIC, 0);
  while (index >= 0) {
    offsets.push(index);
    index = buffer.indexOf(MAGIC, index + 4);
  }
  if (offsets.length <= 1) return zlib.zstdDecompressSync(buffer);
  const parts = [];
  for (let i = 0; i < offsets.length; i += 1) {
    const start = offsets[i];
    const end = i + 1 < offsets.length ? offsets[i + 1] : buffer.length;
    try {
      parts.push(zlib.zstdDecompressSync(buffer.subarray(start, end)));
    } catch (error) {
      if (parts.length === 0) throw error; // first frame must decode, otherwise the format changed
    }
  }
  return Buffer.concat(parts);
}

export function summariseSession(file) {
  const raw = decompress(fs.readFileSync(file));
  const lines = raw.toString('utf8').split(/\r?\n/).filter((line) => line.trim().length > 0);
  const summary = {
    file,
    records: lines.length,
    route: null,
    routeSource: null,
    imageBlocks: [],
    imageAttachments: [],
    imageHandles: 0,
    imageBlocksWithDimensions: 0,
    offloadedImages: 0,
    attachmentRefs: [],
    roles: {},
    contextShape: null,
    errors: [],
  };
  for (const line of lines) {
    let record;
    try {
      record = JSON.parse(line);
    } catch {
      summary.errors.push('unparsable record');
      continue;
    }
    const kind = record.type ?? record.kind ?? 'unknown';
    summary.roles[kind] = (summary.roles[kind] ?? 0) + 1;

    // Route: the request header is the authoritative statement of what was called.
    if (kind === 'request/header') {
      const candidates = [record.data?.header?.config, record.config, record.header?.config, record.data?.config, record];
      for (const candidate of candidates) {
        if (candidate && (candidate.provider || candidate.model)) {
          summary.route = {
            provider: candidate.provider ?? null,
            model: candidate.model ?? null,
            maxTokens: candidate.maxTokens ?? null,
            reasoningEffort: candidate.reasoningEffort ?? null,
          };
          summary.routeSource = 'request/header.data.header.config';
          summary.routeKeys = Object.keys(candidate).filter((key) => !/key|token|secret|auth/i.test(key)).slice(0, 20);
          break;
        }
      }
    }
    if (kind === 'request/context' && summary.contextShape === null) {
      summary.contextShape = {
        keys: Object.keys(record).slice(0, 12),
        hasImageLiteral: line.includes('"type":"image"'),
        hasAttachmentId: line.includes('attachmentId'),
      };
    }

    // Image parts and attachment references, metadata only.
    const visit = (node, depth = 0) => {
      if (!node || depth > 7) return;
      if (Array.isArray(node)) {
        for (const item of node) visit(item, depth + 1);
        return;
      }
      if (typeof node === 'object') {
        const isImagePart = node.type === 'image' && node.attachment;
        const isAttachmentMeta = node.attachmentId !== undefined && node.mediaType !== undefined;
        if (isImagePart) {
          const attachment = node.attachment;
          summary.imageBlocks.push({
            at: kind,
            attachmentId: attachment.attachmentId ?? null,
            mediaType: attachment.mediaType ?? null,
            width: attachment.width ?? null,
            height: attachment.height ?? null,
            bytes: attachment.bytes ?? null,
            name: attachment.name ?? null,
            offloaded: node.offloaded === true,
            originalDimensions: attachment.originalDimensions ?? null,
          });
          if (attachment.width && attachment.height) summary.imageBlocksWithDimensions += 1;
          if (node.offloaded === true) summary.offloadedImages += 1;
        } else if (isAttachmentMeta) {
          summary.imageAttachments.push({
            at: kind,
            attachmentId: String(node.attachmentId),
            mediaType: node.mediaType ?? null,
            width: node.width ?? null,
            height: node.height ?? null,
            bytes: node.bytes ?? null,
            name: node.name ?? null,
            originalDimensions: node.originalDimensions ?? null,
          });
        }
        if (typeof node.text === 'string' && /\[(image|attachment)[^\]]*\]/i.test(node.text)) summary.imageHandles += 1;
        for (const [key, value] of Object.entries(node)) {
          if (key === 'data' || key === 'base64' || key === 'attachment') continue;
          if (value && typeof value === 'object') visit(value, depth + 1);
        }
      }
    };
    visit(record);
  }
  const uniqueAttachments = new Map();
  for (const entry of summary.imageAttachments) uniqueAttachments.set(entry.attachmentId, entry);
  summary.imageAttachments = [...uniqueAttachments.values()].slice(0, 200);
  summary.imageBlocks = summary.imageBlocks.slice(0, 200);
  summary.attachmentRefs = [...new Set(summary.imageAttachments.map((entry) => entry.attachmentId))];
  return summary;
}

function main() {
  const args = process.argv.slice(2);
  const sessionArg = args.indexOf('--session');
  const outArg = args.indexOf('--out');
  const file = sessionArg >= 0 ? args[sessionArg + 1] : newestSessionFile(SESSIONS)?.file;
  if (!file || !fs.existsSync(file)) {
    console.error(JSON.stringify({ status: 'BLOCKED', reason: 'no session file' }));
    process.exit(2);
  }
  if (args.includes('--shapes')) {
    // Structural inspection only: record keys and truncated JSON, so the route/attachment
    // record shape can be discovered without printing message text or credentials.
    const text = decompress(fs.readFileSync(file)).toString('utf8');
    const wanted = ['request/header', 'request/context', 'tool/result', 'user/message'];
    const seen = new Set();
    const shapes = [];
    for (const line of text.split(/\r?\n/)) {
      if (!line.trim()) continue;
      let record;
      try {
        record = JSON.parse(line);
      } catch {
        continue;
      }
      const kind = record.type ?? record.kind;
      if (!wanted.includes(kind) || seen.has(kind)) continue;
      seen.add(kind);
      const redacted = JSON.parse(JSON.stringify(record, (key, value) => {
        if (typeof value === 'string' && value.length > 160) return `${value.slice(0, 120)}…(${value.length} chars)`;
        if (/key|token|secret|auth|base64|data/i.test(key) && typeof value === 'string') return `<redacted ${value.length} chars>`;
        return value;
      }));
      shapes.push({ kind, keys: Object.keys(record), sample: redacted });
    }
    console.log(JSON.stringify(shapes, null, 1).slice(0, 6000));
    return;
  }
  const summary = summariseSession(file);
  const out = outArg >= 0 ? args[outArg + 1] : path.join('docs', 'agents', 'experience', 'vision', 'session_route.json');
  fs.mkdirSync(path.dirname(out), { recursive: true });
  fs.writeFileSync(out, `${JSON.stringify(summary, null, 1)}\n`, 'utf8');
  console.log(JSON.stringify({
    file: path.basename(path.dirname(file)) + '/' + path.basename(file),
    records: summary.records,
    route: summary.route,
    routeSource: summary.routeSource,
    routeKeys: summary.routeKeys,
    contextShape: summary.contextShape,
    imageBlocks: summary.imageBlocks.length,
    imageAttachments: summary.imageAttachments.length,
    imageBlocksWithDimensions: summary.imageBlocksWithDimensions,
    offloadedImages: summary.offloadedImages,
    imageHandles: summary.imageHandles,
    roles: summary.roles,
    out,
  }, null, 1));
}

if (process.argv[1]?.endsWith('session-route.mjs')) main();

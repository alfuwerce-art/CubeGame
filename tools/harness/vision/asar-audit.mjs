#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §4 — audit of the installed DSH image path.
 *
 * It does not read documentation as truth: it extracts the shipped runtime from
 * `resources/app.asar`, searches the real code for image handling, and reports file:line
 * evidence. The result describes what this installation actually does.
 *
 * Usage: node tools/harness/vision/asar-audit.mjs [--tree <dir>]
 * Output: docs/agents/experience/vision/dsh_image_path_audit.json
 */
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

const DEFAULT_ASAR = 'C:\\Users\\bow\\AppData\\Local\\Programs\\DeepSeek Harness\\resources\\app.asar';
const PREFIX = 'dsh/node_modules/@deepseek-ai/';

function readAsarHeader(asar) {
  const fd = fs.openSync(asar, 'r');
  const head = Buffer.alloc(16);
  fs.readSync(fd, head, 0, 16, 0);
  const sizeField = head.readUInt32LE(4);
  const headerJsonSize = head.readUInt32LE(12);
  const headerBuf = Buffer.alloc(headerJsonSize);
  fs.readSync(fd, headerBuf, 0, headerJsonSize, 16);
  return { fd, header: JSON.parse(headerBuf.toString('utf8')), dataStart: 8 + sizeField };
}

function findNode(header, prefix) {
  let node = header;
  for (const part of prefix.split('/').filter(Boolean)) {
    node = node.files?.[part];
    if (!node) throw new Error(`asar entry not found: ${prefix}`);
  }
  return node;
}

function extract(asar, outRoot, prefix = PREFIX) {
  const { fd, header, dataStart } = readAsarHeader(asar);
  const root = findNode(header, prefix);
  const files = [];
  const walk = (entry, base) => {
    for (const [name, value] of Object.entries(entry.files ?? {})) {
      const full = path.join(base, name);
      if (value.files) {
        walk(value, full);
        continue;
      }
      if (value.link || value.unpacked || !Number.isFinite(Number(value.offset))) continue;
      const outPath = path.join(outRoot, full);
      fs.mkdirSync(path.dirname(outPath), { recursive: true });
      const buf = Buffer.alloc(value.size);
      fs.readSync(fd, buf, 0, value.size, dataStart + Number(value.offset));
      fs.writeFileSync(outPath, buf);
      files.push(path.relative(outRoot, outPath).replace(/\\/g, '/'));
    }
  };
  walk(root, prefix.replace(/\/$/, ''));
  fs.closeSync(fd);
  return files;
}

const PATTERNS = [
  { id: 'read_image-tool', regex: /read_image|readImage/, note: 'инструмент показа локального изображения' },
  { id: 'image-content-part', regex: /type:\s*['"]image['"]|input_image|image_url/, note: 'мультимодальная часть запроса' },
  { id: 'mime-image', regex: /image\/(png|jpeg|webp|gif)/, note: 'распознавание типов изображений' },
  { id: 'attachments', regex: /attachments?\b/, note: 'вложения владельца' },
  { id: 'downscale', regex: /maxImage|imageMax|resize|downscale|maxWidth|maxHeight|scaleForModel/, note: 'масштабирование перед отправкой' },
  { id: 'compaction-image', regex: /compact.{0,40}image|image.{0,40}compact|prune.{0,40}image/i, note: 'изображения при сокращении контекста' },
  { id: 'base64', regex: /base64/, note: 'кодирование байтов изображения' },
  { id: 'vision-capability', regex: /supportsImage|imageInput|multimodal|visionInput/i, note: 'заявленная поддержка изображений у модели' },
  { id: 'model-catalog', regex: /modelCatalog|model-catalog|models\.json/, note: 'каталог моделей провайдера' },
];

function searchTree(root) {
  const findings = [];
  const walk = (dir) => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        if (entry.name === 'node_modules' || entry.name === '.git') continue;
        walk(full);
        continue;
      }
      if (!/\.(js|mjs|cjs|json|md|ts)$/.test(entry.name)) continue;
      let text;
      try {
        text = fs.readFileSync(full, 'utf8');
      } catch {
        continue;
      }
      const lines = text.split(/\r?\n/);
      for (const pattern of PATTERNS) {
        const hits = [];
        lines.forEach((line, index) => {
          if (pattern.regex.test(line)) hits.push({ line: index + 1, text: line.trim().slice(0, 220) });
        });
        if (hits.length === 0) continue;
        findings.push({
          pattern: pattern.id,
          note: pattern.note,
          file: path.relative(root, full).replace(/\\/g, '/'),
          hits: hits.slice(0, 6),
          hitCount: hits.length,
        });
      }
    }
  };
  walk(root);
  return findings;
}

function listFiles(dir, out = []) {
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) listFiles(full, out);
    else out.push(full);
  }
  return out;
}

function main() {
  const args = process.argv.slice(2);
  const treeArg = args.indexOf('--tree');
  const asar = DEFAULT_ASAR;
  if (!fs.existsSync(asar)) {
    console.error(JSON.stringify({ status: 'BLOCKED', reason: `app.asar not found: ${asar}` }));
    process.exit(2);
  }
  const tree = treeArg >= 0 ? args[treeArg + 1] : path.join(os.tmpdir(), 'cubegame-dsh-vision-tree');
  const root = path.join(tree, PREFIX.replace(/\/$/, ''));
  let files;
  if (fs.existsSync(root)) {
    files = listFiles(root).map((file) => path.relative(tree, file).replace(/\\/g, '/'));
  } else {
    fs.mkdirSync(tree, { recursive: true });
    files = extract(asar, tree);
  }

  const findings = searchTree(root);
  const packages = fs.readdirSync(root, { withFileTypes: true })
    .filter((entry) => entry.isDirectory())
    .map((entry) => entry.name)
    .sort();

  const byPattern = {};
  for (const finding of findings) {
    byPattern[finding.pattern] = byPattern[finding.pattern] ?? [];
    byPattern[finding.pattern].push(finding);
  }

  // Model/provider surface: which packages mention a provider at all.
  const providerPackages = packages.filter((name) => /llm|provider|model|deepseek|openai/i.test(name));

  const report = {
    generatedAt: new Date().toISOString(),
    asar,
    extractionTree: tree,
    runtimePackages: packages.length,
    filesScanned: files.length,
    patternsFound: Object.keys(byPattern).sort(),
    patternsMissing: PATTERNS.map((p) => p.id).filter((id) => !byPattern[id]),
    providerPackages,
    packagesWithImageCode: [...new Set(findings.map((f) => f.file.split('/')[1]))].sort(),
    findings,
  };

  const outDir = path.join(process.cwd(), 'docs', 'agents', 'experience', 'vision');
  fs.mkdirSync(outDir, { recursive: true });
  fs.writeFileSync(path.join(outDir, 'dsh_image_path_audit.json'), `${JSON.stringify(report, null, 1)}\n`, 'utf8');

  console.log(JSON.stringify({
    filesScanned: report.filesScanned,
    runtimePackages: report.runtimePackages,
    patternsFound: report.patternsFound,
    patternsMissing: report.patternsMissing,
    providerPackages,
    packagesWithImageCode: report.packagesWithImageCode,
    out: path.join('docs', 'agents', 'experience', 'vision', 'dsh_image_path_audit.json'),
  }, null, 1));
}

main();

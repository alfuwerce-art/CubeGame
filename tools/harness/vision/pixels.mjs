#!/usr/bin/env node
/**
 * CUBEGAME-DSH-VISION-01 §7/§12 — pixel access for evidence checks, without any image library.
 *
 * Two jobs:
 *   1. prove a capture is not a black/blank frame (mean luminance, spread, distinct colours);
 *   2. cut detail tiles out of a large capture so the model can look at a region at full
 *      resolution instead of receiving one downscaled overview (42 px per vision token).
 *
 * Supports 8-bit truecolour RGB/RGBA PNGs (the format Unreal and our writers produce).
 */
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

function crc32(buffer) {
  let crc = 0xffffffff;
  for (const byte of buffer) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit += 1) crc = crc & 1 ? (crc >>> 1) ^ 0xedb88320 : crc >>> 1;
  }
  return (crc ^ 0xffffffff) >>> 0;
}

export function writePng(file, width, height, rgb) {
  const raw = Buffer.alloc((width * 3 + 1) * height);
  for (let y = 0; y < height; y += 1) {
    raw[y * (width * 3 + 1)] = 0;
    for (let x = 0; x < width; x += 1) {
      const src = (y * width + x) * 3;
      const dst = y * (width * 3 + 1) + 1 + x * 3;
      raw[dst] = rgb[src];
      raw[dst + 1] = rgb[src + 1];
      raw[dst + 2] = rgb[src + 2];
    }
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8;
  ihdr[9] = 2;
  const chunk = (type, data) => {
    const length = Buffer.alloc(4);
    length.writeUInt32BE(data.length);
    const body = Buffer.concat([Buffer.from(type, 'ascii'), data]);
    const crc = Buffer.alloc(4);
    crc.writeUInt32BE(crc32(body));
    return Buffer.concat([length, body, crc]);
  };
  fs.writeFileSync(file, Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw, { level: 9 })),
    chunk('IEND', Buffer.alloc(0)),
  ]));
  return file;
}

/** Minimal PNG reader: 8-bit RGB/RGBA, non-interlaced. Throws on anything else. */
export function readPng(file) {
  const buffer = fs.readFileSync(file);
  if (buffer[0] !== 0x89 || buffer.toString('ascii', 1, 4) !== 'PNG') throw new Error(`${file}: not a PNG`);
  let offset = 8;
  let width = 0;
  let height = 0;
  let bitDepth = 0;
  let colourType = 0;
  const idat = [];
  while (offset < buffer.length) {
    const length = buffer.readUInt32BE(offset);
    const type = buffer.toString('ascii', offset + 4, offset + 8);
    const data = buffer.subarray(offset + 8, offset + 8 + length);
    if (type === 'IHDR') {
      width = data.readUInt32BE(0);
      height = data.readUInt32BE(4);
      bitDepth = data[8];
      colourType = data[9];
      if (data[12] !== 0) throw new Error(`${file}: interlaced PNG is not supported`);
    } else if (type === 'IDAT') {
      idat.push(data);
    } else if (type === 'IEND') {
      break;
    }
    offset += 12 + length;
  }
  if (bitDepth !== 8 || (colourType !== 2 && colourType !== 6)) {
    throw new Error(`${file}: only 8-bit RGB/RGBA PNG is supported (bitDepth=${bitDepth}, colourType=${colourType})`);
  }
  const channels = colourType === 6 ? 4 : 3;
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const stride = width * channels;
  const pixels = Buffer.alloc(width * height * 3);
  let previous = Buffer.alloc(stride);
  for (let y = 0; y < height; y += 1) {
    const filter = raw[y * (stride + 1)];
    const line = raw.subarray(y * (stride + 1) + 1, y * (stride + 1) + 1 + stride);
    const current = Buffer.alloc(stride);
    for (let x = 0; x < stride; x += 1) {
      const rawByte = line[x];
      const left = x >= channels ? current[x - channels] : 0;
      const up = previous[x];
      const upLeft = x >= channels ? previous[x - channels] : 0;
      let value;
      switch (filter) {
        case 0: value = rawByte; break;
        case 1: value = rawByte + left; break;
        case 2: value = rawByte + up; break;
        case 3: value = rawByte + Math.floor((left + up) / 2); break;
        case 4: {
          const p = left + up - upLeft;
          const pa = Math.abs(p - left);
          const pb = Math.abs(p - up);
          const pc = Math.abs(p - upLeft);
          value = rawByte + (pa <= pb && pa <= pc ? left : pb <= pc ? up : upLeft);
          break;
        }
        default: throw new Error(`${file}: unknown PNG filter ${filter}`);
      }
      current[x] = value & 0xff;
    }
    for (let x = 0; x < width; x += 1) {
      pixels[(y * width + x) * 3] = current[x * channels];
      pixels[(y * width + x) * 3 + 1] = current[x * channels + 1];
      pixels[(y * width + x) * 3 + 2] = current[x * channels + 2];
    }
    previous = current;
  }
  return { width, height, pixels };
}

/** Statistics that separate a real capture from a black or blank frame. */
export function imageStats(image) {
  const { width, height, pixels } = image;
  let sum = 0;
  let sumSq = 0;
  const colours = new Set();
  const count = width * height;
  for (let i = 0; i < count; i += 1) {
    const r = pixels[i * 3];
    const g = pixels[i * 3 + 1];
    const b = pixels[i * 3 + 2];
    const luminance = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    sum += luminance;
    sumSq += luminance * luminance;
    if (colours.size < 4096) colours.add((r >> 3) << 10 | (g >> 3) << 5 | (b >> 3));
  }
  const mean = sum / count;
  const variance = Math.max(0, sumSq / count - mean * mean);
  return {
    width,
    height,
    meanLuminance: Number(mean.toFixed(2)),
    stdLuminance: Number(Math.sqrt(variance).toFixed(2)),
    distinctColourBuckets: colours.size,
    // A usable evidence frame is neither black nor a flat fill.
    nonBlack: mean > 4,
    nonFlat: Math.sqrt(variance) > 1.5 || colours.size > 8,
  };
}

/** Cut one region out of a capture and write it as a separate full-resolution tile. */
export function cropPng(sourceFile, rect, outFile) {
  const image = readPng(sourceFile);
  const x0 = Math.max(0, Math.min(image.width - 1, Math.round(rect.x)));
  const y0 = Math.max(0, Math.min(image.height - 1, Math.round(rect.y)));
  const w = Math.max(1, Math.min(image.width - x0, Math.round(rect.width)));
  const h = Math.max(1, Math.min(image.height - y0, Math.round(rect.height)));
  const out = Buffer.alloc(w * h * 3);
  for (let y = 0; y < h; y += 1) {
    for (let x = 0; x < w; x += 1) {
      const src = ((y0 + y) * image.width + (x0 + x)) * 3;
      const dst = (y * w + x) * 3;
      out[dst] = image.pixels[src];
      out[dst + 1] = image.pixels[src + 1];
      out[dst + 2] = image.pixels[src + 2];
    }
  }
  fs.mkdirSync(path.dirname(outFile), { recursive: true });
  writePng(outFile, w, h, out);
  return { file: outFile, width: w, height: h };
}

function main() {
  const args = process.argv.slice(2);
  const file = args[0];
  if (!file) {
    console.error('usage: pixels.mjs <png> [--crop x,y,w,h --out file]');
    process.exit(2);
  }
  if (args.includes('--crop')) {
    const rect = args[args.indexOf('--crop') + 1].split(',').map(Number);
    const out = args[args.indexOf('--out') + 1];
    console.log(JSON.stringify(cropPng(file, { x: rect[0], y: rect[1], width: rect[2], height: rect[3] }, out), null, 1));
    return;
  }
  console.log(JSON.stringify(imageStats(readPng(file)), null, 1));
}

if (process.argv[1]?.endsWith('pixels.mjs')) main();

/**
 * Material Validator (CUBEGAME-DSH-HARDENING-02 §14, §22).
 *
 * Checks the technical facts a viewer cannot check by eye: colour space, compression, filter,
 * mip generation, which material inputs are really connected, and the compiled shader cost.
 * It deliberately does not judge whether the colour looks like bark.
 */
export const TEXTURE_RULES = {
  BC: { srgb: true, compression: ['TC_DEFAULT', 'TC_BC7'], allowNearest: false },
  N: { srgb: false, compression: ['TC_NORMALMAP'], allowNearest: false },
  H: { srgb: false, compression: ['TC_GRAYSCALE', 'TC_MASKS', 'TC_DISPLACEMENTMAP'], allowNearest: true },
  R: { srgb: false, compression: ['TC_GRAYSCALE', 'TC_MASKS'], allowNearest: true },
};

function parseEnum(value) {
  if (typeof value !== 'string') return String(value);
  const match = value.match(/([A-Z][A-Z0-9_]+)\s*:/);
  return match ? match[1] : value;
}

/** @returns {{status:'PASS'|'FAIL', findings: object[], textures: object[]}} */
export function validateTextures(snapshot) {
  const imported = snapshot?.imported ?? snapshot?.returnValue?.imported ?? [];
  const findings = [];
  const textures = [];
  for (const entry of imported) {
    const name = String(entry.asset ?? '').split('/').pop();
    const kind = name.split('_').pop();
    const rule = TEXTURE_RULES[kind];
    if (!rule) {
      findings.push({ id: `unknown-kind:${name}`, ok: false, weight: 'warning', detail: 'суффикс карты не распознан' });
      continue;
    }
    const srgb = entry.srgbNow === true || String(entry.srgbNow).toLowerCase() === 'true';
    const compression = parseEnum(entry.compressionNow);
    const filter = parseEnum(entry.filterNow);
    const mips = parseEnum(entry.mipGenNow);
    const record = { asset: name, kind, srgb, compression, filter, mips, bytes: entry.bytes };
    textures.push(record);

    findings.push({
      id: `srgb:${name}`, ok: srgb === rule.srgb, weight: 'error',
      detail: `sRGB=${srgb}, ожидается ${rule.srgb}`,
    });
    findings.push({
      id: `compression:${name}`, ok: rule.compression.includes(compression), weight: 'error',
      detail: `сжатие ${compression}, ожидается ${rule.compression.join('|')}`,
    });
    if (filter === 'TF_NEAREST' && !rule.allowNearest) {
      findings.push({ id: `filter:${name}`, ok: false, weight: 'warning',
        detail: 'TF_NEAREST на карте, которой он не показан: проверить на игровой дистанции и в движении' });
    }
    findings.push({
      id: `mips:${name}`, ok: mips !== 'TMGS_NO_MIPMAPS', weight: 'warning',
      detail: `генерация мипов ${mips}`,
    });
  }
  if (imported.length === 0) {
    findings.push({ id: 'textures-present', ok: false, weight: 'error', detail: 'нет импортированных текстур' });
  }
  const errors = findings.filter((finding) => !finding.ok && finding.weight === 'error');
  return { status: errors.length === 0 ? 'PASS' : 'FAIL', findings, textures };
}

export const MATERIAL_RULES = {
  requiredInputs: ['MP_BASE_COLOR', 'MP_ROUGHNESS'],
  maxPixelInstructions: 400,
  maxSamplers: 8,
  minUsedTextures: 1,
};

/** @returns {{status:'PASS'|'FAIL', findings: object[], materials: object[]}} */
export function validateMaterials(snapshot) {
  const list = snapshot?.materials ?? snapshot?.returnValue?.materials ?? [];
  const findings = [];
  const materials = [];
  for (const entry of list) {
    const name = String(entry.asset ?? '').split('/').pop();
    const inputs = new Map((entry.inputs ?? []).map((input) => [input.input, input]));
    for (const required of MATERIAL_RULES.requiredInputs) {
      const input = inputs.get(required);
      findings.push({
        id: `input:${name}:${required}`,
        ok: Boolean(input && input.connected),
        weight: 'error',
        detail: input?.connected ? `подключено: ${input.connected}` : 'вход не подключён',
      });
    }
    const stats = entry.shaderStatistics ?? {};
    const instructions = Number(stats.num_pixel_shader_instructions ?? 0);
    if (instructions > 0) {
      findings.push({
        id: `cost:${name}`, ok: instructions <= MATERIAL_RULES.maxPixelInstructions, weight: 'warning',
        detail: `${instructions} пиксельных инструкций (бюджет ${MATERIAL_RULES.maxPixelInstructions})`,
      });
    }
    const samplers = Number(stats.num_samplers ?? 0);
    findings.push({ id: `samplers:${name}`, ok: samplers <= MATERIAL_RULES.maxSamplers, weight: 'warning',
      detail: `${samplers} сэмплеров` });
    const textures = (entry.usedTextures ?? []).length;
    // A constant (single-tone) material legitimately uses no textures; a textured surface
    // without any texture is a defect in the authoring, not a stylistic choice.
    const isConstant = textures === 0 && name.includes('Gray');
    findings.push({ id: `textures:${name}`, ok: textures >= MATERIAL_RULES.minUsedTextures || isConstant,
      weight: isConstant ? 'info' : 'error',
      detail: isConstant ? 'однотонный материал без текстур (ожидаемо)' : `${textures} текстур в материале` });
    materials.push({ asset: name, instructions, samplers, textures, bytes: entry.bytes });
  }
  if (list.length === 0) findings.push({ id: 'materials-present', ok: false, weight: 'error', detail: 'нет материалов' });
  const errors = findings.filter((finding) => !finding.ok && finding.weight === 'error');
  return { status: errors.length === 0 ? 'PASS' : 'FAIL', findings, materials };
}

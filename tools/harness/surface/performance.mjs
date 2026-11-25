/**
 * Performance Validator (CUBEGAME-DSH-HARDENING-02 §20, T14).
 *
 * Compares the three foliage methods on measured numbers only, and reports the instance
 * scaling group sizes that were actually spawned. It refuses to invent a polygon limit:
 * the output is a comparison table plus explicit open questions, not a rule.
 */
export const PERFORMANCE_RULES = {
  reliefPerThousandTriangles: 1.0,   // cm of relief per 1000 triangles — higher is cheaper
  assetByteWarning: 300 * 1024,
  instanceCounts: [1, 100, 500],
};

function pick(sample) {
  const data = sample?.returnValue ?? sample;
  const stats = data?.stats ?? data?.detailed?.stats ?? {};
  const asset = data?.asset ?? data?.detailedAsset ?? {};
  const relief = data?.relief ?? data?.detailed?.relief ?? {};
  return {
    triangles: stats.triangles ?? 0,
    vertices: stats.vertices ?? 0,
    bytes: asset.assetFileBytes ?? 0,
    reliefMax: relief.protrusionMax ?? 0,
    closed: stats.closed ?? null,
    components: stats.components ?? null,
  };
}

export function compareMethods(evidence) {
  const methods = [];
  const foliage = evidence.sample_foliage;
  if (foliage) {
    methods.push({ id: 'A-geometry', note: 'локальные геометрические группы листьев', ...pick(foliage) });
  }
  const bc = evidence.methods_bc?.methods ?? {};
  if (bc.B_displacement) {
    methods.push({ id: 'B-displacement', note: 'адаптивная тесселяция + displace_from_texture_map',
      triangles: bc.B_displacement.stats?.triangles ?? 0,
      vertices: bc.B_displacement.stats?.vertices ?? 0,
      bytes: bc.B_displacement.asset?.assetFileBytes ?? 0,
      reliefMax: bc.B_displacement.relief?.protrusionMax ?? 0,
      closed: bc.B_displacement.stats?.closed ?? null,
      components: bc.B_displacement.stats?.components ?? null });
  }
  if (bc.C_combined) {
    methods.push({ id: 'C-combined', note: 'крупная геометрия + запечённые карты',
      triangles: bc.C_combined.stats?.triangles ?? 0,
      vertices: bc.C_combined.stats?.vertices ?? 0,
      bytes: bc.C_combined.asset?.assetFileBytes ?? 0,
      reliefMax: bc.C_combined.relief?.protrusionMax ?? 0,
      closed: bc.C_combined.stats?.closed ?? null,
      components: bc.C_combined.stats?.components ?? null });
  }
  for (const method of methods) {
    method.reliefPerThousandTriangles = method.triangles
      ? Number(((method.reliefMax / method.triangles) * 1000).toFixed(3))
      : 0;
  }
  const findings = [];
  const cheapest = [...methods].sort((a, b) =>
    b.reliefPerThousandTriangles - a.reliefPerThousandTriangles)[0];
  if (cheapest) {
    findings.push({ id: 'cheapest-relief', ok: true, weight: 'info',
      detail: `${cheapest.id} даёт больше всего рельефа на треугольник (${cheapest.reliefPerThousandTriangles})` });
  }
  for (const method of methods) {
    if (method.bytes > PERFORMANCE_RULES.assetByteWarning) {
      findings.push({ id: `asset-size:${method.id}`, ok: false, weight: 'warning',
        detail: `${method.id}: ${(method.bytes / 1024).toFixed(0)} КБ (порог предупреждения ${PERFORMANCE_RULES.assetByteWarning / 1024} КБ)` });
    }
  }
  return { methods, findings, cheapest: cheapest?.id ?? null };
}

/** Instance scaling: what was actually spawned in the lab level. */
export function instanceScaling(evidence) {
  const groups = evidence.lab?.groups ?? [];
  const rows = groups.map((group) => ({
    count: group.count,
    actors: group.actors,
    components: group.components,
    secondsToSpawn: group.secondsToSpawn,
  }));
  const complete = PERFORMANCE_RULES.instanceCounts.every((count) => rows.some((row) => row.count === count));
  return {
    rows,
    complete,
    note: complete
      ? 'группы 1/100/500 созданы; GPU/CPU кадровые времена для групп не сняты — Stat-замеры в редакторе не выполнялись'
      : 'неполный набор групп',
  };
}

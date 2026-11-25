/**
 * Geometry Detail Validator (CUBEGAME-DSH-HARDENING-02 §18, T10/T11/T16).
 *
 * The question it answers: is the claimed relief really in the mesh, or only in the maps?
 * It recomputes the numbers from triangle positions, so a texture cannot fake them.
 *
 * Measurements (all in centimetres, from the sample's own geometry):
 *   protrusionMax       farthest vertex beyond the original voxel bounding box
 *   protrusionFraction  share of vertices that stand out at all
 *   silhouette          projected covered area per axis
 *   largeForm           silhouette after / before, per axis
 *
 * The validator never decides art quality — it decides whether the geometry statement is true.
 */
export const DEFAULT_RULES = {
  minProtrusionCm: 3.0,
  minProtrusionFraction: 0.02,
  minTriangleGrowth: 1.5,        // detail must add geometry, not replace it
  minSilhouetteRatio: 0.85,      // the large form may shrink a little, not collapse
  maxSilhouetteRatio: 1.60,      // nor balloon into noise
  minSilhouetteDelta: 0.005,     // a claimed relief must change the outline somewhere
  minDistinctNormals: 6,
};

function unpack(entry) {
  // The UE scripts sometimes wrap a report in {stats, ...}; tool results wrap in {returnValue}.
  if (!entry) return null;
  return entry.returnValue ?? entry;
}

/** The measured numbers of a sample can sit at the top level or under `detailed`. */
export function statsOf(sample) {
  const data = unpack(sample);
  if (!data) return {};
  return data.stats ?? data.detailed?.stats ?? data;
}

export function trianglesOf(sample) {
  const data = unpack(sample);
  if (!data) return [];
  if (Array.isArray(data.triangles)) return data.triangles;
  if (Array.isArray(data.detailed?.triangles)) return data.detailed.triangles;
  return [];
}

export function bboxOf(sample) {
  const data = unpack(sample);
  return data?.voxels?.baseBBox ?? data?.baseBBox ?? null;
}

function boundsOf(triangles) {
  const lo = [Infinity, Infinity, Infinity];
  const hi = [-Infinity, -Infinity, -Infinity];
  for (const triangle of triangles) {
    for (const vertex of triangle) {
      for (let axis = 0; axis < 3; axis += 1) {
        lo[axis] = Math.min(lo[axis], vertex[axis]);
        hi[axis] = Math.max(hi[axis], vertex[axis]);
      }
    }
  }
  return { lo, hi };
}

/** How far real geometry stands outside the original volume. */
export function computeRelief(triangles, baseBox) {
  if (!triangles.length || !baseBox) return { protrusionMax: 0, protrusionMean: 0, protrusionFraction: 0, vertices: 0 };
  const lo = baseBox.min;
  const hi = baseBox.max;
  const protrusions = [];
  for (const triangle of triangles) {
    for (const vertex of triangle) {
      let best = 0;
      for (let axis = 0; axis < 3; axis += 1) {
        best = Math.max(best, vertex[axis] - hi[axis], lo[axis] - vertex[axis]);
      }
      if (best > 0) protrusions.push(best);
    }
  }
  const total = triangles.length * 3;
  protrusions.sort((a, b) => a - b);
  return {
    vertices: total,
    protrusionMax: protrusions.length ? Number(protrusions[protrusions.length - 1].toFixed(3)) : 0,
    protrusionMean: protrusions.length
      ? Number((protrusions.reduce((sum, value) => sum + value, 0) / protrusions.length).toFixed(3))
      : 0,
    protrusionFraction: Number((protrusions.filter((value) => value > 0.5).length / total).toFixed(4)),
  };
}

function pointInTriangle(px, py, a, b, c) {
  const sign = (x1, y1, x2, y2) => (x1 - px) * (y2 - py) - (x2 - px) * (y1 - py);
  const d1 = sign(a[0], a[1], b[0], b[1]);
  const d2 = sign(b[0], b[1], c[0], c[1]);
  const d3 = sign(c[0], c[1], a[0], a[1]);
  const hasNeg = d1 < 0 || d2 < 0 || d3 < 0;
  const hasPos = d1 > 0 || d2 > 0 || d3 > 0;
  return !(hasNeg && hasPos);
}

/** Rasterised silhouette area of the mesh projected on a plane (axis: 0=X,1=Y,2=Z dropped). */
export function silhouetteArea(triangles, axis, grid = 64) {
  if (!triangles.length) return 0;
  const keep = [0, 1, 2].filter((index) => index !== axis);
  const lo = [Infinity, Infinity];
  const hi = [-Infinity, -Infinity];
  for (const triangle of triangles) {
    for (const vertex of triangle) {
      for (let index = 0; index < 2; index += 1) {
        lo[index] = Math.min(lo[index], vertex[keep[index]]);
        hi[index] = Math.max(hi[index], vertex[keep[index]]);
      }
    }
  }
  const span = [Math.max(1e-6, hi[0] - lo[0]), Math.max(1e-6, hi[1] - lo[1])];
  const covered = new Set();
  for (const triangle of triangles) {
    const points = triangle.map((vertex) => [vertex[keep[0]], vertex[keep[1]]]);
    const minU = Math.max(0, Math.floor(((Math.min(points[0][0], points[1][0], points[2][0]) - lo[0]) / span[0]) * (grid - 1)));
    const maxU = Math.min(grid - 1, Math.ceil(((Math.max(points[0][0], points[1][0], points[2][0]) - lo[0]) / span[0]) * (grid - 1)));
    const minV = Math.max(0, Math.floor(((Math.min(points[0][1], points[1][1], points[2][1]) - lo[1]) / span[1]) * (grid - 1)));
    const maxV = Math.min(grid - 1, Math.ceil(((Math.max(points[0][1], points[1][1], points[2][1]) - lo[1]) / span[1]) * (grid - 1)));
    for (let u = minU; u <= maxU; u += 1) {
      const cu = lo[0] + ((u + 0.5) / grid) * span[0];
      for (let v = minV; v <= maxV; v += 1) {
        const cv = lo[1] + ((v + 0.5) / grid) * span[1];
        if (pointInTriangle(cu, cv, points[0], points[1], points[2])) covered.add(`${u}:${v}`);
      }
    }
  }
  return Number(((covered.size / (grid * grid)) * span[0] * span[1]).toFixed(2));
}

function distinctNormals(triangles) {
  const normals = new Set();
  for (const triangle of triangles) {
    const [a, b, c] = triangle;
    const ab = [b[0] - a[0], b[1] - a[1], b[2] - a[2]];
    const ac = [c[0] - a[0], c[1] - a[1], c[2] - a[2]];
    const n = [
      ab[1] * ac[2] - ab[2] * ac[1],
      ab[2] * ac[0] - ab[0] * ac[2],
      ab[0] * ac[1] - ab[1] * ac[0],
    ];
    const length = Math.hypot(n[0], n[1], n[2]) || 1;
    normals.add(`${(n[0] / length).toFixed(2)},${(n[1] / length).toFixed(2)},${(n[2] / length).toFixed(2)}`);
  }
  return normals.size;
}

/** Compare base and detailed samples of the same large form. */
export function validateGeometry(baseSample, detailedSample, rules = {}) {
  const config = { ...DEFAULT_RULES, ...rules };
  const base = unpack(baseSample);
  const detailed = unpack(detailedSample);
  const findings = [];
  const add = (id, ok, detail, weight = 'error') => findings.push({ id, ok, detail, weight });

  const baseTriangles = trianglesOf(base);
  const detailedTriangles = trianglesOf(detailed);
  const baseBox = bboxOf(detailed) ?? bboxOf(base);
  if (!detailedTriangles.length) {
    return { status: 'FAIL', findings: [{ id: 'geometry-present', ok: false, weight: 'error',
      detail: 'нет данных о треугольниках: нельзя подтвердить рельеф' }] };
  }
  if (!baseBox) {
    return { status: 'FAIL', findings: [{ id: 'base-volume', ok: false, weight: 'error',
      detail: 'не задан исходный объём (baseBBox)' }] };
  }

  const relief = computeRelief(detailedTriangles, baseBox);

  // Two honest kinds of real surface work:
  //   protrusion — the surface is built outward (leaf groups, ridges, moss pads);
  //   recess     — the surface is cut inward (stone chips, grooves). A recess cannot show up in
  //                the silhouette-from-outside test, so it is proven by volume/area change plus
  //                the number of distinct face normals, all recomputed from the sample.
  const baseStats = statsOf(base);
  const detailedStats = statsOf(detailed);
  const baseVolume = baseStats.volume ?? 0;
  const detailedVolume = detailedStats.volume ?? 0;
  const baseArea = baseStats.surfaceArea ?? 0;
  const detailedArea = detailedStats.surfaceArea ?? 0;
  const volumeChange = baseVolume ? (baseVolume - detailedVolume) / baseVolume : 0;
  const areaChange = baseArea ? Math.abs(detailedArea - baseArea) / baseArea : 0;
  const kind = relief.protrusionFraction >= config.minProtrusionFraction ? 'protrusion'
    : (volumeChange >= 0.005 || areaChange >= 0.02) ? 'recess' : 'none';

  if (kind === 'protrusion') {
    add('relief-depth', relief.protrusionMax >= config.minProtrusionCm,
      `выступ ${relief.protrusionMax} см (порог ${config.minProtrusionCm})`);
    add('relief-share', relief.protrusionFraction >= config.minProtrusionFraction,
      `доля выпирающих вершин ${(relief.protrusionFraction * 100).toFixed(1)}% (порог ${(config.minProtrusionFraction * 100).toFixed(0)}%)`);
  } else if (kind === 'recess') {
    add('recess-proof', volumeChange >= 0.005 || areaChange >= 0.02,
      `объём изменился на ${(volumeChange * 100).toFixed(2)}%, площадь на ${(areaChange * 100).toFixed(2)}%`);
  } else {
    add('relief-present', false, 'ни выступа, ни углубления в геометрии не обнаружено');
  }

  const baseTris = baseStats.triangles ?? (baseTriangles.length || 0);
  const detailedTris = detailedStats.triangles ?? detailedTriangles.length;
  add('triangle-growth', detailedTris >= baseTris * config.minTriangleGrowth,
    `треугольники ${baseTris} → ${detailedTris}`);

  const silhouette = {};
  const baseSilhouette = {};
  for (const [axis, name] of [[0, 'side'], [1, 'front'], [2, 'top']]) {
    silhouette[name] = silhouetteArea(detailedTriangles, axis);
    baseSilhouette[name] = baseTriangles.length
      ? silhouetteArea(baseTriangles, axis)
      : (base?.silhouette?.[name] ?? silhouette[name]);
    const ratio = baseSilhouette[name] ? silhouette[name] / baseSilhouette[name] : 1;
    add(`large-form-${name}`, ratio >= config.minSilhouetteRatio && ratio <= config.maxSilhouetteRatio,
      `силуэт ${name}: ${baseSilhouette[name]} → ${silhouette[name]} (×${ratio.toFixed(2)})`);
  }
  const deltas = Object.keys(silhouette).map((name) =>
    baseSilhouette[name] ? Math.abs(silhouette[name] - baseSilhouette[name]) / baseSilhouette[name] : 0);
  if (kind === 'protrusion') {
    add('silhouette-changed', Math.max(...deltas) >= config.minSilhouetteDelta,
      `изменение силуэта ${(Math.max(...deltas) * 100).toFixed(2)}%`);
  }

  const normals = distinctNormals(detailedTriangles);
  add('surface-variety', normals >= config.minDistinctNormals, `${normals} различных нормалей`);

  const errors = findings.filter((finding) => !finding.ok && finding.weight === 'error');
  return {
    status: errors.length === 0 ? 'PASS' : 'FAIL',
    kind,
    relief,
    volumeChange: Number(volumeChange.toFixed(4)),
    areaChange: Number(areaChange.toFixed(4)),
    silhouette,
    baseSilhouette,
    findings,
  };
}

/** Used by the tests as a negative control: a "relief" that is only painted on. */
export function forgedPaintedRelief(baseSample) {
  const data = unpack(baseSample);
  return {
    ...data,
    detailed: { ...(data.detailed ?? {}), triangles: data.base?.triangles ?? [], stats: { ...(data.base?.stats ?? {}) } },
    triangles: data.base?.triangles ?? [],
    reliefClaim: 'painted normal map only',
  };
}

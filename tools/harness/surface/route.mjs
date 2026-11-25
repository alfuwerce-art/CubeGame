/**
 * Surface Method Selector (CUBEGAME-DSH-HARDENING-02 §22).
 *
 * Turns "make the crown read as volumetric leaves" into an ordered pipeline of technologies
 * this editor can actually run, and refuses the route when a required capability is missing
 * or only partially verified. The rules below encode what the measurements showed:
 *
 *   - geometric stamping (method A) costs ~13–19 triangles per leaf group and keeps the
 *     silhouette; texture displacement (method B) needed 8918 triangles for the same sample
 *     versus 2159 for A (methods_bc.json) — so displacement is not the default for foliage;
 *   - baking (method C) is the way to keep fine detail on an optimised mesh, but it can only
 *     carry detail that does not define the silhouette.
 */
import { statusOf } from './registry.mjs';

export const TASK_ROUTES = {
  foliage: {
    label: 'volumetric leaf relief on an existing voxel crown',
    method: 'geometry-first',
    pipeline: [
      'geometry-scripting: build the voxel shell, remove hidden interior faces',
      'surface-modeling: stamp reusable leaf groups on exposed faces only',
      'geometry-validator: prove the relief is geometric (grey-material state B)',
      'texture-baking: bake fine detail for the optimised variant (method C)',
      'material-authoring: base colour / normal / roughness with correct colour space',
      'visual-diagnostics: lit, base colour, normal and wireframe evidence',
      'asset-optimization: simplify, compare triangle cost and instancing',
    ],
    required: ['geometry-script', 'dynamic-mesh', 'mesh-modeling-tools', 'material-editor', 'texture-baking'],
    recommended: ['texture-graph', 'nanite'],
    forbidden: ['procedural-vegetation-editor'],
    triangleBudgetHint: 'A: ~19 tri per leaf group; B: 4x the triangles for the same form',
  },
  bark: {
    label: 'angular bark ridges on voxel wood segments',
    method: 'geometry-first',
    pipeline: [
      'geometry-scripting: voxel shell + chamfer the large segments',
      'surface-modeling: shallow ridges and thin cracks along the grain',
      'material-authoring: muted brown base colour, roughness, grain normal',
      'visual-diagnostics: lit capture at 2 m and at game distance',
      'asset-optimization: keep ridges as geometry, bake only micro-grain',
    ],
    required: ['geometry-script', 'mesh-modeling-tools', 'material-editor'],
    recommended: ['texture-baking'],
    forbidden: [],
  },
  stone: {
    label: 'chipped stone blocks with chamfered edges',
    method: 'geometry-first',
    pipeline: [
      'geometry-scripting: block + bevel all polygroup edges',
      'surface-modeling: boolean chips at corners and edges',
      'material-authoring: matte roughness, baked cracks, no colour mosaic',
      'visual-diagnostics: wireframe + lit evidence',
      'asset-optimization: compare chamfer subdivisions against triangle cost',
    ],
    required: ['geometry-script', 'mesh-modeling-tools', 'material-editor'],
    recommended: ['texture-baking'],
    forbidden: [],
  },
  moss: {
    label: 'volumetric moss layer over stone or wood',
    method: 'combined',
    pipeline: [
      'geometry-scripting: low pads with their own material slot',
      'surface-modeling: uneven pad heights, overlap across the material border',
      'material-authoring: separate moss material with readable boundary',
      'visual-diagnostics: base colour + lit evidence for the border',
      'asset-optimization: instance pads, keep the layer under a triangle budget',
    ],
    required: ['geometry-script', 'material-editor'],
    recommended: ['texture-baking'],
    forbidden: [],
  },
};

/**
 * @returns {{task: string, status: 'OK'|'BLOCKED', method: string, pipeline: string[],
 *            missing: {id: string, status: string}[], warnings: string[]}}
 */
export function route(taskId, registry) {
  const routeDef = TASK_ROUTES[taskId];
  if (!routeDef) throw new Error(`unknown surface task: ${taskId}`);
  const missing = [];
  const warnings = [];
  for (const id of routeDef.required) {
    const status = statusOf(registry, id);
    if (status === 'MISSING' || status === 'UNKNOWN') missing.push({ id, status });
    else if (status === 'PARTIAL') warnings.push(`${id} is PARTIAL: route is allowed, claim is limited`);
  }
  for (const id of routeDef.recommended) {
    const status = statusOf(registry, id);
    if (status === 'PARTIAL' || status === 'MISSING') warnings.push(`${id} (${status}) — optional step skipped`);
  }
  for (const id of routeDef.forbidden) {
    const status = statusOf(registry, id);
    if (status === 'AVAILABLE' || status === 'PARTIAL') {
      warnings.push(`${id} is present but must not be used for this task (voxel form must survive)`);
    } else {
      warnings.push(`${id} is ${status}: the route must not depend on it (voxel form stays the base)`);
    }
  }
  return {
    task: taskId,
    label: routeDef.label,
    status: missing.length === 0 ? 'OK' : 'BLOCKED',
    method: routeDef.method,
    pipeline: routeDef.pipeline,
    missing,
    warnings,
    triangleBudgetHint: routeDef.triangleBudgetHint ?? '',
  };
}

/** Route every known task, for the report. */
export function routeAll(registry) {
  return Object.keys(TASK_ROUTES).map((task) => route(task, registry));
}

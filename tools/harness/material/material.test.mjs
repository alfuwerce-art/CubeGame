/**
 * Tests for the material tooling layer (CUBEGAME-DSH-MATERIAL-01 §23 T01/T03/T24).
 *
 * They run without the editor: the inventory is derived from recorded evidence, and the comparison
 * refuses to call anything "comparable" while a route or the independent critic is missing.
 *
 *   node --test tools/harness/material/material.test.mjs
 */
import assert from 'node:assert/strict';
import test from 'node:test';

import { buildInventory, compareRoutes, TOOL_MATRIX } from './tools.mjs';

test('inventory covers every tool the owner listed', () => {
  const inventory = buildInventory({ editorRunning: false });
  const ids = inventory.rows.map((row) => row.id);
  for (const required of ['texture-graph-editor', 'texture-graph-mcp-toolset', 'material-editor',
    'material-functions', 'material-instances', 'material-layers', 'texture-asset-editor', 'uv-editor',
    'modeling-tools', 'geometry-script', 'dynamic-mesh', 'texture-baking', 'nanite-displacement',
    'python-scripting', 'editor-scripting-utilities', 'official-mcp']) {
    assert.ok(ids.includes(required), `${required} missing from the inventory`);
  }
  assert.equal(inventory.rows.length, TOOL_MATRIX.length);
});

test('a tool is only AVAILABLE when a recorded run exists', () => {
  const inventory = buildInventory({ editorRunning: false });
  for (const row of inventory.rows) {
    if (row.status === 'AVAILABLE') {
      assert.ok(/executed:/.test(row.evidence) || /graph|toolset|node/i.test(row.evidence),
        `${row.id} claims AVAILABLE without a run: ${row.evidence}`);
    }
  }
  // Material instances were never created in this workspace → must not be AVAILABLE.
  assert.notEqual(inventory.rows.find((row) => row.id === 'material-instances').status, 'AVAILABLE');
});

test('with the editor closed the UE-dependent rows say why', () => {
  const inventory = buildInventory({ editorRunning: false });
  const blocked = inventory.rows.filter((row) => row.blockedBy);
  assert.ok(blocked.length >= 6, 'the closed editor must be reported on every unverified UE tool');
  assert.match(blocked[0].blockedBy, /редактор основного проекта не запущен/);
});

test('Texture Graph is not claimed AVAILABLE before its graph is built', () => {
  const inventory = buildInventory({ editorRunning: true });
  const editor = inventory.rows.find((row) => row.id === 'texture-graph-editor');
  assert.notEqual(editor.status, 'AVAILABLE', 'no node type was listed yet, so it cannot be AVAILABLE');
  const toolset = inventory.rows.find((row) => row.id === 'texture-graph-mcp-toolset');
  assert.notEqual(toolset.status, 'AVAILABLE', 'no graph was created yet');
});

test('comparison is INCOMPLETE while any route or the critic is missing', () => {
  const partial = compareRoutes({ metrics: [{ route: 'A-python', texelDensity: 4 }], critic: null });
  assert.equal(partial.status, 'INCOMPLETE');
  assert.ok(partial.missing.includes('B-texture-graph'));
  assert.ok(partial.findings.some((finding) => finding.id === 'critic' && !finding.ok));
});

test('comparison accepts three measured routes with an independent verdict', () => {
  const metrics = [
    { route: 'A-python', texelDensity: 4, repeatVisible: true },
    { route: 'B-texture-graph', texelDensity: 8, repeatVisible: false },
    { route: 'C-geometry-bake', texelDensity: 12, repeatVisible: false },
  ];
  const result = compareRoutes({ metrics, critic: { improvementScore: 6 } });
  assert.equal(result.status, 'COMPARABLE');
  assert.equal(result.criticVerdict, 6);
  assert.ok(result.findings.some((finding) => finding.id === 'repeat:A-python' && !finding.ok));
});

test('missing texel density is a warning, not a silent pass', () => {
  const metrics = [
    { route: 'A-python', texelDensity: 0 },
    { route: 'B-texture-graph', texelDensity: 8 },
    { route: 'C-geometry-bake', texelDensity: 12 },
  ];
  const result = compareRoutes({ metrics, critic: { improvementScore: 4 } });
  assert.ok(result.findings.some((finding) => finding.id === 'texel:A-python'));
});

// ── comparison harness and resume plan (offline, editor-free) ────────────────
import { buildComparison, buildCriticBrief, resumePlan, texelDensity } from './compare.mjs';

test('texel density is derived from map size and UV repeat', () => {
  assert.equal(texelDensity({ mapSizePx: 256, uvRepeatCm: 100 }), 2.56);
  assert.equal(texelDensity({ mapSizePx: 0, uvRepeatCm: 100 }), 0);
});

test('comparison reports only routes with recorded measurements', () => {
  const comparison = buildComparison();
  assert.equal(comparison.status, 'INCOMPLETE');
  const ids = comparison.routes.map((route) => route.route);
  assert.ok(ids.includes('A-python'), 'the old Python route is measured and must be listed');
  assert.ok(comparison.missing.includes('B-texture-graph'));
  assert.ok(comparison.missing.includes('C-geometry-bake'));
});

test('a critic brief without images is refused, not silently accepted', () => {
  const brief = buildCriticBrief({ reference: 'missing-a.png', result: 'missing-b.png' });
  assert.equal(brief.ready, false);
  assert.ok(brief.missing.length >= 2);
});

test('a critic brief for real files asks for crops and a verdict, not acceptance', () => {
  const brief = buildCriticBrief({
    reference: 'LocalArchives/references/vegetation/REF-STONE-01.png',
    result: 'docs/reports/media/dsh_vision_01/step1_stepped_clusters_grey.png',
  });
  assert.equal(brief.ready, true);
  const text = brief.lines.join('\n');
  assert.match(text, /severity/);
  assert.match(text, /Вердикт «принято» не выноси/);
});

test('resume plan lists every mandatory step and the current blocker', () => {
  const plan = resumePlan();
  assert.ok(plan.steps.length >= 6);
  assert.match(plan.blockedNow, /редактор основного проекта не запущен/);
  const ids = plan.steps.map((step) => step.id).join(' ');
  for (const id of ['T01-T03', 'T04-T08', 'T10-T11', 'T13-T17', 'T18', 'T20-T21']) {
    assert.ok(ids.includes(id), `resume plan misses ${id}`);
  }
});
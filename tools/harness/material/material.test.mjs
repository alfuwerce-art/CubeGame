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

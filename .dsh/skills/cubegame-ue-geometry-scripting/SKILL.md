---
name: cubegame-ue-geometry-scripting
description: Program voxel-pixel surface work in Unreal Engine 5.9 with Geometry Script — read a Static Mesh into a Dynamic Mesh, select faces, extrude/inset/bevel, boolean, simplify, bake to a Static Mesh asset. Use when geometry must be produced or changed by code, not by hand in the editor.
---

# CubeGame — Geometry Script 5.9

## Когда применять

Нужно получить или изменить геометрию кодом: оболочка воксельного объёма, локальный рельеф
поверхности, фаски, сколы, упрощение, запекание результата в Static Mesh. Не применять для
скульптинга вручную и для генерации леса/деревьев целиком.

## Проверенные имена UE 5.9 (не 5.0–5.6)

`GeometryScriptLibrary_*` в 5.9 **не существует**. Реальные библиотеки:

| Операция | Класс.метод |
|---|---|
| бокс/сфера/цилиндр | `GeometryScript_Primitives.append_box / append_sphere_lat_long / append_cylinder` |
| выбор всех граней | `GeometryScript_MeshSelection.create_select_all_mesh_selection` |
| выбор по нормали | `...select_mesh_elements_by_normal_angle(mesh, normal, max_angle_deg, type, invert, min_pts)` |
| выбор по материалу | `...select_mesh_elements_by_material_id` |
| инверсия | `...invert_mesh_selection` |
| счётчик выбранного | `...get_mesh_unique_selection_info(selection)` → `(type, count)` |
| inset/outset | `GeometryScript_MeshModeling.apply_mesh_inset_outset_faces(mesh, options, selection)` |
| вытягивание | `...apply_mesh_linear_extrude_faces(mesh, options, selection)` |
| фаска | `...apply_mesh_bevel_selection(mesh, selection, mode, options)` |
| смещение граней | `...apply_mesh_offset_faces` |
| boolean | `GeometryScript_MeshBooleans.apply_mesh_boolean(target, t1, tool, t2, op, options)` |
| self-union | `...apply_mesh_self_union(mesh, options)` |
| удалить скрытые грани | `GeometryScript_MeshRepair.remove_hidden_triangles(mesh, options)` |
| сварка/компакт | `...weld_mesh_edges(mesh, options)`, `...compact_mesh(mesh)` |
| нормали | `GeometryScript_Normals.recompute_normals(mesh, options)` |
| UV | `GeometryScript_UVs.set_mesh_u_vs_from_box_projection(mesh, uv_set, transform, selection)` |
| упрощение | `GeometryScript_MeshSimplification.apply_simplify_to_tolerance(mesh, tolerance, options)` |
| шумовый рельеф | `GeometryScript_MeshDeformers.apply_perlin_noise_to_mesh2(mesh, selection, options)` |
| displacement по текстуре | `...apply_displace_from_texture_map(mesh, texture, selection, options, tessellation, uv_layer)` |
| Static Mesh из меша | `GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, "/Game/...", options)` |
| чтение Static Mesh | `GeometryScript_AssetUtils.copy_mesh_from_static_mesh(asset, mesh, opts, lod)` |
| статистика | `GeometryScript_MeshQueries.get_num_triangle_i_ds / get_vertex_count / get_is_closed_mesh / get_mesh_volume_area` |

Устаревшие имена: `apply_mesh_extrude` → `apply_mesh_extrude_compatibility_5p0`,
`apply_perlin_noise_to_mesh` → `apply_perlin_noise_to_mesh2`.

## Рабочий пример (проверен)

```python
import unreal
P = unreal.GeometryScript_Primitives
Q = unreal.GeometryScript_MeshQueries
mesh = unreal.DynamicMesh()
opts = unreal.GeometryScriptPrimitiveOptions()
P.append_box(mesh, opts, unreal.Transform(), 100.0, 100.0, 100.0, 0, 0, 0,
             unreal.GeometryScriptPrimitiveOriginMode.CENTER, None)
assert Q.get_num_triangle_i_ds(mesh) == 12
asset, outcome = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(
    mesh, "/Game/CubeGame/Tests/Surface/Samples/SM_Probe",
    unreal.GeometryScriptCreateNewStaticMeshAssetOptions(), None)
print(asset.get_path_name(), outcome)
```

Полные рабочие скрипты: `Unreal/CubeGame/Tools/surface/surface_common.py`,
`surface_relief.py`, `bake_t08.py`. Инвентарь API: `docs/agents/experience/surface/geometry_script_api.json`.

## Ограничения, проверенные вызовом

- `append_box(..., steps)` **не** подразделяет грани (12 треугольников при любых steps) —
  для сетки нужен `apply_uniform_remesh` или отдельные квады.
- `unreal.Rotator(a, b, c)` позиционно = `(roll, pitch, yaw)`; надёжнее kwargs.
- `GeometryScriptMeshSelection` возвращается только вместе с мешем: `mesh, sel = f(...)`.
- `bake_texture` с `SAMPLE4`/`RESOLUTION512` вернул 0 текстур; `SAMPLE1`, 256 px, 8 см — работает.
- Временный Dynamic Mesh пишется в ассет только через `create_new_static_mesh_asset_from_mesh`
  (или `copy_mesh_to_static_mesh` для существующего ассета).

## Проверка результата

```
node tools/harness/cg.mjs surface validate --sample foliage   # рельеф и силуэт по треугольникам
node tools/harness/cg.mjs surface perf                        # стоимость методов
```

Меши без треугольников, «рельеф» на неизменной геометрии и схлопнувшийся силуэт валидатор
отклоняет (см. `tools/harness/surface/surface.test.mjs`).

## Ошибки и что делать

| Симптом | Причина | Действие |
|---|---|---|
| `AttributeError: module 'unreal' has no attribute 'GeometryScriptLibrary_*'` | имена 5.0–5.6 | искать в `geometry_script_api.json` |
| результат функции — tuple, а не меш | out-параметры | распаковать `mesh, x = f(...)` |
| `0 textures` после bake | неподдерживаемые настройки сэмплирования | `SAMPLE1`, 256 px, `projection_distance > 0` |
| пустой Static Mesh | не вызван `compact_mesh` после boolean | `weld_mesh_edges` + `compact_mesh` |

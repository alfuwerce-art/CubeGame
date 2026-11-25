---
name: cubegame-ue-asset-optimization
description: Compare and optimise CubeGame surface assets in Unreal Engine 5.9 — measure triangles, vertices, asset bytes, components and instance groups, simplify geometry, decide between stamped geometry, displacement, baked maps and Nanite. Use whenever triangle cost or draw cost of a surface must be justified by measurements.
---

# CubeGame — оптимизация и сравнение стоимости (UE 5.9)

## Что измерять всегда

| Показатель | Как получить |
|---|---|
| треугольники / вершины | `GeometryScript_MeshQueries.get_num_triangle_i_ds`, `get_vertex_count` |
| замкнутость, открытые края, компоненты | `get_is_closed_mesh`, `get_num_open_border_edges`, `get_num_connected_components` |
| площадь, объём | `get_mesh_volume_area` |
| размер ассета на диске | `os.path.getsize(Content/... .uasset)` |
| Static Mesh / Actor / Component на лист | из отчёта генератора: должны быть 0 |
| кадровые времена | `PerfToolset.StatsToolset.GetFrameTimings`, `GetStatCounters("STATGROUP_SceneRendering")` |

## Проверенное сравнение (один и тот же воксельный образ)

| Метод | Треугольники | Вершины | Ассет | Рельеф/1000 tri |
|---|---|---|---|---|
| A геометрия (штампы) | 2159 | 1305 | 101 КБ | 3.87 |
| B displacement | 8918 | 4461 | 542 КБ | 1.07 |
| C геометрия + запечённые карты | 854 | 507 | 42 КБ | 8.59 |
| оптимизация A упрощением | 751 (−65%) | 543 | 53 КБ | — |

Вывод: displacement по текстуре — самый дорогой путь за тот же рельеф; штампы дешевле и
предсказуемее; комбинированный вариант дешевле всех, но мелкий силуэт уходит в карты.

## Пределы, которые нельзя назначать «на глаз»

Окончательный лимит треугольников для игровых деревьев **не установлен**: группы 1/100/500
созданы (`/Game/CubeGame/Tests/Surface/L_SurfaceLab`, 613 акторов), но кадровые времена для групп
не снимались. Пока нет сопоставимых замеров GPU/CPU на игровой камере — лимит не фиксируется.

## Nanite

- `GeometryScriptNaniteOptions` и `enable_nanite` в
  `GeometryScriptCreateNewStaticMeshAssetOptions` доступны, но Nanite-вариант образца **не строился**
  → статус в реестре `PARTIAL`.
- Nanite Displacement / Nanite Foliage / Assemblies: скриптовых символов не обнаружено →
  `UNVERIFIED`. Нельзя делать обязательной зависимостью проекта.
- Обычные LOD и инстансирование (`HierarchicalInstancedStaticMeshComponent`) доступны, но не
  применялись к образцам.

## Процедура оптимизации

1. `apply_simplify_to_tolerance(mesh, tolerance, options)` — сохранять силуэт: проверять
   `large-form` в валидаторе (0.85–1.60 от исходного).
2. `weld_mesh_edges` + `compact_mesh` после boolean/упрощения.
3. Сравнивать не только треугольники, но и КБ ассета и число компонент.
4. Инстансы измерять группами (1/100/500), а не одиночным экземпляром.

## Проверка

```
node tools/harness/cg.mjs surface perf
node tools/harness/cg.mjs surface validate --sample foliage
```
`surface perf` даёт таблицу методов и предупреждение о размере ассета > 300 КБ; `validate`
не даёт «упростить в ничто» — падение силуэта ниже 85% валит проверку.

## Ошибки

| Симптом | Причина | Действие |
|---|---|---|
| после simplify дыры | упрощение снесло тонкие штампы | tolerance ≤ 1.2 см, проверить `openBorderEdges` |
| треугольники не падают | `allow_seam_splits`/UV-швы держат | отключить `allow_seam_splits`, пересобрать UV |
| ассет вырос после «оптимизации» | больше компонент/материалов | `compact_mesh`, объединить материалы |

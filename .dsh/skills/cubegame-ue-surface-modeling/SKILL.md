---
name: cubegame-ue-surface-modeling
description: Detail an existing CubeGame voxel volume in Unreal Engine 5.9 — keep the large form, define exposed faces only, build local ridges, grooves, chips and pads from reusable stamp patterns, and bake the result into one optimised Static Mesh. Use for "добавь объём/рельеф на поверхность", bark, stone, moss and leaf relief.
---

# CubeGame — локальный рельеф поверхности (UE 5.9)

## Когда применять

Крупная воксельная форма уже есть и её нельзя менять; нужно добавить читаемый рельеф
поверхности и не превратить модель в шум. Это инструмент **детализации готового ассета**, а не
генератор деревьев.

## Правило CubeGame

Воксельность задаёт **геометрия**, а не пиксели на текстуре. Порядок:
крупная форма → средний геометрический рельеф → мелкая фактура материалом.
Крупный блок остаётся основой; листва — поверхность на его внешних гранях, не миллион
отдельных листьев, не Actor/Component/Asset на лист.

## Проверенный модуль

`Unreal/CubeGame/Tools/surface/surface_relief.py`:

```python
import surface_relief as sr, surface_common as sc
cells = [(0,0,0),(1,0,0),(0,1,0),(1,1,0),(0,0,1)]      # воксельная крона
base  = sr.voxel_shell(cells, 100.0)                    # self_union + remove_hidden
faces = sr.exposed_faces(cells, 100.0)                  # только внешние грани (аналитически)
mesh  = sr.voxel_shell(cells, 100.0)
sr.leaf_groups(mesh, faces, sr.PRESETS["foliage"])      # штампы: выступы и врезы
sr.finalize(mesh, asset_path="/Game/CubeGame/Tests/Surface/Samples/SM_Foliage")
```

Что делает каждый шаг:

| Шаг | Техника | Почему так |
|---|---|---|
| `voxel_shell` | `append_box` на ячейку → `apply_mesh_self_union` → `remove_hidden_triangles` → `weld_mesh_edges` + `compact_mesh` | внутренние грани вокселей удаляются до рельефа |
| `exposed_faces` | анализ занятости соседних ячеек | невидимые поверхности не детализируются вообще |
| `leaf_groups` | `stamp_into_face`: бокс вдоль нормали, поворот вокруг нормали, слой 2-го лепестка | переиспользуемые шаблоны, а не случайные кубы |
| врезы | `cut=True` → boolean subtract | углубление это вырез, а не спрятанный бокс |
| `finalize` | `recompute_normals` + `set_mesh_u_vs_from_box_projection` + сохранение | один Static Mesh, UV для материалов |

Пресеты (масштаб в см, блок = 100): `foliage`, `bark`, `stone`, `moss`
(`group_size`, `relief_depth`, `groups_per_face`, `ridge_depth`, `bevel`, `pad_radius`).

## Проверенный результат (образцы в `/Game/CubeGame/Tests/Surface/Samples/`)

| Образец | треугольники | рельеф | примечание |
|---|---|---|---|
| `SM_SurfaceFoliage_Base` | 40 | — | крупная форма, внутренние грани убраны |
| `SM_SurfaceFoliage_A` | 2159 | выступ 8.35 см, 19.5% вершин | 164 группы, ~13 треугольников на группу |
| `SM_SurfaceBark_A` | 942 | выступ 4.95 см, 40% | 4 сегмента ствола, борозды + трещины |
| `SM_SurfaceStone_A` | 646 | 0 см выступа, 102 нормали | фаска 6 см + 4 скола boolean |
| `SM_SurfaceMoss_A` | 540 | выступ 8.27 см, 34% | подушки на верхней грани, слот материала 1 |

## Сравнение методов (измерено, `cg surface perf`)

- **A геометрия**: 2159 треугольников, 3.87 см рельефа на 1000 треугольников, 101 КБ.
- **B displacement**: 8918 треугольников, 1.07 на 1000, 542 КБ — дороже в 4 раза за тот же образ.
- **C комбинированный**: 854 треугольника, 8.59 на 1000, 42 КБ — самый дешёвый, но мелкий
  силуэт листа несёт текстура.

## Ограничения

- Тонкие штампы читаются как «щепки»: толщина ≥ 1/4 размера группы, глубина вреза ≤ 6 см.
- Boolean-врезов держать ≤ 10–15% от числа штампов: каждый режет весь меш.
- `remove_hidden` на штампованной листве оставляет открытые края (openBorderEdges > 0) —
  для закрытых оболочек вызывать `finalize(drop_hidden=False)`.
- Повторять один и тот же рисунок на каждой грани запрещено: менять seed и масштаб.

## Проверка

```
node tools/harness/cg.mjs surface validate --sample foliage
node tools/harness/cg.mjs surface validate --sample bark
node tools/harness/cg.mjs surface gate --sample foliage
```

Валидатор считает выступ/врез по треугольникам, рост треугольников и сохранность силуэта
(0.85–1.60 от исходного). Однотонный серый материал в ревью — обязателен: рельеф должен быть виден
без normal map.

---
name: cubegame-ue-material-authoring
description: Author and verify CubeGame surface materials in Unreal Engine 5.9 — connect base colour, normal and roughness, set colour space, compression, filter and mip rules per map type, compile and read the result back. Use when a material is created, replaced or suspected of hiding a geometry problem.
---

# CubeGame — материалы и карты поверхности (UE 5.9)

## Железное правило

Материал не создаёт объём. Если рельеф пропадает при однотонном материале — проблема в геометрии,
а не в normal map. Увеличение контраста и силы normal map запрещено как способ «починить» форму.

## Проверенный порядок

```python
MEL = unreal.MaterialEditingLibrary
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "M_SurfaceBark", "/Game/CubeGame/Tests/Surface/Materials",
    unreal.Material, unreal.MaterialFactoryNew())
tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -400, 100)
tex.set_editor_property("texture", unreal.EditorAssetLibrary.load_asset("/Game/.../T_SurfaceBark_N"))
tex.set_editor_property("parameter_name", "Normal")
MEL.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_NORMAL)
MEL.layout_material_expressions(mat); MEL.recompile_material(mat)
node = MEL.get_material_property_input_node(mat, unreal.MaterialProperty.MP_NORMAL)   # проверка
```

Проверка подключения — только чтением: `get_material_property_input_node`,
`get_material_property_input_node_output_name`, `get_statistics`, `get_used_textures`.
`get_inputs_for_material_expression(material, property)` **не работает** — ждёт выражение, не свойство.

## Настройки карт (проверено на 16 текстурах)

| Карта | sRGB | Сжатие | Фильтр | Мипы |
|---|---|---|---|---|
| Base Color | **true** | `TC_DEFAULT` | `TF_BILINEAR` | `TMGS_SIMPLE_AVERAGE` |
| Normal | false | `TC_NORMALMAP` | `TF_BILINEAR` | `TMGS_SIMPLE_AVERAGE` |
| Height | false | `TC_GRAYSCALE` | `TF_BILINEAR` | `TMGS_SIMPLE_AVERAGE` |
| Roughness | false | `TC_GRAYSCALE` | `TF_BILINEAR` | `TMGS_SIMPLE_AVERAGE` |

`TF_NEAREST` не применять автоматически: он допустим для height/mask, но для base colour и
normal нужен билинейный фильтр, иначе на игровой дистанции появляется мерцание и «сетка».

## Запрещено

- Извлекать карту высоты из яркости освещённой картинки.
- Использовать вырезки референса как готовый материал.
- Считать количество карт критерием качества.
- Подключать height в normal «на глаз» — normal либо построена из высоты корректно, либо запечена.

## Проверенные результаты

`M_SurfaceFoliage`, `M_SurfaceBark`, `M_SurfaceStone`, `M_SurfaceMoss`: 3 выражения, 3 текстуры,
203 пиксельных инструкции, 4 сэмплера. `M_SurfaceGray` — однотонный (2 выражения, 0 текстур),
используется для теста объёма.

Материал мха применяется вторым слотом: `SM_SurfaceMoss_A` → `[M_SurfaceStone, M_SurfaceMoss]`,
геометрия несёт `materialIds = [0, 1]` — граница слоя реальная, не нарисованная.

## Плотность текселей и повторяемость (MATERIAL-01)

- Плотность считать, а не оценивать: `texelDensity = mapSizePx / uvRepeatCm`.
  Пример: 256 px на повтор 100 см = **2.56 px/см** — крупный повтор на грани вокселя виден.
- Проверка повторяемости: сравнить два кропа одной карты из разных участков; если рисунок
  совпадает по структуре — нужен разлом масштаба (второй UV-слой или вариативность через параметр).
- Material Instance должен нести параметры: палитра, масштаб фактуры, сила мелкого рельефа,
  шероховатость, вариативность, плотность деталей. Один мастер-материал на тип поверхности,
  не отдельный шейдер на каждое дерево.
- Material Function — для переиспользуемых узлов: масштабирование UV, вариативность тона,
  смешивание двух фактур по маске, нормали из карты высоты.

## Проверка

```
node tools/harness/cg.mjs surface material
```
Проверяет sRGB, сжатие, фильтр, мипы для каждой карты и подключение входов у каждого материала;
негативные контроли (BC без sRGB, N с `TC_DEFAULT`, отключённый Base Color) валят проверку.

## Ошибки

| Симптом | Причина | Действие |
|---|---|---|
| материал серый/чёрный | выражение не подключено | `get_material_property_input_node` → None |
| нормали «плоские» | текстура `sRGB=true` или `TC_DEFAULT` | выставить как в таблице |
| шум при движении | `TF_NEAREST` или нет мипов | `TF_BILINEAR` + `TMGS_SIMPLE_AVERAGE` |
| `Failed to convert parameter` | передали свойство вместо выражения | читать через `get_material_property_input_node` |

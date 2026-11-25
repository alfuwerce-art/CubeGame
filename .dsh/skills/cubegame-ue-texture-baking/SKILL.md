---
name: cubegame-ue-texture-baking
description: Bake high-poly CubeGame surface detail into texture maps in Unreal Engine 5.9 with Geometry Script bake — normal, height, ambient occlusion and curvature from a detailed source mesh onto an optimised target, with the verified settings and their failure modes. Use when detail must move from geometry into maps.
---

# CubeGame — запекание деталей в текстуры (UE 5.9)

## Когда применять

Есть детализированный контрольный участок и его оптимизированная версия; часть деталей можно
перенести в карты. Нельзя запекать то, что определяет силуэт или пространственное перекрытие —
это остаётся геометрией (края листьев, сколы на силуэте, торчащие выступы).

## Порядок (проверен)

1. Детализированный источник: `SM_SurfaceFoliage_A` (2159 треугольников).
2. Оптимизированная цель: `apply_simplify_to_tolerance(mesh, 1.2, options)` → 751 треугольник (−65%).
3. `bake_texture` на пару «цель/источник» с UV-каналом 0.
4. Сохранение карт: `GeometryScript_NewAssetUtils.create_new_texture2d_asset(texture, "/Game/...", options)`.
5. Сравнение: треугольники, площадь, объём, силуэт до/после.

## Рабочий код

```python
Bake = unreal.GeometryScript_Bake
opts = unreal.GeometryScriptBakeTextureOptions()
opts.resolution = unreal.GeometryScriptBakeResolution.RESOLUTION256
opts.samples_per_pixel = unreal.GeometryScriptBakeSamplesPerPixel.SAMPLE1
opts.gutter_size = 2
opts.projection_distance = 8.0
types = [Bake.make_bake_type_tangent_normal(), Bake.make_bake_type_height(),
         Bake.make_bake_type_ambient_occlusion(), Bake.make_bake_type_curvature()]
textures = Bake.bake_texture(target_mesh, unreal.Transform(),
                             unreal.GeometryScriptBakeTargetMeshOptions(),
                             source_mesh, unreal.Transform(),
                             unreal.GeometryScriptBakeSourceMeshOptions(),
                             types, opts, None)
```

Полный скрипт: `Unreal/CubeGame/Tools/surface/bake_t08.py`; проба настроек:
`bake_probe.py`; результат: `docs/agents/experience/surface/t08_bake.json`.

## Проверенный результат

4 карты 256×256: Normal 37 КБ, Height 21 КБ, AO 61 КБ, Curvature 12 КБ; оптимизация −65.2%
треугольников без изменения габаритов (216.58 × 216.03 × 208.29 см до и после).

## Ограничения (проверено вызовом)

| Симптом | Причина | Действие |
|---|---|---|
| `bake_texture` вернул 0 текстур | `SAMPLE4` или `RESOLUTION512` + явная битность | `SAMPLE1`, 256 px, `projection_distance > 0` |
| 0 текстур на «свежем» меше в памяти | меш не прошёл через сохранённый ассет | перечитать обе меши из ассетов (`copy_mesh_from_static_mesh`) перед бейком |
| карта пустая по краям | нет гуттера | `gutter_size = 2` |

## Что остаётся геометрией

- Выступы на силуэте (листовые группы, сколы) — иначе силуэт «схлопнется» при взгляде сбоку.
- Перекрытия слоёв (мох над камнем) — это пространство, а не карта.
- Всё, что даёт > 3 см выступа, проверено валидатором рельефа.

## Проверка

```
node tools/harness/cg.mjs surface perf     # цена методов A/B/C
node tools/harness/cg.mjs surface material # sRGB/сжатие/фильтр/мипы у запечённых карт
```

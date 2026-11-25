# UE 5.9 — проверенные методы работы с поверхностями (CubeGame)

**Источник:** задача CUBEGAME-DSH-HARDENING-02, сессия 25.11.2026, редактор UE
`5.9.0-60738873+++UE5+Release-5.9`, проект `D:\Projects\CubeGame\Unreal\CubeGame`.
**Правило записи:** в таблицы попадает только то, что выполнено вызовом. Всё, что существует,
но не выполнено, помечено `PARTIAL`; всё, чего в сборке нет — `MISSING`; что нельзя было
установить — `UNVERIFIED` (см. `node tools/harness/cg.mjs surface registry`).

## 1. Имена API, которые изменились в 5.9

| Было (5.0–5.6, документация) | В 5.9 фактически | Доказательство |
|---|---|---|
| `unreal.GeometryScriptLibrary_MeshPrimitiveFunctions` и остальные `GeometryScriptLibrary_*` | нет таких символов; есть `GeometryScript_Primitives`, `_MeshEdits`, `_MeshModeling`, `_MeshSelection`, `_MeshDeformers`, `_MeshBooleans`, `_MeshRepair`, `_Materials`, `_Normals`, `_UVs`, `_MeshSimplification`, `_MeshQueries`, `_Bake`, `_AssetUtils`, `_NewAssetUtils` | `docs/agents/experience/surface/tool_capabilities.json` (280 классов `GeometryScript*`) |
| `apply_mesh_extrude` | устарел → `apply_mesh_extrude_compatibility_5p0`; рабочий путь — `apply_mesh_linear_extrude_faces` | `api_details.json` |
| `apply_perlin_noise_to_mesh` | устарел → `apply_perlin_noise_to_mesh2` | `api_details.json` |
| `unreal.Rotator(pitch, yaw, roll)` позиционно | позиционно `(roll, pitch, yaw)`; kwargs `pitch=/yaw=/roll=` работают | прямой замер `readback` |

## 2. Локальный рельеф поверхности

| Назначение | Метод | Проверено |
|---|---|---|
| оболочка воксельного объёма | `append_box` на ячейку → `apply_mesh_self_union` → `remove_hidden_triangles` → `weld_mesh_edges` + `compact_mesh` | 5 ячеек → 40 треугольников вместо 60 (внутренние грани удалены) |
| только внешние грани | аналитика занятости соседних ячеек (`exposed_faces`) | 20 граней у образца кроны; невидимые поверхности не детализируются |
| выступ | бокс вдоль нормали грани, `lift > 0` | выступ до 8.35 см на листве, 4.95 см на коре, 8.27 см на мхе |
| углубление | boolean subtract бокса (`cut=True`) | 15% групп листвы, трещины коры |
| фаска крупных сегментов | `apply_mesh_bevel_selection(mesh, all, ALL_POLYGROUP_EDGES, opts)` | камень: 12 → 646 треугольников, 102 различные нормали |
| сколы | `apply_mesh_boolean(..., SUBTRACT, ...)` по 4 углам | камень: объём уменьшился, силуэт почти сохранён (0.29%) |
| UV | `set_mesh_u_vs_from_box_projection(mesh, 0, transform(scale=100))` | 1 UV-набор у всех образцов |

## 3. Три метода листвы — измеренная стоимость

| Метод | Треугольники | Вершины | Ассет | Выступ | Рельеф/1000 tri |
|---|---|---|---|---|---|
| A — штампы геометрии | 2159 | 1305 | 101 КБ | 8.35 см | 3.87 |
| B — adaptive tessellation + `apply_displace_from_texture_map` | 8918 | 4461 | 542 КБ | 9.55 см | 1.07 |
| C — крупные штампы + запечённые карты | 854 | 507 | 42 КБ | 7.34 см | 8.59 |

Вывод: displacement по карте высоты дороже в 4 раза при том же образе; штампы предсказуемы;
C дешевле всех, но мелкий силуэт листа уходит в текстуру.

## 4. Карты и материалы

| Что | Настройка (проверено на 16 картах) |
|---|---|
| Base Color | `srgb = true`, `TC_DEFAULT`, `TF_BILINEAR`, `TMGS_SIMPLE_AVERAGE` |
| Normal | `srgb = false`, `TC_NORMALMAP`, `TF_BILINEAR` |
| Height / Roughness | `srgb = false`, `TC_GRAYSCALE`, `TF_BILINEAR` |
| Материал | 3 выражения (BC/N/R), 203 пиксельных инструкции, 4 сэмплера; подключение проверяется `get_material_property_input_node` |
| Слоты | мох: `[M_SurfaceStone, M_SurfaceMoss]`, геометрия `materialIds = [0,1]` |

Запрещено: `get_inputs_for_material_expression(material, property)` — функция ждёт выражение,
не свойство (проверено ошибкой конвертации).

## 5. Запекание

`GeometryScript_Bake.bake_texture` → 4 карты (Normal, Height, AO, Curvature), 256×256,
источник 2159 → цель 751 треугольник (−65.2%).

Режимы отказа, проверенные вызовом:

| Настройка | Результат |
|---|---|
| `SAMPLE4` + `RESOLUTION512` + явная битность | 0 текстур |
| меш, не прошедший через сохранённый ассет | 0 текстур |
| `SAMPLE1`, 256 px, `projection_distance = 8` | 4 текстуры |
| `SAMPLE1`, 256 px, 0 см | 1 текстура (работает) |

## 6. Изолированная сцена и съёмка

| Что | Факт |
|---|---|
| уровень | `L_SurfaceLab` создан через `LevelEditorSubsystem.new_level`; игровая карта не тронута |
| свет | в лаборатории 1 directional + 1 sky light + `SkyAtmosphere`; в игре свет не менялся |
| экспозиция | уровень авто-экспозиции ломал кадры; ручная (`AEM_MANUAL`, bias 8–12) тоже; итог — кадры сняты через Static Mesh Editor |
| рабочий путь съёмки | `OpenEditorForAsset` → `ListEditorViewports` → `CaptureEditorViewport(viewportId, bShowUI=false)` |
| неработающий путь | `SceneCaptureToolset.Capture` (offscreen) отдавал чёрный кадр с одинаковым sha256 на разные режимы; `SceneCapture2D`+`RenderTarget` — тоже |
| отсутствующий API | `unreal.ShowFlagsSetting` (для Unlit/Wireframe из скрипта) |

## 7. Инструменты: статус по факту

См. `node tools/harness/cg.mjs surface registry`. Кратко:

- **AVAILABLE** (символ есть и выполнен): Geometry Script, Dynamic Mesh, Mesh Modeling Tools,
  Material Editor, Texture Baking, Python Editor Script, MCP-управление редактором.
- **PARTIAL** (есть, не выполнялось): Modeling Tools Editor Mode (UI), Material Instances,
  UV Editor, Texture Graph, PCG, Nanite.
- **MISSING**: Procedural Vegetation Editor (нет модулей `_unreal_proceduralvegetation*`).
- **UNVERIFIED**: Nanite Displacement, Nanite Foliage/Assemblies, редакторские C++ API
  (C++ не компилировался).

## 8. Ограничения, которые нельзя обойти текущими средствами

1. Визуальная оценка агента качественная: изображения читаются, но нет метрик и сравнения с
   референсом; приёмку делает владелец.
2. Кадровые времена GPU/CPU для групп 1/100/500 не снимались — лимит полигонов не назначен.
3. `Capture` из уровня и `SceneCapture2D` не дают стабильного кадра в этой сессии.
4. Защитный слой HARDENING-01 в текущей живой сессии не перехватывает вызовы (проверено
   записью в защищённый путь и отсутствием записей `allow` в журнале); механизм проходит
   15/15 в `guard-activation-probe.mjs`, активация требует перезапуска Harness.

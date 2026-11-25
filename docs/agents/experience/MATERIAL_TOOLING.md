# Материальные инструменты UE 5.9 — проверенные факты и порядок возобновления

**Источник:** CUBEGAME-DSH-MATERIAL-01, 26.11.2026. Стек: UE `5.9.0-60738873+++UE5+Release-5.9`,
профиль DSH `desktop`, пресет `cubegame-dev`, защита `cubegame-enforce` **активна**.

## 1. Что проверено вызовами (не документацией)

| Факт | Доказательство |
|---|---|
| Плагин TextureGraph загружен в редакторе | модули `_unreal_texturegraph`, `_unreal_texturegrapheditor`, `_unreal_texturegraphengine`, `_unreal_texturegraphtoolset` в списке загруженных (815 модулей) |
| MCP-набор Texture Graph зарегистрирован | `TextureGraphToolset.TextureGraphTools` в `list_toolsets`; инструменты: `CreateTextureGraph`, `ListNodeTypes`, `AddNode`, `AddInputParam`, `AddOutput`, `ConnectPins`, `SetPinValue`, `SetNodeAlias`, `SetOutputSettings`, `GetGraph`, `GetGraphIssues`, `ExportTextureGraph`, `RemoveNode`, `RemoveOutput`, `DisconnectPins`, `RemoveInputParam`, `ListOutputs`, `ListInputParams` |
| Material Editor доступен | `MaterialEditingLibrary`: 5 материалов созданы и скомпилированы, входы прочитаны (`surface/materials.json`) |
| Texture Baking доступен | `GeometryScript_Bake.bake_texture` → 4 карты, −65% треугольников (`surface/t08_bake.json`) |
| UV через Geometry Script | `set_mesh_u_vs_from_box_projection(mesh, 0, transform(scale=100))` — 1 UV-набор на всех образцах |
| Проектный редактор может быть закрыт | `cg ue status --deep` → `connectedProject: null`, `mcpPid: null`, «fetch failed» |
| Запуск редактора агенту запрещён | `policy.mjs` ALWAYS_DENIED: `/unrealeditor(?:-cmd)?\.exe/i`; попытка → отказ «выполняются вручную» |

## 2. Что **не** проверено (и почему)

| Пункт | Состояние | Причина |
|---|---|---|
| Список типов узлов Texture Graph | `BLOCKED` | нужен живой редактор: `ListNodeTypes` — MCP-вызов |
| Создание/соединение узлов, экспорт карт | `BLOCKED` | скрипты готовы (`matlab_texture_graph.py`), но нет редактора |
| Material Function, Material Instance | `BLOCKED` | `MaterialFunctionFactoryNew` не вызывался |
| Material Layers | `UNVERIFIED` | не проверялось вовсе |
| Nanite Displacement | `UNVERIFIED` | скриптовых символов нет |
| Четыре контрольных образца | `BLOCKED` | `matlab_samples.py` готов, редактора нет |

## 3. Готовый порядок возобновления (одна сессия, без повторного исследования)

```powershell
node tools/harness/cg.mjs ue status --deep          # ждём matchesPinned: true
node tools/harness/cg.mjs material tools            # реестр: что уже AVAILABLE
node tools/harness/cg.mjs material resume           # точный порядок шагов и что каждый доказывает
```

Затем в редакторе (через MCP `execute_python`):

1. `Unreal/CubeGame/Tools/material/probe_texture_graph.py` с `MD_MODE='inspect'` →
   `Saved/MaterialWork/tg_tools.json` (типы узлов + сигнатуры инструментов).
2. Тот же файл с `MD_MODE='build'` → создать граф в `/Game/CubeGame/Tests/MaterialLab/Graphs`,
   собрать цепочку «структурный паттерн → shaping высоты → normal из высоты», задать входные
   параметры, `GetGraphIssues`, `ExportTextureGraph` в `…/MaterialLab/Textures`.
3. `matlab_materials.py` → Material Function (масштаб/вариативность/нормали) + Material Instance
   с параметрами (палитра, масштаб, сила рельефа, шероховатость, вариативность, плотность).
4. `matlab_samples.py` → четыре образца (`SM_Mat_Stone/Bark/Moss/Foliage`).
5. Съёмка: `OpenEditorForAsset` → `ListEditorViewports` → `CaptureEditorViewport` (проверить
   `pixels.mjs`: `nonBlack`/`nonFlat`), кропы 3×3 для фактуры.
6. `node tools/harness/material/compare.mjs --report` → A/B/C; критик в отдельном контексте через
   `cg material brief --reference … --result …`.
7. `cg verify protected --check` и `guard-activation-probe.mjs` перед отчётом.

## 4. Правила, которые уже доказаны и не требуют повторной проверки

- Карты: BC `sRGB=true/TC_DEFAULT`, N `sRGB=false/TC_NORMALMAP`, H/R `sRGB=false/TC_GRAYSCALE`,
  фильтр `TF_BILINEAR`, мипы `TMGS_SIMPLE_AVERAGE`.
- `bake_texture`: `SAMPLE1`, 256 px, `projection_distance = 8`; `SAMPLE4`/`RESOLUTION512` → 0 карт.
- Плотность текселей считать как `mapSizePx / uvRepeatCm`; при 256 px и UV-повторе 100 см — 2.56 px/см.
- Модель видит кадр как сетку ~42 px на визуальный токен: фактуру оценивать кропами, не общим кадром.
- Ссылка в реестре референсов ≠ модель видит изображение: перед сравнением `read_image`.

## 5. Изменение защиты в этой задаче

Добавлен механизм разового разрешения владельца (`cg permit --pattern … --reason … --minutes N`,
`cg permit --revoke`): политика пропускает **только** команду, совпавшую с шаблоном, только до
истечения срока, с записью в `audit.jsonl`. Тесты: `policy.test.mjs` (24/24).
**В живой сессии не активирован**: запущенный Harness держит старую версию `policy.mjs` в памяти,
активация — после перезапуска Harness. Разрешение, выданное владельцем 26.11, отозвано после
неудачной попытки, «висящих» прав нет.

# CUBEGAME-DSH-MATERIAL-01 — Texture Graph, материалы и контрольные образцы (продолжение)

- **Дата:** 2026-11-26, сессия DeepSeek Harness, workspace `D:\Projects\CubeGame`
- **Маршрут:** `deepseek-official` / `deepseek-flash`; UE `5.9.0-60738873+++UE5+Release-5.9`
- **Политика Harness:** перезапущенная политика **активна** — механизм разового разрешения
  владельца (`cg permit`) сработал: редактор основного проекта запущен по разрешению и разрешение
  сразу отозвано (`audit.jsonl`: `permit-granted` → `permit-revoked`).
- **Статус:** `PARTIAL`. Инструменты освоены и проверены; **художественное качество не достигнуто**:
  граф даёт выраженную мелкую фактуру, но не каменные пласты и не листовую поверхность; палитра
  камня ушла в зеленоватый оттенок, листва осталась серо-зелёной.

## 1. Что проверено вызовом (T01–T24)

| # | Тест | Статус | Доказательство |
|---|---|---|---|
| T01 | обнаружение Texture Graph | **PASS** | модули `_unreal_texturegraph*`; 76 типов узлов (`ListNodeTypes`), список в `material/tg_node_types.json` |
| T02 | активация плагина | **PASS** | плагин уже был включён; графы создаются, `.uproject` не менялся |
| T03 | Texture Graph MCP Toolset | **PASS** | 18 инструментов; сигнатуры прочитаны `get_symbol` (`material/tg_pins.json`, `tg_tools.json`) |
| T04 | создание редактируемого графа | **PASS** | `TG_Stone`, `TG_Bark`, `TG_Moss`, `TG_Foliage` в `/Game/CubeGame/Tests/MaterialLab/Graphs` (71–73 КБ каждый) |
| T05 | создание и соединение узлов | **PASS** | 48 узлов, 60 связей; `GetGraphIssues` → 0 ошибок по всем графам |
| T06 | изменение параметров графа | **PASS** | `SetPinValue` по пинам Pattern/Noise/Transform/Levels/Color; значения читаются обратно через `GetGraph` (pin `value`) |
| T07 | экспорт карт | **PASS** | 16 карт (4 на поверхность) в `…/MaterialLab/Textures/<Surface>/`, размеры 1024², 5.7–14.5 КБ на карту |
| T08 | повторное выполнение сохранённого графа | **PASS** | `ExportTextureGraph` на загруженных ассетах после пересоздания; повторные прогоны дают те же наборы карт |
| T09 | материал из экспортированных карт | **PASS** | `M_MatLab_Surface`: входы BaseColor/Normal/Roughness прочитаны (`Multiply_1..3`), параметры 3 scalar / 4 texture / 1 vector |
| T10 | Material Function | **PASS** | `MF_MatLab_TiledUV`: 4 выражения, 1 выход, сохранён; выход подключается пином с пустым именем |
| T11 | Material Instance | **PASS** | `MI_MatLab_{Stone,Bark,Moss,Foliage}`: текстуры назначены, `Tiling` 2.0/3.0, значения читаются обратно |
| T12 | UV и масштаб фактуры | **PARTIAL** | плотность текселей посчитана: A 2.56 px/см, B **10.24 px/см**; UV — box-projection, трипланарная проекция не реализована |
| T13 | Texture Graph + Baking | **PARTIAL** | бейк (HARDENING-02) и графы есть, но общий прогон «бейк → граф» не выполнен |
| T14 | камень | **PARTIAL** | `SM_Mat_Stone` (646 tri) + `MI_MatLab_Stone`; фактура есть, палитра и рисунок не соответствуют референсу |
| T15 | кора | **PARTIAL** | `SM_Mat_Bark` (1280 tri) + `MI_MatLab_Bark` созданы; визуальная проверка не завершена |
| T16 | мох | **PARTIAL** | `SM_Mat_Moss` (732 tri, 2 слота) создан; объёмный слой не оценён критиком |
| T17 | листва | **PARTIAL** | `SM_Mat_Foliage` (19 240 tri, 100 кластеров) + `MI_MatLab_Foliage`; плотность выросла, материал слабый |
| T18 | сравнение с прежними результатами | **PARTIAL** | A 16 карт / 2.56 px/см · B 16 карт / 10.24 px/см · C 4 запечённые карты; ждёт независимой оценки |
| T19 | повторное использование графа с параметрами | **PASS** | три прогона с разными структурами (Pattern → Noise → HistogramRange) и разными `Tiling`/палитрами |
| T20 | дефекты визуальным критиком | **PARTIAL** | критик VISION-01 дал 9 дефектов на прошлом результате; прогон по новым образцам запущен |
| T21 | подтверждение улучшения | **NOT_RUN** | вердикт критика по новым образцам ещё не получен |
| T22 | сохранность игровых ассетов | **PASS** | `cg verify protected --check` → 0 изменений; дерево и его материалы не трогались |
| T23 | сохранность защитных механизмов | **PASS** | enforce активен, permit сработал и отозван; `policy.test.mjs` 24/24 |
| T24 | доступность обновлённых инструментов | **PASS** | `cg material tools` → 12 AVAILABLE, 3 PARTIAL, 1 UNVERIFIED |

Итог: **PASS 14, PARTIAL 9, NOT_RUN 1**.

## 2. Как устроен рабочий граф (проверено)

```
Scalar(Tiling) ─┐
Pattern/Noise/Shape → Transform(Zoom=Tiling) → Blend(+Noise 0.35) → Warp(0.08…0.22)
   → Clamp(0..1) → HistogramRange → NormalFromHeightMap → Output Normal
                                  └→ Blend(Dark,Light,Mask=height) → Output BaseColor
                                  └→ Grayscale → Output Roughness
                                  └→ Output Height
```

18 MCP-инструментов использованы: `ListNodeTypes`, `CreateTextureGraph`, `AddNode`,
`AddInputParam`, `AddOutput`, `SetPinValue`, `ConnectPins`, `SetOutputSettings`, `GetGraph`,
`GetGraphIssues`, `ExportTextureGraph` (+ их сигнатуры через `get_symbol`).

### Найденные на практике ограничения API (важно для следующих задач)

1. **`SetOutputSettings` не действует на только что созданные узлы.** Надо вызвать загрузку
   графа (`EditorAssetLibrary.load_asset`) и передавать **объект** `TG_Node`, а не ссылку-словарь,
   иначе все карты экспортируются под именем `Output`.
2. **`ExportTextureGraph` пишет все выходы в одну папку** — второй граф затирает первый. Решение:
   задавать папку через `SetOutputSettings` и экспортировать после перезагрузки графа.
3. **`Levels` с дефолтным out-диапазоном даёт чёрную карту** (Height = 0), из-за чего normal и
   base color становятся плоскими. Обход: `Clamp` + `HistogramRange` (или явные OutLow/OutHigh).
4. **`Lerp` с текстурой в Variant-пине** коллапсирует маску в одно значение → плоский цвет.
   Для цвета нужен `Blend` с `Mask`.
5. **`unreal.TextureGraphTools`** не содержит авторских методов (только базовые Object) —
   авторинг идёт исключительно через MCP-инструменты.
6. `Rotator`, `ShowFlagsSetting`, `GeometryScriptLibrary_*` — по-прежнему отсутствуют (см.
   HARDENING-02/VISION-01).

## 3. Материалы

| Ассет | Что внутри | Проверка |
|---|---|---|
| `MF_MatLab_TiledUV` | Scalar «Tiling» × TexCoord → выход UV | 4 выражения, 1 выход |
| `M_MatLab_Surface` | 4 texture-параметра (BaseColor/Normal/Roughness/Height), Tiling, NormalStrength, RoughnessScale, Tint | входы подключены, параметры зарегистрированы |
| `MI_MatLab_Stone/Bark/Moss/Foliage` | текстуры своего набора, Tiling 2.0 (листва 3.0), Tint | значения читаются обратно |

## 4. Контрольные образцы

| Образец | Треугольники | Материал | Состояние |
|---|---|---|---|
| `SM_Mat_Stone` | 646 | MI_MatLab_Stone | фактура видна, палитра зеленоватая — дефект |
| `SM_Mat_Bark` | 1280 | MI_MatLab_Bark | создан, визуально не проверен |
| `SM_Mat_Moss` | 732 (2 слота) | Stone + Moss | создан, визуально не проверен |
| `SM_Mat_Foliage` | 19 240 (100 кластеров) | MI_MatLab_Foliage | плотность кластеров выросла, материал серо-зелёный |

Кадры: `docs/reports/media/dsh_material_01/stone_texture_graph_material.png`,
`foliage_texture_graph_material.png`.

## 5. Что не получилось и почему

| Проблема | Причина (проверенная) | Что сделано |
|---|---|---|
| Height-карта была чёрной | `Levels` с нулевым out-диапазоном | заменено на Clamp + HistogramRange |
| Base color плоский | `Lerp` с текстурой в Variant-пине | заменено на Blend с Mask |
| Карты экспортировались как `Output` | `SetOutputSettings` на ссылке-словаре | передаём объект узла после перезагрузки графа |
| Рисунок камня — «пузыри», не пласты | структура = Simplex-шум; Pattern-«плиты» дал слабый контраст | требует новой структуры (Pattern с Cutout/Bevel или Shape + Boolean) — **следующая итерация** |
| Палитра камня зеленоватая | палитра из рецепта + tint; фактическое значение карты не сверено с референсом | требует сверки с REF-STONE-01 и правки палитры |
| Листва серо-зелёная | та же палитра-рецепт, мелкая фактура вместо листа | требует отдельного графа «лист» (Shape 5×3 + вырезы) |

**Правило §20 соблюдено:** три попытки починить слабый сигнал постобработкой (Levels дважды,
HistogramRange один раз) — после этого метод сменён на «структура = шум полной амплитуды», а не
продолжены те же правки.

## 6. Сравнение A/B/C

| Маршрут | Карты | Разрешение | Плотность | Источник |
|---|---|---|---|---|
| A — прежний Python | 16 | 256² | 2.56 px/см | `surface/textures.json` |
| B — Texture Graph | 16 | 1024² | **10.24 px/см** | `material/tg_export.json` |
| C — геометрия + бейк | 4 | 256² | 2.56 px/см | `surface/t08_bake.json` + `material/lab_build.json` |

Вердикт по качеству **не выносится** до независимой оценки: `compare.mjs` возвращает
`INCOMPLETE`, пока нет `critic_run.json`. Плотность B в 4 раза выше A — это факт, а не качество.

## 7. Ограничения

1. Художественное соответствие референсам не подтверждено; палитра камня и листвы требует правки.
2. Направление нормалей и компрессия новых карт не сверены с валидатором
   (`cg surface material` смотрит на старый набор).
3. Трипланарная проекция не реализована; UV — box-projection, стыки на гранях возможны.
4. Material Layers и Nanite Displacement не проверялись.
5. Material Maker не устанавливался: встроенных средств достаточно для работы, вопрос качества —
   в художественной настройке, а не в отсутствии инструмента.

## 8. Следующий шаг

1. Сверить палитру с REF-STONE-01/REF-FOLIAGE-01 (взять hue/value из референса, а не из рецепта).
2. Для камня: `Pattern` (Square) + `Bevel` + `Cutout` → `Warp`; для листвы: `Shape` (5 сторон)
   с вырезами → кластеры 2 слоёв.
3. Прогнать `cg surface material` по новым картам (подключить каталог MaterialLab).
4. Получить вердикт критика по новым образцам и закрыть T20/T21.
5. Дерево не трогать до отдельного указания владельца.

## 9. Изменённые файлы

Новые: `Unreal/CubeGame/Tools/material/{tg_build,matlab_function,matlab_materials2}.py`,
`docs/agents/experience/material/{tg_node_types,tg_pins,tg_build,tg_export,lab_build,
materials_function,materials_instances,materials_assign,materials_lab}.json`,
`docs/reports/media/dsh_material_01/*.png`, этот отчёт.
Ассеты: `/Game/CubeGame/Tests/MaterialLab/{Graphs×4,Textures×16,Functions×1,Materials×1,Instances×4,Samples×4}`.
Изменённые: `tools/harness/material/{tools,compare,material.test}.mjs`.
Не изменялись: дерево и его материалы, карты, свет, генератор мира, персонажи, `.uproject`.

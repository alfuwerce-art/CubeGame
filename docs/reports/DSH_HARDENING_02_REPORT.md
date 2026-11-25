# CUBEGAME-DSH-HARDENING-02 — модернизация инфраструктуры художественного моделирования (UE 5.9)

- **Дата:** 2026-11-25, сессия DeepSeek Harness, workspace `D:\Projects\CubeGame`
- **Ветка:** `deepseek/dsh-hardening-02`, коммит `c0e8434` (от `deepseek/dsh-hardening-01`, `9e22500`)
- **Движок:** `5.9.0-60738873+++UE5+Release-5.9`, проект `Unreal/CubeGame/CubeGame.uproject`
- **Статус:** `PARTIAL`. Не `READY_FOR_OWNER_REVIEW`: см. §10 (открытые дефекты D1–D3,
  отсутствует кадр состояния D, нет замеров GPU/CPU по группам экземпляров).
- **Основание:** прямое поручение владельца; [D98](../decisions/D98-ue59-target-engine-and-procedural-world.md)
- **Доказательства:** `docs/agents/experience/surface/*.json` (машинные снимки измерений),
  `docs/reports/media/dsh_hardening_02/` (кадры A/B/C), `node tools/harness/cg.mjs surface …`

Четыре состояния ниже различаются явно: **описано** (документ), **реализовано** (код),
**активировано** (работает в текущей среде), **проверено вызовом** (реальный результат в UE).

---

## 1. Что сделано, коротко

| Направление | Состояние |
|---|---|
| Реестр инструментов UE 5.9 по факту | реализовано + проверено (`cg surface registry`: 8 AVAILABLE, 7 PARTIAL, 1 MISSING, 2 UNVERIFIED) |
| Geometry Script 5.9 (реальные имена, 280 классов) | реализовано + проверено (T02, образцы) |
| Модуль локального рельефа поверхности | реализовано + проверено на 4 материалах (T03–T07) |
| Объёмная листва на воксельной кроне | реализовано + проверено; **художественно не принято** (D1–D3) |
| Кора, камень, мох | реализовано + проверено геометрически |
| Запекание деталей (T08) | реализовано + проверено (4 карты, −65.2% треугольников) |
| Материалы и карты (T09) | реализовано + проверено (5 материалов, 16 карт, sRGB/сжатие/фильтр/мипы) |
| Визуальные доказательства A–D | A, B, C сняты; **C2 и D не сняты** |
| Сравнение методов A/B/C | реализовано + проверено (таблица в §5) |
| Сравнение производительности 1/100/500 | группы созданы; **кадровые замеры не сняты** |
| Навыки (8 направлений) | реализовано + **активировано** (каталог сессии обновился на лету) |
| Интеграция с Harness | реализовано + проверено (22 теста, CLI) |
| Защитные механизмы HARDENING-01 | сохранены, механизм проходит 15/15; **в живой сессии не активированы** |
| Игровые ассеты | не изменялись (проверено mtime и `git status`) |

---

## 2. Аудит инструментов UE 5.9 (T01)

Метод: зонд `Unreal/CubeGame/Tools/surface/probe_ue_tools.py` + `probe_options.py` внутри
редактора. Он не верит документации, а спрашивает живой модуль `unreal` и записывает результат в
`tool_capabilities.json` / `geometry_script_api.json` / `api_details.json`.

Главное открытие: **в 5.9 нет символов `GeometryScriptLibrary_*`**. Библиотеки называются
`GeometryScript_Primitives`, `_MeshEdits`, `_MeshModeling`, `_MeshSelection`, `_MeshDeformers`,
`_MeshBooleans`, `_MeshRepair`, `_Materials`, `_Normals`, `_UVs`, `_MeshSimplification`,
`_MeshQueries`, `_Bake`, `_AssetUtils`, `_NewAssetUtils` (280 классов `GeometryScript*`).
`apply_mesh_extrude` и `apply_perlin_noise_to_mesh` устарели; `unreal.Rotator(a, b, c)` позиционно
= `(roll, pitch, yaw)`.

| Инструмент из задания | Статус | Чем доказано |
|---|---|---|
| Modeling Tools Editor Mode | PARTIAL | загружены `_unreal_meshmodelingtoolsexp`, `_unreal_modelingcomponents`, `ModelingObjectsCreationAPI`; интерактивный UI скриптом не управлялся |
| Geometry Script | **AVAILABLE** | 280 классов + выполняемые вызовы (`t02_geometry_script.json`) |
| Dynamic Mesh | **AVAILABLE** | `unreal.DynamicMesh` в работе всех скриптов |
| Mesh Modeling Tools (inset/extrude/bevel/offset) | **AVAILABLE** | `apply_mesh_linear_extrude_faces`, `apply_mesh_inset_outset_faces`, `apply_mesh_bevel_selection` |
| Material Editor | **AVAILABLE** | 5 материалов через `MaterialEditingLibrary`, чтение входов и статистики |
| Material Instances | PARTIAL | символ есть, экземпляры не создавались |
| UV Editor | PARTIAL | модуль `_unreal_uveditortools` загружен; UV сделаны box-projection, редактор не управлялся |
| Texture Baking | **AVAILABLE** | `bake_texture` → 4 карты (`t08_bake.json`) |
| Texture Graph Editor | PARTIAL | плагин и toolset зарегистрированы, граф не создавался |
| Procedural Vegetation Editor | **MISSING** | нет модулей `_unreal_proceduralvegetation*` |
| PCG Framework | PARTIAL | `PCGComponent`, `PCGGraph`, `PCGEditorSubsystem` есть; граф не строился |
| Nanite | PARTIAL | `MeshNaniteSettings`, `GeometryScriptNaniteOptions`, `enable_nanite`; вариант не строился |
| Nanite Displacement / Tessellation | UNVERIFIED | скриптовых символов нет |
| Nanite Foliage / Assemblies | UNVERIFIED | символов не найдено |
| Python Editor Script Plugin | **AVAILABLE** | все скрипты выполнены через `execute_python` |
| Editor Scripting Utilities | **AVAILABLE** | `EditorAssetLibrary` в создании/сохранении ассетов |
| Редакторские C++ API | UNVERIFIED | C++ не компилировался и не перезагружался |
| MCP-управление редактором | **AVAILABLE** | все операции выполнены через `mcp__unreal__*` |

Проект не менялся: `.uproject` уже содержал `GeometryScripting`, `ModelingToolsEditorMode`,
`PythonScriptPlugin`, `EditorScriptingUtilities`; ни один плагин не включался и не
устанавливался.

---

## 3. Реализованная инфраструктура

### 3.1 UE-скрипты (`Unreal/CubeGame/Tools/surface/`)

| Файл | Назначение |
|---|---|
| `probe_ue_tools.py` | инвентаризация живого API: классы, замысел операций, загруженные модули |
| `probe_options.py` | поля option-структур и сигнатуры методов |
| `surface_common.py` | обёртки проверенных вызовов: бокс/сфера/цилиндр, выделение, inset/extrude/bevel, boolean, hidden-removal, UV, нормали, статистика, сохранение Static Mesh |
| `surface_relief.py` | **Surface Relief Module**: оболочка воксельного объёма, внешние грани, штампы листвы/коры/мха, сколы камня, `finalize`, метрики рельефа и силуэта |
| `build_samples.py` | T04–T07: четыре контрольных образца + базовые оболочки + метрики |
| `methods_bc.py` | §9: методы B (displacement) и C (комбинированный) |
| `bake_t08.py`, `bake_probe.py` | T08 и проба настроек запекания |
| `make_textures.py` | 16 процедурных карт (H/N/BC/R) с явными настройками импорта |
| `make_materials.py` | 5 материалов + назначение слотов; проверка компиляции |
| `lab_scene.py`, `lab_lights.py`, `lab_lighting*.py`, `lab_cameras.py`, `render_evidence.py` | изолированная лаборатория, свет, камеры, попытки съёмки |

### 3.2 Harness (`tools/harness/surface/`)

| Модуль | Роль из §22 |
|---|---|
| `registry.mjs` | **Tool Capability Registry** — статус каждого инструмента из измерений, с обязательным доказательством |
| `route.mjs` | **Surface Method Selector** — маршрут «задача → технологии» с блокировкой при отсутствии нужного инструмента |
| `validate-geometry.mjs` | **Geometry Detail Validator** — пересчитывает рельеф, силуэт, рост треугольников по треугольникам |
| `validate-material.mjs` | **Material Validator** — sRGB, сжатие, фильтр, мипы, подключение входов, стоимость шейдера |
| `performance.mjs` | **Performance Validator** — сравнение A/B/C и группы экземпляров |
| `quality-gate.mjs` | **Visual Quality Gate** — сводит проверки и открытые визуальные дефекты |
| `trim-snapshots.mjs` | обрезка снимков для Git без потери числовых метрик |
| `surface.test.mjs` | 22 теста, включая отрицательные контроли |

CLI: `node tools/harness/cg.mjs surface registry|route|validate|material|perf|gate`.
Существующие механизмы HARDENING-01 (политика, контракт задачи, журнал, `guard.config.json`)
переиспользованы, второй Harness не создавался, защиты не отключались.

### 3.3 Данные

`docs/agents/experience/surface/`: `tool_capabilities.json`, `geometry_script_api.json`,
`api_details.json`, `sample_{foliage,bark,stone,moss}.json`, `methods_bc.json`, `t08_bake.json`,
`t08_bake_probe.json`, `t02_geometry_script.json`, `textures.json`, `materials.json`, `lab.json`,
`cameras.json`, `renders2.json`, `visual-findings.json` (≈793 КБ, треугольники сохранены у
четырёх образцов, у методов — обрезаны).

---

## 4. Контрольные образцы (T04–T07, T09–T11)

Все образцы — в `/Game/CubeGame/Tests/Surface/`, 39 ассетов, 3.03 МБ. Игровые ассеты не
использованы.

| Образец | Что это | Треугольники | Метрики геометрии |
|---|---|---|---|
| `SM_SurfaceFoliage_Base` | 5 воксельных блоков 100 см, внутренние грани удалены | 40 | замкнут, 1 компонент, объём 5 000 000 см³ |
| `SM_SurfaceFoliage_A` | + 164 группы листьев на 20 внешних гранях | 2159 | выступ 8.35 см, 19.5% вершин выступают, силуэт ×1.09…×1.10 |
| `SM_SurfaceFoliage_A_Gray` | та же геометрия, серый материал (состояние B) | 2159 | — |
| `SM_SurfaceFoliage_B` | метод B: tessellation + displacement по карте высоты | 8918 | выступ 9.55 см, 542 КБ |
| `SM_SurfaceFoliage_C` | метод C: 40 крупных групп | 854 | выступ 7.34 см, 42 КБ |
| `SM_SurfaceFoliage_Optimized` | упрощение образца A (tolerance 1.2 см) | 751 | −65.2%, габариты сохранены |
| `SM_SurfaceBark_Base/_A` | ствол 3×100 см; борозды + трещины | 28 → 942 | выступ 4.95 см, 40% вершин, силуэт +9.3% |
| `SM_SurfaceStone_Base/_A` | блок 100 см; фаска 6 см + 4 скола boolean | 12 → 646 | **врез**, объём и площадь изменились, 102 нормали, силуэт сохранён (0.29%) |
| `SM_SurfaceMoss_Base/_A` | камень + мох слоем (слот материала 1) | 156 → 540 | выступ 8.27 см, 7 компонент, `materialIds = [0,1]` |

Ключевые факты для задания:

- **T13** (нет объекта на лист): 164 листовые группы → 0 Actors, 0 Components, 0 отдельных
  Static Mesh; листва живёт в одном ассете.
- **T11** (крупная форма сохранена): силуэт в пределах 0.85–1.60 от исходного у всех образцов;
  валидатор валит «схлопнутый» силуэт (тест `negative control: collapsed large form`).
- **T10** (рельеф без текстур): состояние B — та же геометрия с однотонным материалом; выступы
  видны на кадре `B_state_detailed_geometry_grey.png`.
- **T12** (оптимизация без потери формы): 2159 → 751 треугольник при неизменных габаритах.

---

## 5. Сравнение методов (§9, §20, T14)

| Метод | Треугольники | Вершины | Ассет | Выступ | Рельеф на 1000 треугольников | Компоненты |
|---|---|---|---|---|---|---|
| A — локальная геометрия | 2159 | 1305 | 101 КБ | 8.35 см | 3.87 | 68 |
| B — геометрический displacement | 8918 | 4461 | 542 КБ | 9.55 см | 1.07 | 1 |
| C — комбинированный (геометрия + запечённые карты) | 854 | 507 | 42 КБ | 7.34 см | 8.59 | 40 |

- Самый дешёвый по стоимости рельефа — **C**, самый предсказуемый силуэт — **A**,
  displacement (**B**) дороже в 4 раза при том же образе и не даёт читаемого края листа.
- Группы экземпляров созданы: 1 / 100 / 500 (`Lab_Inst<count>_<i>`, всего 613 акторов;
  спавн 0.27 с на 100 и 1.31 с на 500). **Кадровые времена GPU/CPU для групп не снимались** —
  поэтому лимит полигонов не назначен и производительность не заявлена.
- Инстансирование и LOD для образцов не применялись; Nanite-вариант не строился.

---

## 6. Карты, материалы, запекание (T08, T09)

- 16 процедурных карт: base colour / normal / height / roughness для листвы, коры, камня, мха,
  256×256, сгенерированы из процедурной структуры (не из фотографии).
- Настройки, применённые и прочитанные обратно: BC `sRGB=true, TC_DEFAULT`; N `sRGB=false,
  TC_NORMALMAP`; H/R `sRGB=false, TC_GRAYSCALE`; фильтр `TF_BILINEAR`; мипы
  `TMGS_SIMPLE_AVERAGE` у всех.
- 5 материалов: 3 выражения, 3 текстуры, 203 пиксельных инструкции, 4 сэмплера; подключение
  входов проверено чтением скомпилированного материала.
- Запекание: источник 2159 → цель 751 треугольник (−65.2%), 4 карты
  (Normal 37 КБ, Height 21 КБ, AO 61 КБ, Curvature 12 КБ).
- Проверенные режимы отказа запекания: `SAMPLE4` и `RESOLUTION512` с явной битностью дают
  **0 текстур**; меш, не прошедший через сохранённый ассет, тоже даёт 0 текстур.

---

## 7. Визуальные доказательства (§18) и что они показали

Рабочий путь: `OpenEditorForAsset` → `ListEditorViewports` → `CaptureEditorViewport`.
Кадры: `docs/reports/media/dsh_hardening_02/`.

| Состояние | Кадр | Наблюдение агента |
|---|---|---|
| A | `A_state_base_geometry_checker.png` | крупная форма читается: два блока в основании и один сверху, грани ровные |
| B | `B_state_detailed_geometry_grey.png` | на гранях видны **реальные объёмные выступы**; но группы листьев читаются как редкие плоские «щепки» |
| C | `C_state_detailed_geometry_material.png` | материал даёт крупные контрастные зелёные пятна — читается как камуфляж, не как листва |
| C2 | — | кадр не снят |
| D | — | кадр не снят |

Неработающие пути съёмки (проверено): `SceneCaptureToolset.Capture` (offscreen) отдавал чёрный
кадр с одинаковым sha256 на разные режимы; `SceneCapture2D` + `RenderTarget` +
`export_render_target` писал чёрные файлы без расширения; ручная экспозиция (`AEM_MANUAL`,
bias 8–12) затемняла кадр; `unreal.ShowFlagsSetting` для Unlit/Wireframe отсутствует.
Режимы `ListModes` зарегистрированы (включая Unlit, LightingOnly, DetailLighting, Wireframe,
BaseColor, Normal, Roughness, SceneDepth, ShaderComplexity, VisualizeNanite), но кадры этих
режимов не получены — это ограничение съёмки, а не модели.

**Вывод по §18:** рельеф настоящий (состояние B это подтверждает), силуэт не «стянут»; но
художественное качество листвы и материала **не соответствует** референсам владельца. Это
зафиксировано как дефекты D1–D3.

---

## 8. Визуальные возможности модели (§17, T15)

Проверено практикой этой сессии:

- **Изображения получаются.** Кадры, возвращённые `read_image` и MCP-инструментом `Capture`,
  модель видит и описывает: формы, ориентацию, цвет, наличие выступов.
- **Различие «объём vs картинка» доступно на уровне наблюдаемого:** в состоянии B (без карт
  нормалей) агент описал выступы как реальные, в состоянии C — как «пятна на поверхности».
  Формально это опирается на сравнение двух кадров, а не на метрику.
- **Чего нет:** измерения яркости по областям, сравнения с референсом по метрике, обнаружения
  тонких дефектов UV/нормалей «на глаз». Такие утверждения делаются только инструментами
  (`cg surface material`, `validate`), не зрением.
- Отдельный визуальный критик не подключался (платные API запрещены без разрешения). Гейт
  `quality-gate.mjs` спроектирован так, чтобы принимать внешние визуальные выводы, когда они
  появятся, но не выдумывать их.

**Статус:** зрение есть, но качественное; оно не заменяет приёмку владельца и не считается
критерием готовности.

---

## 9. Навыки и активация (T18)

Добавлено 8 навыков: `cubegame-ue-geometry-scripting`, `cubegame-ue-surface-modeling`,
`cubegame-ue-vegetation`, `cubegame-ue-texture-baking`, `cubegame-ue-texture-graph`,
`cubegame-ue-material-authoring`, `cubegame-ue-visual-diagnostics`,
`cubegame-ue-asset-optimization`. Каждый содержит проверенные имена API, рабочий пример,
ограничения, способ проверки и таблицу ошибок.

**Активация проверена фактически:** сразу после записи очередного `SKILL.md` каталог навыков
сессии обновлялся — восемь раз за задачу (видно по системным сообщениям о смене каталога).
Навык не считается реализованным только из-за файла: инструкции каждого проверены вызовом,
на который он ссылается.

---

## 10. Обязательные тесты T01–T20

| # | Тест | Статус | Доказательство |
|---|---|---|---|
| T01 | доступность инструментов UE | **PASS** | `cg surface registry`, 18 строк с доказательствами |
| T02 | реальный вызов Geometry Script | **PASS** | `t02_geometry_script.json`: box → inset/extrude/bevel → ассет → чтение обратно |
| T03 | локальное редактирование Dynamic Mesh | **PASS** | `surface_relief.py` на 4 образцах |
| T04 | объёмный листовой рельеф | **PASS** (геометрия) | 164 группы, выступ 8.35 см, кадр B |
| T05 | объёмная кора | **PASS** (геометрия) | борозды 4.95 см, 942 треугольника |
| T06 | каменная поверхность | **PASS** (геометрия) | фаска + 4 скола, 102 нормали, врез по объёму |
| T07 | объёмный мох | **PASS** (геометрия) | подушки 8.27 см, слот материала 1 |
| T08 | запекание деталей | **PASS** | 4 карты, −65.2% треугольников |
| T09 | применение готового материала | **PASS** | 5 материалов, слоты назначены, компиляция прочитана |
| T10 | рельеф с однотонным материалом | **PASS** | состояние B, кадр + метрики |
| T11 | сохранение крупных форм | **PASS** | силуэт ×1.09…×1.10; отрицательный контроль валит схлопывание |
| T12 | оптимизация без потери качества | **PASS** | 2159 → 751 при неизменных габаритах |
| T13 | нет объекта на каждый лист | **PASS** | 0 Actors/Components/Assets на лист, один Static Mesh |
| T14 | сравнение производительности | **PARTIAL** | методы A/B/C измерены (треугольники, КБ, рельеф); кадровые времена групп не сняты |
| T15 | проверка визуальных возможностей | **PASS** | §8: изображения читаются, ограничения перечислены |
| T16 | дефект отрицательного контроля | **PASS** | тесты «painted relief», «linear BC», «unconnected base colour», «wrong normal compression» |
| T17 | блокировка готовности при дефекте | **PASS** | `cg surface gate` → `PARTIAL` с D1–D3; без закрытия дефектов `READY` недостижим |
| T18 | фактическая загрузка навыков | **PASS** | каталог сессии обновился 8 раз |
| T19 | сохранность защит HARDENING-01 | **PARTIAL** | `guard-activation-probe.mjs` 15/15; **в живой сессии перехват не активен**: запись в защищённый путь прошла, в журнале нет записей `allow` |
| T20 | отсутствие изменений игровых ассетов | **PASS** | `L_CubeWorld.umap` mtime 17:22, дерево 21:23 — до начала задачи (21:37); `cg verify protected --check` → 0 изменений |

Итог: PASS 17, PARTIAL 2, FAIL 0, NOT_RUN 0.

---

## 11. Известные дефекты и ограничения

| ID | Дефект | Причина (гипотеза) | Статус |
|---|---|---|---|
| D1 | группы листьев читаются как плоские пластины | толщина 7 см при размере 34 см, поворот до 22°, мало перекрытий | OPEN |
| D2 | карта базового цвета читается как камуфляж | крупный масштаб пятна (~30 см) и высокий контраст в процедурной карте | OPEN |
| D3 | у листа нет собственного силуэта | 13–19 треугольников на группу дают прямоугольную плитку | OPEN |

Прочие ограничения:

1. Кадры C2 и D не сняты; offscreen-capture в этой сессии не работает.
2. Кадровые времена GPU/CPU (Stat Unit/GPU/RHI) для групп 1/100/500 не снимались.
3. Nanite-вариант, LOD и инстансирование к образцам не применялись.
4. Texture Graph, PCG, Material Instances, UV Editor, Modeling Mode UI — только `PARTIAL`.
5. C++ редакторские API не проверялись (компиляции не было).
6. Защитный слой HARDENING-01 в живой сессии не перехватывает: нужен перезапуск Harness;
   текущая сессия работает без машинного ограничения (правила соблюдены агентом вручную).
7. Процедурный мох/камень/кора проверены только как геометрия + карты; визуальное сравнение
   с референсами владельца не проводилось.

---

## 12. Рекомендованный метод дальнейшей доработки дерева (не начато)

1. **База:** сохранить принятую крупную воксельную форму (она не меняется этим заданием).
2. **Средний рельеф:** метод **C** как основа — крупные листовые группы (46 см, глубина 13 см,
   2.5 группы на м²) + запечённые карты; при требовании читаемого края листа увеличивать
   плотность до метода **A** только там, где это видно (верх кроны), и не глобально.
3. **Толщина и перекрытие:** толщина группы ≥ 1/4 размера, у 35–50% групп второй лепесток —
   это прямой ответ на D1.
4. **Карты:** уменьшить контраст и масштаб пятна в base colour (D2), normal строить из height,
   а не рисовать; проверять `cg surface material`.
5. **Проверка:** `cg surface validate --sample foliage` + `cg surface gate`; кадры A/B/C/D
   обязательно, состояние D — с игровой камеры (нужен рабочий путь съёмки из уровня).
6. **Производительность:** прежде чем принимать плотность, снять `Stat Unit`, `Stat GPU`,
   `Stat RHI` для групп 1/100/500 на игровой камере — только после этого назначать лимит.

Метод B (displacement) для кроны **не рекомендую**: в 4 раза дороже при том же образе и не даёт
края листа.

---

## 13. Изменённые файлы

Новые (основное):

- `Unreal/CubeGame/Tools/surface/*.py` (14 скриптов)
- `tools/harness/surface/{registry,route,validate-geometry,validate-material,performance,quality-gate,trim-snapshots}.mjs`, `surface.test.mjs`
- `docs/agents/experience/surface/*.json` (17 снимков + `visual-findings.json`)
- `docs/agents/experience/UE59_SURFACE_METHODS.md`
- `.dsh/skills/cubegame-ue-{geometry-scripting,surface-modeling,vegetation,texture-baking,texture-graph,material-authoring,visual-diagnostics,asset-optimization}/SKILL.md`
- `docs/reports/DSH_HARDENING_02_REPORT.md`, `docs/reports/media/dsh_hardening_02/*.png`
- `docs/agents/tasks/CUBEGAME-DSH-HARDENING-02.json`
- Ассеты (`/Game/CubeGame/Content/CubeGame/Tests/Surface/`): 39 файлов, 3.03 МБ

Изменённые:

- `tools/harness/cg.mjs` — группа команд `surface`
- `docs/agents/SKILLS_INDEX.md`, `docs/ACTIVE_STAGE.md`

Не изменялись: игровая карта, освещение, генератор мира, существующее дерево, игровые текстуры,
Unity-контент, `.uproject`, профиль DSH, права, модель.

---

## 15. Состояние среды после работы

- Редактор возвращён на игровую карту: `cg ue status --deep` → уровень `L_CubeWorld`, проект
  основной, `matchesPinned: true`, PID 28960, движок 5.9.0. Лабораторный уровень сохранён
  (`L_SurfaceLab.umap`, 1.18 МБ) и открывается по требованию.
- Грязных карт нет: `get_dirty_map_packages()` пуст.
- Игровая карта не записывалась: mtime `L_CubeWorld.umap` = 17:22 (до начала задачи в 21:37).

## 16. Воспроизведение

```powershell
# реестр и маршрут
node tools/harness/cg.mjs surface registry
node tools/harness/cg.mjs surface route --task foliage
# валидаторы на сохранённых измерениях
node tools/harness/cg.mjs surface validate --sample foliage
node tools/harness/cg.mjs surface material
node tools/harness/cg.mjs surface perf
node tools/harness/cg.mjs surface gate
# тесты инфраструктуры
node --test tools/harness/surface/surface.test.mjs
```

Пересборка образцов в редакторе: `execute_python` с файлами
`Unreal/CubeGame/Tools/surface/{build_samples,methods_bc,bake_t08,make_textures,make_materials}.py`
(модули `surface_common`/`surface_relief` перезагружать через `sys.modules.pop`).

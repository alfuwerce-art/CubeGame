# CubeGame — навыки DeepSeek Harness

**Статус:** каталог `.dsh/skills` **в Git** (решение задачи CUBEGAME-DSH-HARDENING-01), формат
`<root>/.dsh/skills/<kebab-case>/SKILL.md`, обязательные поля `name` и `description` в YAML
frontmatter. Провайдер `dsh-skill-filesystem` сканирует `<projectRoot>/.dsh/skills` (rank 100)
и перечитывает каталог на лету: правка навыка применяется со следующего шага модели, без
перезапуска Harness (проверено 2026-11-25: каталог сессии обновился сразу после записи файла).

## Маршрутизация по задаче

| Запрос | Навыки (в этом порядке) |
|---|---|
| новая задача в UE | [`cubegame-task-execution`](cubegame-task-execution/SKILL.md) |
| проверить/открыть редактор, MCP, commandlet | [`cubegame-ue-editor-control`](cubegame-ue-editor-control/SKILL.md) |
| создать/оценить воксельную модель | [`cubegame-voxel-asset`](cubegame-voxel-asset/SKILL.md) → [`cubegame-mesh-validation`](cubegame-mesh-validation/SKILL.md) |
| геометрия, нормали, UV, коллизии | [`cubegame-mesh-validation`](cubegame-mesh-validation/SKILL.md) |
| текстуры, материалы, свет на модели | [`cubegame-texture-material`](cubegame-texture-material/SKILL.md) |
| показать ассет владельцу, скриншоты | [`cubegame-ue-asset-review`](cubegame-ue-asset-review/SKILL.md) |
| правка готового ассета, откат | [`cubegame-safe-asset-edit`](cubegame-safe-asset-edit/SKILL.md) |
| исследовательский UE-эксперимент | [`cubegame-unreal-spike`](cubegame-unreal-spike/SKILL.md) |
| соответствие арт-направлению | [`cubegame-art-validation`](cubegame-art-validation/SKILL.md) |
| Unity-код (историческое, не текущий движок) | [`cubegame-unity-change`](cubegame-unity-change/SKILL.md), `cubegame-debug-regression` |
| документы, решения, Roadmap | [`cubegame-doc-audit`](cubegame-doc-audit/SKILL.md) |
| план до кодинга | [`cubegame-feature-planning`](cubegame-feature-planning/SKILL.md) |
| риг/анимация одного персонажа | [`cubegame-rig-animation`](cubegame-rig-animation/SKILL.md) |
| одноразовый Unity Editor/CLI скрипт | [`cubegame-unity-editor-automation`](cubegame-unity-editor-automation/SKILL.md) |
| программная геометрия, рельеф, фаски, упрощение | [`cubegame-ue-geometry-scripting`](../skills/cubegame-ue-geometry-scripting/SKILL.md) |
| детализация поверхности (кора, камень, мох) | [`cubegame-ue-surface-modeling`](../skills/cubegame-ue-surface-modeling/SKILL.md) |
| объёмная листва на воксельной кроне | [`cubegame-ue-vegetation`](../skills/cubegame-ue-vegetation/SKILL.md) |
| запекание деталей в карты | [`cubegame-ue-texture-baking`](../skills/cubegame-ue-texture-baking/SKILL.md) |
| Texture Graph | [`cubegame-ue-texture-graph`](../skills/cubegame-ue-texture-graph/SKILL.md) |
| материалы, карты, цветовое пространство | [`cubegame-ue-material-authoring`](../skills/cubegame-ue-material-authoring/SKILL.md) |
| визуальные доказательства A–D, диагностика | [`cubegame-ue-visual-diagnostics`](../skills/cubegame-ue-visual-diagnostics/SKILL.md) |
| сравнение стоимости, упрощение, Nanite | [`cubegame-ue-asset-optimization`](../skills/cubegame-ue-asset-optimization/SKILL.md) |
| визуальный цикл: референс → кадр → критик → исправление | [`cubegame-visual-loop`](../skills/cubegame-visual-loop/SKILL.md) |

Правило: один-три навыка на задачу, не весь каталог. Документацию открывать по ссылкам из
навыка, а не целиком. Unity-навыки сохранены как источник наработок (D98) и не описывают
текущий движок.

## Навыки UE 5.9 (добавлены HARDENING-01)

| Навык | Что делает проверяемым |
|---|---|
| `cubegame-task-execution` | контракт задачи, бюджет повторов, обработка указаний владельца, формат отчёта |
| `cubegame-ue-editor-control` | определение фактического проекта по ОС, reuse сессии, commandlet, диагностика MCP |
| `cubegame-mesh-validation` | валидатор + контрольный набор, запрет метрики «от центра bbox» |
| `cubegame-texture-material` | структура/палитра/масштаб пикселя, отделение освещения от текстуры |
| `cubegame-ue-asset-review` | показ ассета в уже открытом редакторе, триаж чёрного кадра |
| `cubegame-safe-asset-edit` | контрольные точки, узкая правка, локальный откат, защита пакетов |

## Навыки поверхности UE 5.9 (добавлены HARDENING-02)

| Навык | Что делает проверяемым |
|---|---|
| `cubegame-ue-geometry-scripting` | реальные имена `GeometryScript_*` 5.9, рабочий вызов, ограничения bake/steps/Rotator |
| `cubegame-ue-surface-modeling` | модуль локального рельефа: внешние грани, шаблоны, врезы, стоимость в треугольниках |
| `cubegame-ue-vegetation` | листва на воксельной основе, мох слоем, сравнение A/B/C, известные дефекты |
| `cubegame-ue-texture-baking` | рабочие настройки `bake_texture` и режимы отказа (0 текстур) |
| `cubegame-ue-texture-graph` | что плагин реально умеет в этой сборке и что не проверено |
| `cubegame-ue-material-authoring` | подключение входов чтением, sRGB/сжатие/фильтр/мипы по типу карты |
| `cubegame-ue-visual-diagnostics` | состояния A–D, рабочий путь съёмки, чёрный кадр — дефект съёмки |
| `cubegame-ue-asset-optimization` | измеренная стоимость методов, границы Nanite-статуса |

## Инструменты, на которые ссылаются навыки

- `node tools/harness/cg.mjs …` — контролируемый интерфейс операций (см.
  [UE_GUARD](UE_GUARD.md)).
- `node tools/harness/cg.mjs surface registry|route|validate|material|perf|gate` —
  инфраструктура поверхности: реестр инструментов, выбор метода, валидаторы, гейт качества.
- `node --test tools/harness/surface/surface.test.mjs` — 22 проверки, включая отрицательные
  контроли (нарисованный рельеф, схлопнутый силуэт, неверный sRGB, разорванный материал).
- `node tools/harness/cg.mjs visual registry|route|audit|blind|reload|context|plan|gate` —
  визуальный контур: реестр референсов, маршрут модели, слепой набор зрения, перезагрузка
  изображений, контроллер завершения и визуальные ворота.
- `node --test tools/harness/vision/vision.test.mjs` — 20 проверок визуального контура.
- `node tools/harness/geometry/validate-mesh.mjs <obj> --json` — валидатор меша.
- `node tools/harness/policy.test.mjs`-набор — `node --test tools/harness/policy.test.mjs`.
- `node tools/harness/guard-activation-probe.mjs` — проверка, что слой контроля реально
  срабатывает в настоящем инструментальном конвейере DSH.
- `node tools/harness/validate-project-knowledge.mjs` — согласованность навыков и ссылок.

## Общее

- Skill — инструкция, **не** плагин и не гарантия установленного инструмента.
- Статус изменения кода или ассета — максимум `READY_FOR_OWNER_REVIEW`.
- Внешние навыки (Blender Agent Skills, Unreal skill-репозитории) — кандидаты на аудит, не
  устанавливать без разрешения.
- Исполнители — только DeepSeek Harness и Codex.

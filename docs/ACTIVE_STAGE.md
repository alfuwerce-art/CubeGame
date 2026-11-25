# ACTIVE STAGE — CUBEGAME-DSH-VISION-01 (визуальный контур Harness)

- **Дата поручения владельца:** 2026-11-25
- **Статус пакета:** `PARTIAL` — изображения передаются и дефекты обнаруживаются, но контрольное
  исправление листвы **не подтверждено** улучшением (2–3/10 по двум независимым оценкам).
- **Ветка:** коммиты на `deepseek/dsh-hardening-02`; ветку `deepseek/dsh-vision-01` создаёт
  владелец (`git switch -c deepseek/dsh-vision-01`) — агенту это запрещено машинным правилом.
- **Отчёт:** [DSH_VISION_01_REPORT](reports/DSH_VISION_01_REPORT.md)
- **Доказательства:** `docs/agents/experience/vision/*.json`, `docs/reports/media/dsh_vision_01/`

## Действующий объём

- Аудит фактического маршрута изображений (`deepseek-official/deepseek-flash`, `inputModalities:
  ["text","image"]`), лимитов, сетки визуальных токенов и поведения при компакции.
- Слепой набор зрения: 10 изображений + 3 отрицательных контроля, 13/13; генератор и скоринг
  отдельным модулем, ответы модели не показывались.
- Визуальный контур: реестр референсов (21 запись, включая внешний каталог владельца),
  персистентность контекста, диагностика UE с проверкой «не чёрный кадр», протокол независимого
  критика, планировщик исправлений, контроллер завершения, визуальные ворота.
- Изолированный образец исправления `SM_VisionFoliage_Step1` и кадр для владельца.

## Границы (не нарушены)

- Существующее дерево, его материалы и текстуры не изменялись; карты, освещение, генератор мира,
  персонажи и анимации не тронуты; настройки прав и профиль DSH не менялись.
- Контракт предыдущей задачи `CUBEGAME-VEGETATION-05` заменён контрактом `CUBEGAME-DSH-VISION-01`
  (поручение владельца отменяет прежнюю работу по дереву); копия сохранена в
  `.scratch/vision/backup/replaced-contract-VEGETATION-05.json`.
- Merge и push не выполнялись.

## Следующий разрешённый шаг

Итерация 2 исправления на изолированном образце по шагам второго критика: плотные подушки
4–6 вокселей шириной, 2–3 глубиной, без зазоров, покрытие ≥60% грани, листовой штамп с вырезами,
2–3 висячие цепочки; затем повторная независимая оценка. Дерево — только по отдельному указанию.

---

# ACTIVE STAGE — CUBEGAME-DSH-HARDENING-02 (инфраструктура поверхностей UE 5.9)

- **Дата поручения владельца:** 2026-11-25
- **Статус пакета:** `PARTIAL` — не `READY_FOR_OWNER_REVIEW`: открыты визуальные дефекты
  D1–D3, состояние D не подтверждено кадром, замеры GPU/CPU для групп экземпляров не сняты.
- **Ветка:** `deepseek/dsh-hardening-02`, workspace `D:\Projects\CubeGame`
- **Основание:** прямое поручение владельца в сессии; [D98](decisions/D98-ue59-target-engine-and-procedural-world.md)
- **Отчёт:** [DSH_HARDENING_02_REPORT](reports/DSH_HARDENING_02_REPORT.md)
- **Проверенные методы:** [UE59_SURFACE_METHODS](agents/experience/UE59_SURFACE_METHODS.md)
- **Машинные доказательства:** `docs/agents/experience/surface/*.json`,
  `docs/reports/media/dsh_hardening_02/`

## Действующий объём

- Инфраструктура моделирования поверхностей в UE 5.9: реестр доступных инструментов
  (`cg surface registry`), выбор метода (`cg surface route`), валидаторы геометрии, материалов
  и стоимости (`cg surface validate|material|perf`), визуальный гейт (`cg surface gate`).
- Изолированные контрольные образцы в `/Game/CubeGame/Content/CubeGame/Tests/Surface/`
  (39 ассетов, 3.03 МБ): оболочки, листва, кора, камень, мох, оптимизированный вариант,
  запечённые карты, материалы, 16 процедурных текстур, лабораторный уровень `L_SurfaceLab`.
- Восемь новых навыков поверхности и записанные в память проверенные рецепты.

## Границы (не нарушены)

- Игровая карта, освещение, генератор мира, существующая модель дерева, игровые текстуры и
  Unity-контент не изменялись: `L_CubeWorld.umap` не записывался (mtime 17:22 до начала задачи),
  дерево `SM_CG_GL_Tree_Broadleaf_01_Merged` — 21:23 до начала задачи.
- Настройки `.uproject` не менялись; плагины не включались и не устанавливались.
- Merge и push не выполнялись.

## Следующий разрешённый шаг

Доработка существующего дерева **не начата** и требует отдельного указания владельца. Перед
ней следует закрыть D1–D3 и снять кадр состояния D.

---

# ACTIVE STAGE — UE59_WORLD_01 (процедурный мир в Unreal Engine 5.9)

- **Дата решения владельца:** 2026-11-25
- **Статус пакета:** `READY_FOR_OWNER_REVIEW` — результат **не принят** владельцем
- **Ветка:** `deepseek/ue59-procedural-world`, workspace `D:\Projects\CubeGame`
- **Основание:** [D98 — целевой движок UE 5.9 и разработка процедурного мира](decisions/D98-ue59-target-engine-and-procedural-world.md)
- **ТЗ стадии:** [UE59_WORLD_01_STAGE](stages/UE59_WORLD_01_STAGE.md)
- **Архитектура:** [UE59_WORLD_RUNTIME](architecture/UE59_WORLD_RUNTIME.md)
- **Отчёт:** [UE59_WORLD_01_REPORT](reports/UE59_WORLD_01_REPORT.md)

## Действующий объём

- UE 5.9 проект репозитория `Unreal/CubeGame/` (модуль `CubeGame`, C++): порт детерминированного ядра генерации мира CubeGame, чанковая генерация и стриминг, коллизии, временный Pawn/камера, диагностика и замеры, автотесты, скриншоты из движка.
- Согласование документов: D98, эта стадия, память проекта, отчёт, архитектура UE-рантайма.
- Merge в `main` — только по разрешению владельца. Unity-проект в корне репозитория сохраняется как источник проверенных наработок и не удаляется.

## Не разрешено

- Менять игровой дизайн, состав биомов и содержание первого релиза; биомный слой этой итерацией не реализуется.
- Затрагивать параллельную работу по персонажам, манекенам, ригам и анимациям и сторонний UE-проект `D:\CubeGame`.
- Восстанавливать закрытый конвейер моделей (D95), публиковать материалы Alpha 2013, делать force-push или merge без разрешения.

## Критерии приёмки

Перечень и способ проверки — в [UE59_WORLD_01_STAGE](stages/UE59_WORLD_01_STAGE.md#критерии-приёмки-проверяемые). Статусы `PASS | PARTIAL | BLOCKED` ставятся только по фактическим проверкам, перечисленным в отчёте.

## HISTORICAL — прежняя локальная настройка DSH

Ниже сохранён предыдущий активный пакет `CUBEGAME-DSH-LOCAL-SETUP-03` (ветка `local/dsh-setup-20261121`, `READY_FOR_OWNER_REVIEW`) как история: он не является действующим ТЗ этой стадии и не отменяет D97.

---

# ACTIVE STAGE — CUBEGAME-DSH-LOCAL-SETUP-03 (история)

- **Дата решения владельца:** 2026-11-21
- **Статус пакета:** `READY_FOR_OWNER_REVIEW` — локальная настройка **ещё не принята владельцем**
- **Ветка:** `local/dsh-setup-20261121`, workspace `D:\Projects\CubeGame`
- **Основание:** [D95 — закрыть производственный конвейер и вести всё в CubeGame](decisions/D95-single-repository-close-model-pipeline.md), [D97 — настройка DeepSeek Harness Desktop](decisions/D97-dsh-local-profile-configuration.md)
- **Поручение:** [CUBEGAME-DSH-LOCAL-SETUP-03](agents/DSH_LOCAL_SETUP_03.md)

## Разрешённый объём

- Локальный аудит установленного DeepSeek Harness Desktop 0.2.2-rc.1: workspace, ветка, `git status --porcelain`, `git remote -v`, пресет `cubegame-dev`, модель и права; backup затрагиваемых конфигов **вне репозитория**.
- Изоляция инструментов другого проекта (`rogalik_env_check`, `rogalik_pixel_pipeline`) только в пресете `cubegame-dev`: они не должны быть видны и исполняемы в CubeGame, но обязаны оставаться в своём пресете и не удаляться. Если изоляция не доказана локально — конфигурацию не менять, зафиксировать блокер и `PARTIAL`.
- Выборочный перенос `tools/harness` и отсутствующих новых документов из ветки `review/ai-game-development-suite-20261121`, без смешивания игровых `.cs`/`.unity`/ассетов.
- Содержательный трёхсторонний свод (не `git restore`) для `AGENTS.md`, `PROJECT_MEMORY.md`, `docs/ACTIVE_STAGE.md`, `docs/GDD.md`, `docs/ROADMAP.md` и контрактов персонажей: сохраняются последние утверждённые факты обеих веток.
- Обновление старых упоминаний Factoria/Alpha как `HISTORICAL`, подтверждение D95/D96/D97, только два AI-исполнителя — DeepSeek и Codex.
- Фактические проверки: `node --test tools/harness/hook-pretool.test.mjs`, `node tools/harness/validate-project-knowledge.mjs`, `node tools/harness/preflight.mjs`, `git diff --check`, осмотр diff.

## Не разрешено

- Запуск ComfyUI/Tripo/Blender для фабрики, разработка манекена, автоматического рига, генератора, новых персонажей, новых Unity-модулей и восстановление прежних производственных задач (D95).
- Unity, Unity Editor и PlayMode в рамках этой работы: документационный и локально-инструментальный пакет их не запускает.
- Изменение намеренных прав `danger-full-access` + `approval: never` ([D97](decisions/D97-dsh-local-profile-configuration.md)): `approval: never` отклоняет подтверждения, а не одобряет опасные операции, и не снимает запреты на действия вне ТЗ.
- `git reset --hard`, `git clean -fd`, force-push, merge, удаление файлов и истории, автоматический push/PR; правка чужих проектов, пресетов и глобальных plugins/bundles.
- Включение hooks на Desktop, установка плагинов/сервисов и любые платные подключения без отдельного разрешения.

## Критерии приёмки

- Обе Rogalik-команды **не видны в CubeGame** и **по-прежнему видны в Rogalik**; если проверена только одна сторона — статус `PARTIAL`, даже при корректном YAML.
- Девять навыков `.dsh/skills` подтверждены в новом контексте; существование файлов само по себе доказательством не является.
- Документы не противоречат D95–D97; выборочный перенос воспроизводим; действующая модель и права не изменены.
- Есть реальные результаты Node и Git проверок с exit codes, включая честное указание, что тесты Unity не запускались.
- Итог содержит `STATUS=PASS | PARTIAL | BLOCKED`, `DSH_VERSION`, `PRESET`, `MODEL`, `PERMISSIONS`, `ROGALIK_SCOPE`, `SKILLS`, `HARNESS_TESTS`, `BRANCH`, `FILES_CHANGED`, `BLOCKERS` — без токенов и содержимого конфигов. Приёмку и `ACCEPTED` ставит только владелец.

## Дальнейшая работа

После решения владельца закрыть текущую задачу и отдельным заданием определить следующую практическую игровую задачу. Утверждения старых M0/M1/Factory-отчётов не означают завершённого игрового контента; закрытый конвейер моделей не возобновляется. [Roadmap](ROADMAP.md) содержит последовательность G0–G15; текущая работа не открывает G3 или другой производственный/игровой этап. Применяются [границы работы](../AGENTS.md).

## HISTORICAL — закрытые пакеты ревью

- `REPOSITORY_CONSOLIDATION_FINAL` — `READY_FOR_OWNER_REVIEW` на момент закрытия; разрешённым объёмом были сверка решений, документации, GitHub и локальной организации. Ревизии шли через [CubeGame PR #16](https://github.com/alfuwerce-art/CubeGame/pull/16) и [Factoria PR #2](https://github.com/alfuwerce-art/factoria/pull/2); оба PR относятся к закрытому периоду и не являются действующим обязательством. Отчёт: [REPOSITORY_CONSOLIDATION_FINAL](reports/REPOSITORY_CONSOLIDATION_FINAL.md).
- `REPOSITORY_SINGLE_SOURCE_CLEANUP` (пакет по [D95](decisions/D95-single-repository-close-model-pipeline.md)) — `READY_FOR_OWNER_REVIEW`: убрать из активных документов разрешения на прежний конвейер, отменить D94 как архитектуру фабрики, выборочно перенести самостоятельные исследования в CubeGame, обновить GDD, Roadmap, память и агентские правила. Ветка `review/ai-game-development-suite-20261121`.
- `HUMAN_MALE_BASE_V1` — `REVIEW_CLOSED / NOT_SELECTED` по [решению от 21.11.2026](decisions/2026-11-21-human-male-base-v1.md). Модель, риг, экспорт и замеры сохранены как архив; кандидат не принят как игровой ассет, и решение не отменяет D95. Производство другого манекена начинается только по новому заданию владельца.
- Историческая доказательная база (**хранится, не удаляется, не действующее обязательство**): [docs/reports/](reports/), [M1_MODEL_ANIMATION_EVOLUTION_STAGE](stages/M1_MODEL_ANIMATION_EVOLUTION_STAGE.md), [S05_ANIMATION_TRANSFER_PIPELINE](stages/S05_ANIMATION_TRANSFER_PIPELINE.md), [UNIVERSAL_ASSET_ANIMATION_PIPELINE](architecture/UNIVERSAL_ASSET_ANIMATION_PIPELINE.md), [UNIVERSAL_ENTITY_CONTRACT](architecture/UNIVERSAL_ENTITY_CONTRACT.md), [PARAMETRIC_LOCOMOTION_SPEC](architecture/PARAMETRIC_LOCOMOTION_SPEC.md), [CHARACTER_ASSET_HANDOFF](architecture/CHARACTER_ASSET_HANDOFF.md), [D94](decisions/D94-g3-humanoid-modular-appearance.md), [PARAMETRIC_WALK_PLAYBOOK](agents/PARAMETRIC_WALK_PLAYBOOK.md), [UNIVERSAL_TRANSFER_PLAYBOOK](agents/UNIVERSAL_TRANSFER_PLAYBOOK.md), [.github/workflows/character-docs.yml](../.github/workflows/character-docs.yml).

## Сопутствующее ревью по AI harness

21.11.2026 владелец отдельно поручил подготовить общий порядок работы AI. Кандидаты `review/harness-layering-20261121` (исторический) и `review/ai-game-development-suite-20261121` (текущий) развиваются поверх D95 review. Разрешён **документационный/инструментальный** пакет навыков, проверок и образца hook без запуска или изменения игровых систем. `HOOKS_ACTIVE` до локальной проверки = `UNKNOWN/NOT_CONFIGURED`: [`.dsh/hooks.example.json`](../.dsh/hooks.example.json) — неактивный образец, а не включённая блокировка. Никакая модель или агент не получает право самостоятельно переключать права, сливать PR или начинать следующие игровые этапы.

## D96 — исследовательские документы и навыки на ревью

Пакет `review/ai-game-development-suite-20261121` сохраняет три подхода к ИИ-разработке, готовит документы [Art](art/ART_DIRECTION.md), [Quality](QUALITY_ATTRIBUTES.md), [Dependencies](architecture/DEPENDENCY_MAP.md), [Names](architecture/NAME_REGISTRY.md) и изолированный [Unreal spike](research/UNREAL_SCRIPTING_SPIKE.md). **Это документация и вспомогательные тесты, не запуск игровых этапов и не миграция движка.** UE/Blender/DSH plugins не устанавливались, hooks не включались на Windows. См. [D96](decisions/D96-ai-harness-unreal-research.md), [навыки](agents/SKILLS_INDEX.md).

**Уточнение AI-стека:** по прямому решению владельца использовать только DeepSeek Harness и Codex; Claude/Claude Code не подключать. Это не меняет приёмку и не даёт прав на игровые этапы.

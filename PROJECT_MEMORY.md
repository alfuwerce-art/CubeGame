# CubeGame — PROJECT MEMORY

- **Дата обновления:** 2026-11-25
- **Единственный рабочий репозиторий:** `alfuwerce-art/CubeGame`
- **Целевой движок игры:** Unreal Engine 5.9 — прямое поручение владельца [D98](docs/decisions/D98-ue59-target-engine-and-procedural-world.md); Unity-проект в корне репозитория сохраняется как источник проверенных наработок и не удаляется.
- **Действующее решение по производству:** [D95 — закрытие производственного конвейера](docs/decisions/D95-single-repository-close-model-pipeline.md)
- **Активная задача:** [UE59_WORLD_01](docs/stages/UE59_WORLD_01_STAGE.md) — первый процедурный мир в UE 5.9, ветка `deepseek/ue59-procedural-world`, `READY_FOR_OWNER_REVIEW`; отчёт [UE59_WORLD_01_REPORT](docs/reports/UE59_WORLD_01_REPORT.md).

## UE 5.9 — процедурный мир (25.11.2026)

- В репозитории появился UE-проект `Unreal/CubeGame/` (модуль `CubeGame`, C++): детерминированное ядро генерации перенесено из проверенного Unity-кода CubeGame (seed-таблица, CRT-рандом, value-noise, климатическая сетка регионов, поле высот, воксельный формат `uint32` и палитра), добавлены чанковый стриминг, асинхронная сборка мешей, коллизии, временный Pawn-камера, HUD, консольная диагностика, автотесты и тур скриншотов. Архитектура — [UE59_WORLD_RUNTIME](docs/architecture/UE59_WORLD_RUNTIME.md).
- Проверено фактически: сборка UBT `CubeGameEditor Win64 Development` (`Result: Succeeded`), 4 автотеста `CubeGame.World.*` (все `Success`), рантайм-проверка детерминизма `CUBE_REPRO_RESULT PASS`, трассировка коллизии в чанк, 6 скриншотов из движка, замеры FPS/кадр/RAM/VRAM.
- Не реализовано и не принято: биомы, растительность, структуры, ресурсы, существа/NPC, сохранение мира, LOD/greedy-меши, перемещение персонажем по земле. Визуальное качество не принято владельцем.
- Параллельная работа по персонажам/манекенам/ригам/анимациям и сторонний UE-проект `D:\CubeGame` не затрагивались.

## Назначение и источник истины

CubeGame — самостоятельная локальная Windows-first 3D action RPG на Unity. Основной цикл: создать героя → исследовать процедурные регионы → сражаться, добывать ресурсы, торговать и развиваться → взаимодействовать с NPC и фракциями → увидеть последствия. Мир даёт цели, но выбор пути и союзников остаётся за игроком. Главные направления: процедурные регионы, исследование, контактный бой, добыча, RPG-прогрессия, живые NPC, фракции, торговля, квесты и последствия действий. Авторский визуал — детализированный voxel/pixel с атмосферным светом. [GDD](docs/GDD.md) · [Roadmap](docs/ROADMAP.md) · [решения](docs/design/DECISIONS.md) · [D93](docs/decisions/D93-development-pivot-own-game.md) · [Concept](docs/CONCEPT.md).

CubeGame владеет GDD, Roadmap, архитектурой, продуктовыми решениями и игровым экспортом. Производственное направление Factoria закрыто по D95 и остаётся только историей (раздел HISTORICAL ниже).

## Главное решение 21.11.2026

- Разработка игры и всех будущих материалов ведётся в **CubeGame**, не в отдельном производственном репозитории.
- Автоматизированный конвейер создания моделей **закрыт**; прежние производственные ТЗ, Factory, ComfyUI Style Lock, Tripo, манекены и пакеты автоматизированных ригов **не являются действующей архитектурой, разрешёнными работами или принятым результатом**.
- [D94](docs/decisions/D94-g3-humanoid-modular-appearance.md) отменён как техническая стратегия и сохраняется как исторический документ. Способ создания моделей **не выбран**.
- Требования к расам, редактору персонажа, разнообразию внешности NPC, анимациям, оружию и визуальному стилю остаются требованиями **к игре**, а не обязательствами использовать какую-либо фабрику.

## Архитектура и действующий дизайн

- [ADR-0001](docs/architecture/ADR-0001-modular-monolith.md) утверждает модульный монолит в одном Unity-проекте. Принципы ADR-0002 (слои Data / Game Logic / View / Input / UI / Save-Load / Utils) одобрены на уровне направления в [PR #1](https://github.com/alfuwerce-art/CubeGame/pull/1); отдельного файла ADR-0002 в дереве нет — [исторический текст](https://github.com/alfuwerce-art/CubeGame/blob/fdc27d6678f4cef04696e8f3e19dccd9e74ee174/docs/architecture/ADR-0002-data-driven-layered.md) доступен только по внешней ссылке. Разделяются определения и состояние, правила симуляции, команды ввода и UI, представление и сохранения. Сцена и Animator получают результаты правил. Форматы и перенос всего кода требуют отдельных решений.
- Мир воспроизводится по seed с сохранением изменённого состояния и последствий. Активная область симулируется подробно, удалённые области — упрощённо в пределах открытой сессии. Сон задаёт возрождение. Смерть не откатывает мир. [D01–D36](docs/planning/DECISIONS_001-036.md) · [решения о релизе](docs/design/DECISIONS.md#дизайн-рас-и-первого-выпуска).
- Мир населяют жители с домами, профессиями, расписаниями, памятью, связями и целями. Задания и экономика опираются на происходящие события. Будущая локальная LLM формулирует реплики и варианты, а игровая симуляция проверяет доступные действия, состояние и последствия. Конкретная модель, масштаб и голосовые возможности открыты.
- Бой использует контакт, промахи, перекаты, защиту и различия оружия. Боевое мастерство растёт от практики, техники открываются знаниями, развитие магии использует одно дерево, свитки и сочетания направлений. Смерть либо сохраняет инвентарь, либо связывает потерянное с убийцей по выбранному режиму. HUD, инвентарь, карта, журнал и редактор входят в проектное направление. Детальные числа и механики остаются в GDD и решениях.
- D63 закрепил основу из семи рас: Human, Orc, Goblin, Lizard, Elf, Dwarf, Undead. Frogman исключён из CubeGame. Фильдор по D80 и D92 выпуска присутствует как редкие NPC первого публичного одиночного релиза, а доступ игрока отложен к будущему дополнению. Точный стартовый набор редактора и варианты тела — `UNDECIDED`. Dragonkin ↔ Lizard и Skeleton ↔ Undead требуют отдельного решения. [Границы и источники](docs/design/DECISIONS.md#дизайн-рас-и-первого-выпуска).

## Roadmap и этапы

- [Roadmap G0–G15](docs/ROADMAP.md) ведёт от разворота и технической базы через мир, персонажей и игровой редактор к бою, NPC, RPG и вертикальному срезу, затем к производству мира/персонажей/квестов/UI и стадиям Alpha, Beta и релиза.
- Действует разворот к собственной игре [D93](docs/decisions/D93-development-pivot-own-game.md); перенос Alpha больше не является целью релиза. Старые M0/Alpha-отчёты — историческая доказательная база.
- G3 — **персонажи и игровой редактор**, без предварительно утверждённого производственного конвейера и без принятого манекена. Текущая работа не открывает G3 или другой игровой этап.
- До слияния инженерных кандидатов используются их собственные SHA; статус merge/PR проверяется в GitHub, а не выводится из документации.

## Статус кандидатов персонажей

[Решение от 21.11.2026](docs/decisions/2026-11-21-human-male-base-v1.md): `HUMAN_MALE_BASE_V1` — `REVIEW_CLOSED / NOT_SELECTED`. Ревью закрыто, кандидат снят и **не принят как игровой ассет**. Его модель, риг, экспорт, замеры и результаты испытаний сохраняются как исторические материалы; технические измерения остаются в [историческом отчёте](docs/reports/CHARACTER_WORKSPACE_REVIEW.md). Решение не отменяет D95. Следующий кандидат начинается по новому заданию владельца, а состав нужных форм редактора требует его подтверждения.

## Текущая работа

- **Код задачи** `CUBEGAME-DSH-LOCAL-SETUP-03` ([поручение](docs/agents/DSH_LOCAL_SETUP_03.md)).
- **Ветка** `local/dsh-setup-20261121`, workspace `D:\Projects\CubeGame`.
- **Результат** `READY_FOR_OWNER_REVIEW` — локальная настройка DSH **не принята** владельцем.

Локальная задача покрывает: сохранение 9 навыков `.dsh/skills`, изоляцию инструментов другого проекта (`rogalik_env_check`, `rogalik_pixel_pipeline`) только в пресете `cubegame-dev` без удаления их из его собственного пресета, выборочный перенос `tools/harness` и новых документов из ревью-ветки, содержательный трёхсторонний свод `AGENTS.md`, `PROJECT_MEMORY.md`, `docs/ACTIVE_STAGE.md`, `docs/GDD.md`, `docs/ROADMAP.md` и контрактов персонажей, фактические Node/Git-проверки. Unity/ComfyUI/Blender/Tripo как часть документационной работы не запускаются. Статусы `PASS | PARTIAL | BLOCKED` выводятся только по фактическим проверкам.

## Роли и Git

- Владелец принимает продуктовые решения, визуал и merge. ChatGPT — проектирование, архитектура и ревью. **DeepSeek Harness и Codex — единственные назначаемые AI-исполнители.** Claude/Claude Code исключены из активного стека и из сравнения.
- GitHub — источник статуса. Перед задачей читать этот файл, [ACTIVE_STAGE](docs/ACTIVE_STAGE.md) и [AGENTS.md](AGENTS.md). Агент не выдаёт `READY_FOR_OWNER_REVIEW` за `ACCEPTED`.
- **Исторический контекст** (не действующие ветки): базы ревью `integration/m0-all` и `factory/work`, рабочие ветки `codex/character-production-contracts` и `codex/character-production-workspace`, [CubeGame PR #16](https://github.com/alfuwerce-art/CubeGame/pull/16), [Factoria PR #2](https://github.com/alfuwerce-art/factoria/pull/2). История экспериментов доступна через Git, но не определяет активные решения.

## AI harness — ревью 21.11.2026

По запросу владельца подготовлен **кандидат** разделённой обвязки. Исторический кандидат `review/harness-layering-20261121` развит в `review/ai-game-development-suite-20261121`; локальная рабочая ветка настройки — `local/dsh-setup-20261121`. Общий вход [Concept](docs/CONCEPT.md), метод [HARNESS_ARCHITECTURE](docs/agents/HARNESS_ARCHITECTURE.md), [HARNESS_EVALUATION](docs/agents/HARNESS_EVALUATION.md); локальная интеграция в [DEEPSEEK_HARNESS_SETUP](docs/agents/DEEPSEEK_HARNESS_SETUP.md). Skills, preflight и пример hook **не означают изменения установленного DSH**: нужны версии, проверка в локальном пресете, негативные тесты и решение владельца. GDD/игровые механики не менялись. Не возвращать закрытый конвейер.

## D96 — обобщение трёх подходов (кандидат на ревью)

21.11.2026 владелец поручил сохранить архитектуру документации из первого видео, Harness² из второго, Unreal scripting и словарь имён из третьего; подготовить skills/plugins для DeepSeek. В ветке `review/ai-game-development-suite-20261121` зафиксированы [D96](docs/decisions/D96-ai-harness-unreal-research.md), [сравнение](docs/agents/AI_WORKFLOW_COMPARISON.md), [skills](docs/agents/SKILLS_INDEX.md), [plugins](docs/agents/DSH_PLUGIN_EVALUATION.md), [Unreal spike](docs/research/UNREAL_SCRIPTING_SPIKE.md), [Art](docs/art/ART_DIRECTION.md), [Quality](docs/QUALITY_ATTRIBUTES.md), [Name Registry](docs/architecture/NAME_REGISTRY.md) и [Dependency Map](docs/architecture/DEPENDENCY_MAP.md). Игра остаётся Unity; Unreal-эксперимент требует отдельного разрешения. Factoria остаётся закрытой; никакой skill/plugin не считается установленным на Windows без фактической проверки. Официальное имя hook-bridge, если упоминается, не означает использование Claude.

## D97 — установленный DeepSeek Harness на Windows

DSH Desktop 0.2.2-rc.1, workspace `D:\Projects\CubeGame`, профиль `desktop`, preset `cubegame-dev`, модель `deepseek-official/deepseek-flash`; 9 проектных skills обнаружены. Владелец намеренно оставляет `danger-full-access` + `approval: never`; не менять права без его решения. Полный доступ не разрешает без отдельного задания трогать чужие проекты, секреты, удалять файлы, выполнять force-push или менять защищённые ветки. Требуется изоляция глобальных Rogalik-инструментов только для CubeGame, не нарушая работу другого проекта, и перенос проверок `tools/harness`. [D97](docs/decisions/D97-dsh-local-profile-configuration.md) · [локальное задание](docs/agents/DSH_LOCAL_SETUP_03.md).

## HISTORICAL — историческая доказательная база

Материалы ниже остаются в репозитории и **не удаляются**, но не являются действующими обязательствами, активным ТЗ или разрешением на работы.

- Отчёты и аудиты: [docs/reports/](docs/reports/), в том числе исторический пакет [REPOSITORY_CONSOLIDATION_FINAL](docs/reports/REPOSITORY_CONSOLIDATION_FINAL.md) (`READY_FOR_OWNER_REVIEW` на момент закрытия ревизии) и [CHARACTER_WORKSPACE_REVIEW](docs/reports/CHARACTER_WORKSPACE_REVIEW.md).
- Закрытые стадии: [M1_MODEL_ANIMATION_EVOLUTION_STAGE](docs/stages/M1_MODEL_ANIMATION_EVOLUTION_STAGE.md), [S05_ANIMATION_TRANSFER_PIPELINE](docs/stages/S05_ANIMATION_TRANSFER_PIPELINE.md).
- Архитектура закрытого конвейера: [UNIVERSAL_ASSET_ANIMATION_PIPELINE](docs/architecture/UNIVERSAL_ASSET_ANIMATION_PIPELINE.md), [UNIVERSAL_ENTITY_CONTRACT](docs/architecture/UNIVERSAL_ENTITY_CONTRACT.md), [PARAMETRIC_LOCOMOTION_SPEC](docs/architecture/PARAMETRIC_LOCOMOTION_SPEC.md), [CHARACTER_ASSET_HANDOFF](docs/architecture/CHARACTER_ASSET_HANDOFF.md).
- Производственные памятки: [PARAMETRIC_WALK_PLAYBOOK](docs/agents/PARAMETRIC_WALK_PLAYBOOK.md), [UNIVERSAL_TRANSFER_PLAYBOOK](docs/agents/UNIVERSAL_TRANSFER_PLAYBOOK.md).
- Решения и workflow: [D94](docs/decisions/D94-g3-humanoid-modular-appearance.md) (отменён как стратегия), [.github/workflows/character-docs.yml](.github/workflows/character-docs.yml), [решение по HUMAN_MALE_BASE_V1](docs/decisions/2026-11-21-human-male-base-v1.md) (закрытое ревью, кандидат снят).

## Обновление памяти

После явного решения владельца обновить факт и следующий шаг в этой памяти, записать дату и источник в реестре решений и синхронизировать GDD, Roadmap, активную задачу и AGENTS, если они затронуты. Технические доказательства, старые статусы и отклонённые кандидаты остаются в отчётах, решениях и Git — их не переписывать и не удалять.

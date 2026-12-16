# CubeGame — PROJECT MEMORY

- **Дата обновления:** 2026-12-16
- **Единственный рабочий репозиторий:** `alfuwerce-art/CubeGame`
- **Целевой движок игры:** Unreal Engine 5.9 — прямое поручение владельца [D98](docs/decisions/D98-ue59-target-engine-and-procedural-world.md); Unity-проект в корне репозитория сохраняется как источник проверенных наработок и не удаляется.
- **Действующее решение по производству:** [D95 — закрытие производственного конвейера](docs/decisions/D95-single-repository-close-model-pipeline.md)
- **Активная задача:** [UE59_WORLD_04](docs/stages/UE59_WORLD_04_STAGE.md) — доработка рельефа (провинции, долины, ослабление оврагов), оптимизация мешера мелких вокселей, стриминг, ветка `deepseek/dsh-hardening-02`, `READY_FOR_OWNER_REVIEW`; отчёт [UE59_WORLD_04_REPORT](docs/reports/UE59_WORLD_04_REPORT.md). Предыдущие итерации — [UE59_WORLD_03](docs/stages/UE59_WORLD_03_STAGE.md), [UE59_WORLD_02](docs/stages/UE59_WORLD_02_STAGE.md), [UE59_WORLD_01](docs/stages/UE59_WORLD_01_STAGE.md).

## UE 5.9 — доработка рельефа, чанков и оптимизация мелких вокселей (16.12.2026)

- Итерация `UE59_WORLD_04` (отчёт [UE59_WORLD_04_REPORT](docs/reports/UE59_WORLD_04_REPORT.md), стадия [UE59_WORLD_04_STAGE](docs/stages/UE59_WORLD_04_STAGE.md)): региональный селектор `Regional` (~500 м) плавно делит мир на провинции Lowland → Plain → Hills → Upland; добавлены сухие долины `Valley`, овраги ослаблены на равнинах и в низинах; `Mountain()` итерации 03 не менялся. Метрики `ReliefMetrics`: plain 0.106→0.334, hill 0.363→0.150, upland 0.090→0.136, lowland 0.310→0.280, valley 0→0.034, ravine 0.132→0.066, mountain_6km 0.0073 (3 seed), max_step_0.5m 1.97→0.96 м.
- Мешер: низкочастотный рельеф `ReliefBase` считается на 19×19 нативной сетке и билинейно интерполируется, точная микродеталь `MicroDetail` — на каждой рендер-колонке; `VoxelSubdiv` Sub 25/30/40: 36.7/50.2/90.2 мс против 81.1/119.0/203.3 мс в WORLD_03 (в 2.2–2.4 раза быстрее), 0 трещин, 0 висящих блоков. Стриминг: очередь и выбор готового меша при загрузке — по близости к игроку.
- Проверено фактически: UBT `Result: Succeeded`; 9/9 автотестов Success (`world04-tests-final.log`); живые туры 7 остановок × 9 размеров (100 … 3.33 uu), 63 скриншота в `docs/reports/media/ue59_world_04/`, на всех остановках `settled=1 pending=0 chunks=9`, 4 uu R1 — 9.23 млн вершин / 13.0 ГБ RAM тура, 3.33 uu R1 — 13.30 млн вершин / 17.6 ГБ RAM; исправлены высота камеры тура (нативные метры) и её сбивание на остановке 05.
- Не выполнено (замеры остановлены владельцем): полёты 10 с, длительное перемещение, проба коллизий и тур 2.5 uu в 04; для ориентира WORLD_03: 4 uu R1 — 8.69 мс avg, 8.9 ГБ RAM, 3.6 ГБ VRAM; 3.33 uu R1 — 15.48 мс, 12.1 ГБ RAM; 2.5 uu R0 — 6.97 мс, 8.3 ГБ RAM. Ветка `deepseek/dsh-hardening-02`, коммит `804a06d38b2f09cb087217ae3bca2fa16dfbed37` (запушен в `origin`, merge в `main` не выполнялся); окончательный размер вокселя — за владельцем.

## RUN‑02 — подбор готовых анимаций для женского манекена (28.11.2026)

- Владелец отклонил авторский женский набор `RUN02-FEMALE-LOCOMOTION`, ранее сохранённый локально в `.scratch/humanoid-run-02/preview`. Его техническая проверка остаётся историей. Этот кандидат не принят, его пакеты и резервные копии сохранены.
- Действующая задача для женского `SK_CG_Female_AnatomyReview` — подобрать **готовые** совместимые клипы ходьбы вперёд, бега вперёд, старта и остановки. Сначала проверить и сравнить циклы ходьбы и бега, затем подбирать согласованные переходы. Самостоятельное создание клипов в этой задаче не разрешено. Quaternius и Cube World остаются визуальными референсами.
- Первый кандидат для просмотра — единое семейство **Relaxed Walk / Relaxed Run** из локального Epic Game Animation Sample с клипами Start/Stop для обеих ног и Walk↔Run. Для сравнения — локальные циклы Walk 01 / Run 01 из 50 Female Animations и семейство Neutral из Epic Sample. До сравнения на женском риге выбор не принят.
- Использовать обновлённый `cubegame-rig-animation` и протокол из ветки `review/animation-quality-20261127` на `0da1b92`. Открывать изолированную мастерскую RUN‑02 и проверять фактический проект через MCP. Подбор и состояние диалога сохранены в локальном архиве `LocalArchives/RUN02-dialogue-2026-11-28.zip`.

## UE 5.9 — очень мелкие воксели и меньше гор (16.12.2026)

- Итерация `UE59_WORLD_03` (отчёт [UE59_WORLD_03_REPORT](docs/reports/UE59_WORLD_03_REPORT.md), стадия [UE59_WORLD_03_STAGE](docs/stages/UE59_WORLD_03_STAGE.md)): первый биом без пещер и висящих блоков (быстрый heightfield-мешер, `FloatingVoxels=0`, `OpenCaves=0`); `Sub ∈ 1..40` → 100…2.5 uu (добавлены 4 / 3.33 / 2.5 uu), дефолт сменён с 50 uu на **4 uu (Sub 25)** с авто-радиусом 1, для `Sub 30/40` авто-радиус 0 (один чанк); клавиши `1..7, 8/9/0`; горы сокращены (`Mountain()` smoothstep-порог 0.66 и ×0.5, upland-порог 0.70/0.16, амплитуды снижены; `mountain_6km` 0.045→0.007, `upland` 0.181→0.090, `max_step_0.5m` 2.19→1.97 м).
- Проверено фактически: UBT `Result: Succeeded`; 9/9 автотестов Success (Sub 25/30/40 в `VoxelSubdiv`, `ChunkSeams`, `NoFloatingVoxels`; горы редкие 0.007); туры 7 точек × 7 размеров (49 скриншотов в `docs/reports/media/ue59_world_03/`), `CUBE_REPRO_RESULT PASS`, один `terrain_hash=83D38363770ED02C`.
- Замеры полёта (seed 20261125, 1600×900, RTX 4060 Laptop 8 ГБ, 32 ГБ RAM): 4 uu R1 — avg 8.69 мс (~115 FPS), RAM 8.9 ГБ, VRAM 3.6 ГБ; 3.33 uu R1 — avg 15.48 мс (~65 FPS), RAM 12.1 ГБ (тур до 18.4 ГБ), пики 450–630 мс; 2.5 uu R0 — avg 6.97 мс, RAM 8.3 ГБ, VRAM 3.0 ГБ (R1 нежизнеспособен по VRAM/RAM). Практичный минимум на этой машине — 4 uu с радиусом 1; окончательный размер — за владельцем.
- Ограничения: ветер не начинался; модели/анимации/растительность не менялись; merge/push не выполнялись; сторонний `D:\CubeGame` и посторонние файлы не тронуты.

## UE 5.9 — мелкие воксели и рельеф (16.12.2026)

- Итерация `UE59_WORLD_02` (отчёт [UE59_WORLD_02_REPORT](docs/reports/UE59_WORLD_02_REPORT.md), стадия [UE59_WORLD_02_STAGE](docs/stages/UE59_WORLD_02_STAGE.md)): рендер-воксель подразбит на `Sub ∈ {1,2,4}` → 100/50/25 uu при неизменной форме мира (чанк 16×16 нативных метров, один `ACubeChunkActor` на чанк); добавлены слои рельефа (равнины, холмы, возвышенности, низины, овраги, горы, микродетали), шапка поверхности 2 м, вода в секции меша; `DestroyFarChunks` больше не ждёт `Future.Wait()` в `Tick`, бюджет загрузки 2.5 мс/8 чанков, `bUseAsyncCooking`, тур ждёт стриминг; точки расширения `ICubeVoxelEditSource`, `FCubeTerrainSample`, `MakePlacementRandom` (системы не реализованы).
- Проверено фактически: UBT `Result: Succeeded`; 7/7 автотестов `CubeGame.World.*` Success (`VoxelSubdiv`, `ChunkSeams` — 0 трещин, `ReliefMetrics` — все формы, max step 2.19 м); живые прогоны `-game` 100/50/25 uu: `CUBE_REPRO_RESULT PASS` ×3 (один `terrain_hash`), `CUBE_COLLISION_TRACE hit=1` ×3, тур 6 точек (18 скриншотов в `docs/reports/media/ue59_world_02/`).
- Замеры (seed 20261125, радиус 6, 1600×900, RTX 4060 Laptop): 100 uu — 0.33 млн вершин, ~303 FPS, RAM 2.8 ГБ; 50 uu — 1.33 млн вершин, ~300 FPS, RAM 3.8 ГБ, без скриншотов кадр при телепортах ≤ 11.6 мс; 25 uu — 5.38 млн вершин, RAM до 7.8 ГБ, сборка до 40.9 мс. Предложение агенту: 50 uu по умолчанию; окончательный размер — за владельцем.
- Ограничения: пики кадров 114–144 мс вызваны захватом скриншотов тура (`-CubeNoShots` это подтверждает), рост RAM на 25 uu не исследован, стенки оврагов до 2.19 м на 0.5 м, палитра насыщенная (унаследована). Node-harness не запускался (node недоступен в Git Bash).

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

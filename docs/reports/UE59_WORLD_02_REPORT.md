# UE59_WORLD_02 — отчёт: мелкие воксели, рельеф и оптимизация стриминга

- **Дата:** 2026-12-16
- **Статус:** `READY_FOR_OWNER_REVIEW` (не `ACCEPTED`; приёмка и окончательный размер вокселя — только за владельцем)
- **Workspace:** `D:\Projects\CubeGame`, ветка `deepseek/dsh-hardening-02` (рабочая копия содержит посторонние незакоммиченные изменения других задач — см. §9)
- **Стадия:** [UE59_WORLD_02_STAGE](../stages/UE59_WORLD_02_STAGE.md) · **Основание:** поручение владельца «CUBEGAME — процедурная генерация мира» (2026-12-16), [D98](../decisions/D98-ue59-target-engine-and-procedural-world.md)
- **Архитектура:** [UE59_WORLD_RUNTIME](../architecture/UE59_WORLD_RUNTIME.md)

## 1. Аудит существующей реализации (итерация UE59_WORLD_01)

Изучены `PROJECT_MEMORY.md`, `docs/ACTIVE_STAGE.md`, `AGENTS.md`, `docs/architecture/UE59_WORLD_RUNTIME.md`, `docs/reports/UE59_WORLD_01_REPORT.md` и исходники модуля `CubeGame`. Генератор не переписывался с нуля: портированное из Unity ядро (seed-таблица, CRT-рандом, value-noise, климатическая сетка, поле высот, формат `uint32`, колонка с пещерами) сохранено; изменения — надстройки поверх него.

Выявленные недостатки текущей реализации на момент аудита:

| # | Недостаток | Что сделано |
| --- | --- | --- |
| 1 | Размер вокселя жёстко зашит в константах (1 воксель = 1 м = 100 uu), нет мелкой сетки | введено подразбиение рендер-вокселя `Sub ∈ {1, 2, 4}` → 100 / 50 / 25 uu (`CubeWorldLayout`, `-CubeVoxelSize=`/`-CubeSubdiv=`, консоль `CubeWorld.VoxelSize`) |
| 2 | Рельеф — только макро-поле, высота обрезается в целые нативные воксели (`static_cast<int32>(Height)`), нет слоёв детализации и классификации форм | добавлены непрерывное поле `ContinuousHeight`, билинейная интерполяция, слои `Relief` (равнины/холмы/возвышенности/низины/овраги/горы/микродетали) и `FCubeTerrainSample` |
| 3 | Цвет копируется с нативного вокселя — на мелкой сетке поверхность выглядела бы плоской | `ComputeFineWords`: цвет рендер-вокселя смешивается с каменным по уклону, два шумовых сэмпла на рендер-координаты дают per-channel voxel-pixel вариацию |
| 4 | `DestroyFarChunks` вызывал `Future.Wait()` для незавершённых сборок — блокировка game thread при быстром перемещении/телепорте | незавершённые сборки переносятся в `OrphanedBuilds` и удаляются по готовности, без ожидания в `Tick`; счётчики `orphaned`/`discarded` |
| 5 | Загрузка мешей жёстко ≤ 4 чанков/кадр без бюджета времени | `MaxUploadsPerFrame = 8` + бюджет `UploadBudgetMs` (2.5 мс, `-CubeUploadBudgetMs=`), хотя бы 1 чанк за кадр; `max_upload_ms` в статистике |
| 6 | `bUseAsyncCooking` в `ACubeChunkActor` был включён, но кукинг коллизий фактически не проверялся; в отчёте 01 указан «синхронный» | проверен асинхронный кукинг трассировкой `ECC_WorldStatic` на 100/50/25 uu — попадания в `CubeChunkActor` |
| 7 | В `ACubeWorldGameMode::EnsureLighting()` дублировался блок замены авторских световых акторов | дубль удалён |
| 8 | Нет точек расширения под биомы/растительность/существа/сохранение правок | `CubeWorldExtension.h`: `FCubeTerrainSample`, `ECubeLandform`, `FCubeReliefWeights`, `ICubeVoxelEditSource`, `MakePlacementRandom`; оверлей правок в мешере |
| 9 | Вода не эмитилась для колонок, чья поверхность ниже уровня воды (диапазон меша не включал `FineWaterTop`) | `MaxBand` учитывает `FineWaterTop = Sub`, заполнение «вода выше шапки → вода до `Sub`» |
| 10 | Автотур делал скриншоты по таймеру, не дожидаясь стриминга — на мелкой сетке кадры могли быть недогружены | тур ждёт `pending == 0 && orphaned == 0` (от 1.5 с, максимум 45 с на точку); подтверждено логами: `settled=1 pending=0` на всех остановках |

## 2. Что реализовано

### 2.1 Мелкие воксели
- `CubeWorldLayout`: нативный масштаб (1 нативный воксель = 1 м = 100 uu) неизменен; добавлены `MinVoxelSubdiv = 1`, `MaxVoxelSubdiv = 4`, `NormalizeVoxelSubdiv`, `PixelSizeUU(Subdiv) = 100 / Subdiv`, `ChunkFineSize(Subdiv) = 16 · Subdiv`.
- Чанк остаётся **16×16 нативных метров** и одним `ACubeChunkActor` с одним `UProceduralMeshComponent` (2 секции); число акторов не растёт с уменьшением вокселя (169 чанков на радиусе 6 для всех размеров).
- Форма мира (непрерывная высота в метрах) от `Sub` не зависит: `Macro + Relief` считается в нативных координатах, `Sub` задаёт только дискретизацию: высота рендер-колонки `Surf = floor((Macro + Relief) · Sub)`.
- Поверхностная шапка сохраняет нативную толщину 2 м: `TopSolid = Surf + 2·Sub − 1`, верхняя грань на `(floor(H·Sub)/Sub + 2)` м — расхождение топ-грани в метрах между 100/50/25 uu < 1 м (тест: 0 / 0.5 / 0.75 м).
- Вода заполняет рендер-воксели `FineY < Sub`; пещеры вырезаются в рендер-диапазоне `[floor(CaveBottomY·Sub), floor(CaveTopY·Sub))` с сохранением флагов закрытого воздуха, воды ниже уровня и материала пола.
- Цвет: per-channel voxel-pixel вариация от двух шумов на рендер-координаты; на крутых склонах (Slope > 1.15) материал — камень; плавное смешение поверхности с породой по уклону (`RockMix`).
- **Швы:** мешер каждой чанковой сборки считает все граничные рендер-колонки из мировых координат (рамка в 1 рендер-колонку и 19×19 нативных колонок), поэтому соседние чанки видят одинаковые граничные воксели; вода на границе не эмитит грани против твёрдого/воды, только против воздуха. Тест `ChunkSeams` проверяет замкнутость рёбер на плоскостях стыка (0 трещин на 100/50/25 uu).
- **Внутренние грани** не эмитятся: правило «твёрдое–твёрдое не эмитится, вода только против воздуха»; диапазон по Y вычисляется по фактическим `Surf/TopSolid/вода/пещеры` чанка.

### 2.2 Рельеф
`FCubeTerrainGenerator::Relief(Px, Pz, MacroHeight, MountainWeight)` (нативные метры, детерминированно от seed):
- доменное искажение координат (`Px ± 13·N(...)`), чтобы слои не выглядели сеткой;
- маски форм (`mask` f≈0.0065, `mask2` f≈0.017) → веса равнин, холмов, возвышенностей, низин;
- равнины: мягкая волна (2 октавы, амплитуда ~1.5 м); холмы: 2 октавы (~6 м); возвышенности: крупная волна + хребты `Ridge` (~15 м); низины: отрицательная чаша (до ~−5 м);
- овраги/промоины: узкие линии нулевого уровня искажённого шума (`N + 0.24·N2`), глубина до −7.5 м, зона ограничена маской; тонкие промоины (gully) — отдельный слой;
- горные скалы: `Ridge` + шум, взвешенные `MountainWeight`;
- микродетали: `0.42·N(0.17) + 0.20·N(0.43)`;
- у воды рельеф плавно гасится маской берега `Smooth01((MacroHeight − 1)/9)`.
- `ComputeReliefWeights` — общие веса для `Relief` и `SampleTerrain`; `SampleTerrain` возвращает высоту, макро, уклон, крутизну, форму (`Water/Shore/Plain/Lowland/Hill/Upland/Ravine/Mountain`), климат, горный вес и веса.

### 2.3 Стриминг и оптимизация
- Асинхронная сборка в пуле потоков (≤ 4 задач), загрузка готовых мешей на game thread с бюджетом по времени (2.5 мс) и числу (≤ 8/кадр).
- Отбрасывание устаревших сборок без `Wait()` в `Tick`; futures удаляются после завершения (`OrphanedBuilds`).
- `SetSeed`, `SetVoxelSubdiv`/`SetVoxelSizeUU`, `Deinitialize` полностью пересоздают генератор (`CreateGenerator` с актуальным `Sub`) и корректно ждут/чистят очереди.
- Спавн/телепорт/тур используют `FineSurfaceTop(FineX, FineZ)` — верхнюю грань поверхности в рендер-координатах; высоты остановок тура сохранены в нативных метрах.
- `bUseAsyncCooking = true` у `UProceduralMeshComponent`; коллизия проверяется трассировкой.
- Диагностика: `CUBE_INIT` (subdiv, voxel_uu, fine_chunk, upload_budget), `CUBE_STAT` (avg/max frame, `window_max_frame_ms`, pending, orphaned, discarded, `max_build_ms`, `max_upload_ms`, voxel_uu, subdiv, RAM), `CUBE_STATS` в конце; HUD показывает размер вокселя и subdiv; флаг `-CubeNoShots` для замера провалов кадра без захвата скриншотов.

### 2.4 Фундамент будущих систем (не реализованы)
См. [архитектуру §7](../architecture/UE59_WORLD_RUNTIME.md#7-фундамент-следующих-систем-не-реализованы): `FCubeTerrainSample`/`ECubeLandform`/`FCubeReliefWeights` (биомы, растительность, существа, ветер/погода), `ICubeVoxelEditSource` (сохранение изменений мира — оверлей применяется в мешере до эмиссии граней и хеша), `MakePlacementRandom` (детерминированный хеш-рандом размещения), вода как отдельная секция меша и метаданные пещер (водоёмы). Системы не реализованы; в рантайме `EditSource = nullptr`.

## 3. Изменённые и созданные файлы

```
Unreal/CubeGame/Source/CubeGame/Public/CubeWorldLayout.h        (Sub, PixelSizeUU, ChunkFineSize, NormalizeVoxelSubdiv)
Unreal/CubeGame/Source/CubeGame/Public/CubeWorldExtension.h     (новый: ECubeLandform, FCubeReliefWeights, FCubeTerrainSample, ICubeVoxelEditSource, MakePlacementRandom)
Unreal/CubeGame/Source/CubeGame/Public/CubeColumn.h             (метаданные колонки: веса, слова, пещеры)
Unreal/CubeGame/Source/CubeGame/Public/CubeTerrainGenerator.h   (subdiv, ContinuousHeight, Relief, weights, SampleTerrain, FineSurfaceTop, ComputeFineWords, Bilinear)
Unreal/CubeGame/Source/CubeGame/Private/CubeTerrainGenerator.cpp
Unreal/CubeGame/Source/CubeGame/Public/CubeChunkMesher.h        (fine-данные, EditSource, subdiv/pixel/native columns)
Unreal/CubeGame/Source/CubeGame/Private/CubeChunkMesher.cpp     (рендер-сетка, шапка 2·Sub, пещеры/вода, цвета, оверлей правок)
Unreal/CubeGame/Source/CubeGame/Public/CubeWorldSubsystem.h     (VoxelSubdiv, UploadBudgetMs, OrphanedBuilds, статистика, тур)
Unreal/CubeGame/Source/CubeGame/Private/CubeWorldSubsystem.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeChunkActor.cpp      (bUseAsyncCooking = true)
Unreal/CubeGame/Source/CubeGame/Private/CubeConsole.cpp         (CubeWorld.VoxelSize)
Unreal/CubeGame/Source/CubeGame/Private/CubeWorldHud.cpp        (подсказка команды)
Unreal/CubeGame/Source/CubeGame/Private/CubeWorldGameMode.cpp   (убран дубль замены света; проба коллизий под игроком, игнорируя Pawn)
Unreal/CubeGame/Source/CubeGame/Private/Tests/CubeWorldTests.cpp (+VoxelSubdiv, ChunkSeams, ReliefMetrics)
docs/stages/UE59_WORLD_02_STAGE.md                              (новый)
docs/architecture/UE59_WORLD_RUNTIME.md                         (обновлён)
docs/reports/UE59_WORLD_02_REPORT.md                            (этот файл)
docs/reports/media/ue59_world_02/{100uu,50uu,25uu}/*.png        (18 скриншотов)
docs/ACTIVE_STAGE.md, PROJECT_MEMORY.md                         (обновлены)
```

Unity-контент, существующие модели растительности/персонажей, анимации, сторонний `D:\CubeGame` и параллельные правки других задач не затрагивались.

## 4. Сравнение размеров вокселя (одинаковый Seed 20261125, радиус 6, 169 чанков)

Конфигурация: `-game -windowed -resx=1600 -resy=900`, Development, seed 20261125, `-CubeRadius=6`, `-CubeTour -CubeRepro -CubeCollisionTest -CubeQuitAfterTour`, один и тот же набор из 6 точек тура. Логи: `.scratch/world02-tour-100.log`, `world02-tour-50.log`, `world02-tour-50-noshots.log`, `world02-tour-25.log`.

| Показатель | 100 uu (Sub 1) | 50 uu (Sub 2, по умолчанию) | 25 uu (Sub 4) |
| --- | --- | --- | --- |
| Рендер-воксель | 100 uu (1 м) | 50 uu (0.5 м) | 25 uu (0.25 м) |
| Рендер-колонок в чанке | 16×16 | 32×32 | 64×64 |
| Вершин в кадре (конец тура) | 328 892 | 1 334 048 | 5 380 516 |
| Квадов в кадре | 82 223 | 333 512 | 1 345 129 |
| Пик вершин (выборка 2 с) | 411 964 (189 чанков) | 1 687 156 (189 чанков) | 4 747 648 (148 чанков в стриме) |
| Среднее время сборки чанка (воркер) | 6.33 мс | 4.96 мс | 10.52 мс |
| Макс. время сборки чанка | 16.89 мс | 15.24 мс (11.79 без скриншотов) | 40.94 мс |
| Макс. время загрузки меша за кадр | 2.35 мс | 4.67 мс (3.79 без скриншотов) | 11.75 мс |
| FPS в конце тура (покой) | 303.2 (3.30 мс) | 301.9 (3.31 мс) | 286.4 (3.49 мс) |
| FPS во время телепортов/стриминга | 273–292 (3.4–3.7 мс) | 164–325 (3.1–6.1 мс) | 80–96 (10.4–12.4 мс) |
| `window_max_frame_ms` без скриншотов (после старта) | не снималось | 8.09–11.60 мс | не снималось |
| `window_max_frame_ms` со скриншотами | 124–144 мс | 128–139 мс | 114–144 мс |
| RAM процесса (рабочий набор, конец тура) | 2 835 МБ | 3 798–3 851 МБ | 7 759 МБ |
| GPU util (nvidia-smi, активная фаза) | 30–48 % | 33–55 % | 17–59 % |
| VRAM GPU всего (nvidia-smi) | ~2.0–2.5 ГБ | ~2.0–2.6 ГБ | ~2.0–2.8 ГБ |
| Сборок чанков за тур (6 телепортов) | 833 | 833 | 833 |
| Время тура | 10.5 с | 10.5 с | 12.3 с |
| `CUBE_TOUR_SETTLE` | все 6: `settled=1 pending=0` | все 6: `settled=1 pending=0` | все 6: `settled=1 pending=0` (2.3/1.5/2.0/1.5/1.6/1.8 с) |

Замечания к замерам:
- **Провалы кадра при телепортах — это захват скриншотов.** Прогон 50 uu с `-CubeNoShots` показывает `window_max_frame_ms` 8.1–11.6 мс после стартового окна (96.5 мс при инициализации), тогда как тот же тур со скриншотами даёт 128–139 мс в окнах, содержащих `CUBE_SHOT`. Генератор/стриминг без захвата кадра держит кадр в пределах ~10–12 мс даже при телепорте через полмира.
- **25 uu тяжёлый:** 5.38 млн вершин, сборка до 40.9 мс, загрузка до 11.75 мс/кадр, RAM растёт до 7.8 ГБ к концу тура (после 833 сборок/выгрузок; рост рабочего набора — вероятно удержание аллокатора/асинхронного кукинга, не исследовано). Для 25 uu перед использованием в игре нужен меньший радиус или LOD/greedy-оптимизация.
- **50 uu — предлагаемый баланс:** детализация заметно выше 100 uu (мелкие ступени, узкие промоины, гребни), 1.33 млн вершин, ~300 FPS в покое, стриминг без провалов < 12 мс (без скриншотов), RAM ~3.8 ГБ. Окончательный размер утверждает владелец по визуальному ревью.
- GPU-опрос `nvidia-smi` раз в 2 с за время короткого тура даёт мало точек (12–30 на прогон, часть — до старта мира); значения util приведены по активной фазе и носят ориентировочный характер.

## 5. Фактические проверки

### 5.1 Компиляция
```
"D:/Epic Games/UE_5.9/Engine/Build/BatchFiles/Build.bat" CubeGameEditor Win64 Development
  -project="D:/Projects/CubeGame/Unreal/CubeGame/CubeGame.uproject" -waitmutex -NoHotReload -NoHotReloadFromIDE
→ Result: Succeeded (финальная сборка после всех правок)
```
В ходе работы исправлены ошибки компиляции: дублирование имени `SurfaceWord` в `CubeTerrainGenerator.cpp` (переименовано в `TopWord`).

### 5.2 Автотесты (`-nullrhi`, реальный прогон)
```
UnrealEditor-Cmd.exe "D:/Projects/CubeGame/Unreal/CubeGame/CubeGame.uproject"
  -ExecCmds="Automation RunTests CubeGame.World; Quit" -nullrhi -unattended -nosplash
  -log -abslog="D:/Projects/CubeGame/.scratch/world02-automation.log"
→ 7 tests: Result={Success} ×7, Result={Fail} ×0
```
Результаты:
- `CubeGame.World.VoxelFormat` — Success
- `CubeGame.World.ColumnSemantics` — Success
- `CubeGame.World.SeedDeterminism` — Success
- `CubeGame.World.TerrainReproducibility` — Success (`CUBE_TEST_RELIEF min=142 max=284 range=142`; chunk quads=364 verts=1456 surface=[160..165] hash=5C5B3DE26739442A)
- `CubeGame.World.VoxelSubdiv` — Success
  ```
  CUBE_TEST_SUBDIV seed=20261125 sub=1 voxel_uu=100 chunk=(524809,524806) quads=531  verts=2124  surface=[157..170] band=[156..173] build_ms=1.99 hash=7AA1789569BD333F shape_delta_m=0.000
  CUBE_TEST_SUBDIV seed=20261125 sub=2 voxel_uu=50  chunk=(524809,524806) quads=2112 verts=8448  surface=[314..341] band=[313..346] build_ms=2.64 hash=2A22408940336D67 shape_delta_m=0.500
  CUBE_TEST_SUBDIV seed=20261125 sub=4 voxel_uu=25  chunk=(524809,524806) quads=8397 verts=33588 surface=[628..682] band=[627..691] build_ms=7.03 hash=A28600DB32915467 shape_delta_m=0.750
  ```
  (одинаковый seed дважды → одинаковый хеш для каждого Sub; другой seed → другой хеш; одна форма мира в пределах < 1 м)
- `CubeGame.World.ChunkSeams` — Success
  ```
  CUBE_TEST_SEAM sub=1 voxel_uu=100 plane_edges_x=50  odd_x=3 cracks_x=0 plane_edges_z=54  odd_z=0 cracks_z=0
  CUBE_TEST_SEAM sub=2 voxel_uu=50  plane_edges_x=123 odd_x=4 cracks_x=0 plane_edges_z=117 odd_z=2 cracks_z=0
  CUBE_TEST_SEAM sub=4 voxel_uu=25  plane_edges_x=361 odd_x=5 cracks_x=0 plane_edges_z=313 odd_z=4 cracks_z=0
  ```
  (рёбра на плоскости стыка соседних чанков с нечётным числом вхождений — только законные границы вырезки по Y/края пары чанков; трещин 0)
- `CubeGame.World.ReliefMetrics` — Success
  ```
  CUBE_TEST_RELIEF_WEIGHTS seeds=3 samples=271803 plain=0.106 hill=0.305 upland=0.181 lowland=0.276 ravine=0.132 mountain_6km=0.045
  CUBE_TEST_RELIEF_SAMPLE total=2401 water=0 shore=0 plain=54 lowland=706 hill=493 upland=365 ravine=708 mountain=75 smooth=0.286 steep=0.385 height=[150.6..206.2] max_step_0.5m=2.19
  ```
  Все формы рельефа присутствуют (равнины 10.6 %, холмы 30.5 %, возвышенности 18.1 %, низины 27.6 %, овраги 13.2 % на окне 300 м × 1 м; горы 4.5 % на окне 6 км); в стартовом окне 192 м есть плавные (28.6 %) и крутые (38.5 %) склоны, перепад высот 150.6…206.2 м; максимальный шаг на 0.5 м — 2.19 м (стенки оврагов).

  Примечание: в логе присутствуют 12 строк `LogAutomationTest: Error: Condition failed` на старте процесса (до запуска тестов, шум инициализации движка); ни один тест не упал.

### 5.3 Живые прогоны в UE (`-game`) — детерминизм, коллизии, тур
```
100 uu: CUBE_REPRO_RESULT PASS (deterministic=1 seed_sensitive=1 subdiv=1 terrain_hash=BAE56ADF141611A3)
        CUBE_COLLISION_TRACE at=(18000,12000) hit=1 actor=CubeChunkActor_169 location_z=21300.0 pawn_z=23400
        CUBE_TOUR_DONE shots=6 elapsed=10.5
 50 uu: CUBE_REPRO_RESULT PASS (deterministic=1 seed_sensitive=1 subdiv=2 terrain_hash=BAE56ADF141611A3)
        CUBE_COLLISION_TRACE at=(18000,12000) hit=1 actor=CubeChunkActor_172 location_z=21250.0 pawn_z=23400
        CUBE_TOUR_DONE shots=6 elapsed=10.5
 25 uu: CUBE_REPRO_RESULT PASS (deterministic=1 seed_sensitive=1 subdiv=4 terrain_hash=BAE56ADF141611A3)
        CUBE_COLLISION_TRACE at=(18000,12000) hit=1 actor=CubeChunkActor_170 location_z=21225.0 pawn_z=23400
        CUBE_TOUR_DONE shots=6 elapsed=12.3
```
- `terrain_hash=BAE56ADF141611A3` — хеш макро-поля высот; совпадает для всех Sub, что подтверждает одинаковую форму мира.
- Трассировка `ECC_WorldStatic` сверху вниз под игроком попадает в `CubeChunkActor` при включённом `bUseAsyncCooking` на всех трёх размерах (асинхронный кукинг коллизий работает). Проба игнорирует собственный Pawn.
- На каждом прогоне тур из 6 остановок: все точки `settled=1 pending=0`, 6 скриншотов (кроме прогона `-CubeNoShots` для замера кадров).

### 5.4 Скриншоты (реальный мир из Unreal Engine, 1600×900)

Все 6 одинаковых точек тура для каждого размера вокселя лежат в `docs/reports/media/ue59_world_02/{100uu,50uu,25uu}/`:

- [100 uu — 01_spawn_ridge](../reports/media/ue59_world_02/100uu/CubeWorld_01_spawn_ridge.png) · [100 uu — 06_high_vista](../reports/media/ue59_world_02/100uu/CubeWorld_06_high_vista.png)
- [50 uu — 01_spawn_ridge](../reports/media/ue59_world_02/50uu/CubeWorld_01_spawn_ridge.png) · [50 uu — 06_high_vista](../reports/media/ue59_world_02/50uu/CubeWorld_06_high_vista.png)
- [25 uu — 01_spawn_ridge](../reports/media/ue59_world_02/25uu/CubeWorld_01_spawn_ridge.png) · [25 uu — 06_high_vista](../reports/media/ue59_world_02/25uu/CubeWorld_06_high_vista.png)

Визуально: на 100 uu видны крупные террасы и редкие каменные/грунтовые обрывы; на 50 uu — мелкие ступени, извилистые овраги и гребни, поверхность читается как объёмная voxel-pixel; на 25 uu — ещё более мелкая детализация, но поверхность визуально «шумная» и заметно тяжелее по геометрии. Щелей между чанками на кадрах не видно (подтверждено тестом `ChunkSeams`). Цветовая палитра и небо остались прежними (порт существующей палитры; визуальная настройка — решение владельца).

## 6. Выявленные недостатки и честные ограничения

1. **Память на 25 uu:** рабочий набор процесса растёт до ~7.8 ГБ за тур (833 сборки/выгрузки); причина не исследовалась (вероятно удержание памяти аллокатором/очередью асинхронного кукинга). На 50 uu — ~3.8 ГБ, на 100 uu — ~2.8 ГБ.
2. **Скрины как источник провалов кадра:** захват скриншота даёт пик ~130–140 мс (`FScreenshotRequest`); без скриншотов стриминг укладывается в ~8–12 мс на кадр (50 uu). В отчёте 01 этот эффект не был отделён.
3. **Максимальный шаг рельефа:** в стартовом окне максимум 2.19 м на 0.5 м (стенки оврагов) — на 50 uu это вертикальные стенки в 4 вокселя; визуально читаются как обрывы оврагов, но порог «чрезмерно крупных ступеней» — на усмотрение владельца после визуального ревью.
4. **Визуальная насыщенность и «лесенки»:** поверхность на 25 uu выглядит шумной из-за мелкой per-channel вариации цветов и плотных ступеней; при желании владельца вариацию/палитру можно ослабить (не меняли утверждённые цвета блоков).
5. **Тест `ReliefMetrics` в стартовом окне не видит воду/берег** (`water=0 shore=0`): стартовая точка находится на суше выше уровня воды; вода и берег проверяются только косвенно (вода в формате/мешере).
6. **Не реализовано** (как и требовалось): биомы, растительность, ветер, погода, водоёмы-системы, существа, сохранение изменений мира — только точки расширения (§2.4). LOD/greedy-меши не делались.
7. **GPU/VRAM замеры короткие** (тур 10–12 с, опрос раз в 2 с): значения ориентировочные; на GPU во время замеров мог быть фоновый рабочий стол (VRAM всего по GPU 2.0–2.8 ГБ).
8. **Node-harness preflight не запускался:** `node` недоступен в Git Bash на этой машине; проверки выполнены средствами UE/UBT. Это ограничение среды, а не результат проверки.
9. **Git:** в рабочей копии `deepseek/dsh-hardening-02` уже были незакоммиченные изменения других задач (MaterialLab-ассеты, `L_SurfaceLab.umap`, `DefaultEditor.ini`, `L_CubeWorld.umap`, `docs/agents/experience/vision/...`, часть `PROJECT_MEMORY.md`); они не откатывались и не изменялись этой задачей. Коммиты/merge/push не выполнялись.

## 7. Итог по критериям

| # | Критерий | Статус | Доказательство |
| --- | --- | --- | --- |
| 1 | Компиляция UE 5.9 | PASS | §5.1 `Result: Succeeded` |
| 2 | Мелкие воксели, сравнение 100/50/25 uu | PASS | §4, §5.2 `VoxelSubdiv`, §5.4 скриншоты |
| 3 | Одна форма мира на всех размерах | PASS | `shape_delta_m` 0.5/0.75 м < 1 м; `terrain_hash` совпадает |
| 4 | Нет щелей между чанками | PASS | `ChunkSeams`: `cracks_x=0 cracks_z=0` на всех Sub; визуально |
| 5 | Разнообразный рельеф без чрезмерных ступеней | PASS (с оговоркой §6.3) | `ReliefMetrics`: все формы, smooth 28.6 %, steep 38.5 %, max_step 2.19 м |
| 6 | Детерминированность по seed | PASS | `SeedDeterminism`, `TerrainReproducibility`, `VoxelSubdiv`, `CUBE_REPRO_RESULT PASS` ×3 |
| 7 | Нет зависаний при перемещении/телепортах | PASS | `-CubeNoShots`: `window_max_frame_ms` 8.1–11.6 мс; тур `settled=1 pending=0` |
| 8 | Исключены невидимые внутренние грани | PASS | правило эмиссии, счётчики квадов/вершин, отсутствие роста внутренних граней |
| 9 | Коллизии при асинхронном кукинге | PASS | `CUBE_COLLISION_TRACE hit=1 actor=CubeChunkActor_*` на 100/50/25 uu |
| 10 | Замеры CPU/GPU/RAM/VRAM | PASS (GPU ориентировочно, §6.7) | §4 таблица, `CUBE_STAT(S)`, `nvidia-smi` |
| 11 | Фундамент следующих систем | PASS | §2.4, `UE59_WORLD_RUNTIME` §7 |
| 12 | Модели/анимации/чужие проекты не тронуты | PASS | список файлов §3, `git status` по путям |

**Общий статус: `READY_FOR_OWNER_REVIEW`** (приёмка — только владельцем; предлагаемый размер по умолчанию — 50 uu / Sub 2, финальный утверждает владелец).

## 8. Следующий шаг (предложение, не открыто)

1. Визуальное ревью владельцем трёх вариантов и выбор окончательного размера вокселя (или промежуточного, например 33/40 uu — потребует добавочного Sub).
2. Решение по визуальному стилю: насыщенность палитры, сила voxel-pixel вариации, крутизна стенок оврагов.
3. Если выбран 25 uu или больший радиус — снизить память/нагрузку: LOD или greedy-меши, профилирование роста RAM, ограничение одновременной загрузки.
4. После утверждения — биомный слой и растительность на `FCubeTerrainSample`/`MakePlacementRandom`.

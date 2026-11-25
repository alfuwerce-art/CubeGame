# UE59_WORLD_01 — отчёт: первый процедурный мир CubeGame в Unreal Engine 5.9

- **Дата:** 2026-11-25
- **Статус:** `READY_FOR_OWNER_REVIEW` (не `ACCEPTED`; приёмка — только владельцем)
- **Ветка:** `deepseek/ue59-procedural-world`, worktree `D:\Projects\CubeGame`
- **Стадия:** [UE59_WORLD_01_STAGE](../stages/UE59_WORLD_01_STAGE.md) · **Основание:** [D98](../decisions/D98-ue59-target-engine-and-procedural-world.md)
- **Архитектура:** [UE59_WORLD_RUNTIME](../architecture/UE59_WORLD_RUNTIME.md)

## 1. Что реализовано

1. **UE 5.9 проект в репозитории** `Unreal/CubeGame/CubeGame.uproject` — модуль `CubeGame` (C++, runtime), конфиги, редакторский скрипт контента, карта-оболочка `L_CubeWorld`, материалы `M_CubeVertexColor` (vertex colour → BaseColor, two-sided) и `M_CubeWater` (translucent).
2. **Порт проверенного ядра генерации CubeGame** (Unity-код проекта, не новая генерация):
   - `CubeNoise.h` — value-noise с cos-интерполяцией (1:1 с `AlphaNoise.cs`);
   - `CubeRandom.h` — CRT `rand` и таблица seed-слотов (1:1 с `AlphaCrtRandom.cs` / `AlphaWorldSeeds.cs`);
   - `CubeClimateGrid` — климатическая сетка регионов (1:1 с `AlphaClimateGrid.cs`);
   - `CubeTerrainGenerator` — base height, mountain mask, веса размещения, температура/влажность/rare, генерация колонки с пещерами и водой (порт `AlphaTerrainGenerator.cs` + `AlphaZoneGenerator.cs`, landmark-free путь);
   - `CubeColumn` / `CubeVoxel` — существующий формат блоков `uint32` (RGB + материал/флаги) и разрежённая колонка (1:1 с `VoxelColumn.cs`);
   - `CubeColors` — палитра grass/soil/rock/cold/dry/ice/surface (1:1 с `AlphaColors.cs`).
3. **Чанковый рантайм UE**: `FCubeChunkMesher` (грани между твёрдым/пустым, вершинные цвета, отдельная секция воды), `ACubeChunkActor` (один актор и один `UProceduralMeshComponent` на чанк 16×16 вокселей, комплексная коллизия), `UCubeWorldSubsystem` (асинхронная генерация в пуле потоков, стриминг радиусом в чанках, бюджет загрузки, уничтожение дальних чанков, диагностика, тур камеры, проверка детерминизма).
4. **Временный Pawn для проверки мира** `ACubeDebugPawn` (WASD/QE/мышь, ускорение Shift, коллизия), GameMode `ACubeWorldGameMode` (создаёт динамическое освещение, пост-процесс, туман, HUD), HUD со счётчиками.
5. **Диагностика и воспроизводимость**: консольные команды `CubeWorld.Seed / Radius / Goto / Stats / Repro / Shot / Tour / Speed`, автоматический тур из 6 точек со скриншотами (`-CubeTour`), проверка детерминизма (`-CubeRepro`), пробы `-CubeProbe`, `-CubeNoAtmosphere`, `-CubeCollisionTest`.
6. **Автотесты**: `CubeGame.World.VoxelFormat`, `ColumnSemantics`, `SeedDeterminism`, `TerrainReproducibility`.

## 2. Изменённые и созданные файлы

```
.gitignore                                       (+ правила сборки UE)
AGENTS.md                                        (целевой движок UE 5.9 по D98)
docs/ACTIVE_STAGE.md                             (действующая стадия UE59_WORLD_01)
docs/decisions/D98-ue59-target-engine-and-procedural-world.md        (новый)
docs/stages/UE59_WORLD_01_STAGE.md                                   (новый)
docs/architecture/UE59_WORLD_RUNTIME.md                              (новый)
docs/reports/UE59_WORLD_01_REPORT.md                                 (этот файл)
docs/reports/media/ue59_world_01/*.png                               (6 скриншотов из движка)
PROJECT_MEMORY.md                                (активная задача и движок)
Unreal/CubeGame/CubeGame.uproject
Unreal/CubeGame/Config/{DefaultEngine,DefaultGame,DefaultInput}.ini
Unreal/CubeGame/Source/CubeGame.Target.cs
Unreal/CubeGame/Source/CubeGameEditor.Target.cs
Unreal/CubeGame/Source/CubeGame/CubeGame.Build.cs
Unreal/CubeGame/Source/CubeGame/Private/CubeGameModule.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeSeedTable.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeClimateGrid.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeColors.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeTerrainGenerator.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeChunkMesher.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeChunkActor.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeWorldSubsystem.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeDebugPawn.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeWorldGameMode.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeWorldHud.cpp
Unreal/CubeGame/Source/CubeGame/Private/CubeConsole.cpp
Unreal/CubeGame/Source/CubeGame/Private/Tests/CubeWorldTests.cpp
Unreal/CubeGame/Source/CubeGame/Public/*.h                (11 заголовков модуля)
Unreal/CubeGame/Tools/create_world_content.py
Unreal/CubeGame/Content/CubeGame/{Materials,Maps}/*      (материалы и карта)
```

Параллельные системы не затронуты: Unity-проект в корне репозитория не менялся, сторонний UE-проект `D:\CubeGame` и его контент не менялись.

## 3. Использованные наработки и инструменты

- Существующая генерация мира CubeGame (Unity-рантайм, ветка `local/dsh-setup-20261121`/HEAD репозитория) — прямые порты, перечисленные в §1 и в [архитектуре](../architecture/UE59_WORLD_RUNTIME.md#1-что-переносится-и-откуда).
- Ветки `claude/g2-world-foundation` и `claude/g2-1-content-binding` — прочитаны: содержат CubeGame-слой контента (биомные конверты, растительность, структуры) поверх того же Alpha-порта. **Не переносились** в этой итерации: биомы/контент — следующий этап по утверждённому списку GDD; ветки не мержились.
- Unreal Editor 5.9.0-60738873, Windows 11, MSVC 14.52.37029 (Visual Studio 18 Community), UBT/UHT.
- MCP Unreal подключён к параллельному редактору (`D:\CubeGame`) и для этой задачи не использовался, чтобы не вмешиваться в чужую сессию; проверки выполнялись через `UnrealEditor.exe -game`, commandlet-скрипты и UBT.

## 4. Технические решения и обоснование

| Решение | Обоснование |
| --- | --- |
| Генерация — чистый C++ без `UObject` | Детерминизм и вызов с любого потока; тот же код работает в тестах и в рантайме |
| Один актор + один `UProceduralMeshComponent` на чанк 16×16 | Требование «не создавать актор на каждый воксель»; 169–325 компонентов вместо десятков тысяч акторов |
| Порт формата `uint32` (RGB + материал/флаги) и палитры | Прямое использование существующих блоков проекта, а не новый формат |
| Асинхронная генерация в пуле потоков, загрузка мешей на game thread (≤4/кадр) | Сборка чанка ~4 мс; вынос из кадра сохраняет 3.6–4.1 мс кадра в среднем |
| Стриминг радиусом в чанках (по умолчанию 6, в замерах 8) | Простая и проверяемая модель; 289 чанков укладываются в бюджет VRAM на целевой ноутбук |
| Двусторонний vertex-colour материал | Гарантирует видимость граней при любой ориентации камеры и упрощает отладку; односторонний вариант — оптимизация следующей итерации |
| Освещение создаётся кодом в GameMode | Авторские light-акторы, сохранённые из commandlet, не давали вклада в полностью динамический мир; код-путь воспроизводим в editor/PIE/packaged |
| Комплексная коллизия как простая + синхронный кукинг | Проверено трассировкой: попадание в `CubeChunkActor` на z=17400 |

## 5. Фактические проверки

### 5.1 Компиляция

```
"D:\Epic Games\UE_5.9\Engine\Build\BatchFiles\Build.bat" CubeGameEditor Win64 Development
  -project="D:\Projects\CubeGame\Unreal\CubeGame\CubeGame.uproject" -waitmutex -NoHotReload -NoHotReloadFromIDE
→ Result: Succeeded
```

Замечание: сборка в общей среде блокируется активной Live Coding сессией другого редактора; использован документированный флаг UBT `-NoHotReloadFromIDE` (не ослабляет безопасность и не меняет чужой проект).

### 5.2 Автотесты (реальный прогон, `-nullrhi`)

```
UnrealEditor-Cmd.exe CubeGame.uproject -ExecCmds="Automation RunTests CubeGame.World" -nullrhi -unattended
→ 4 tests performed, все Result={Success}
   CubeGame.World.VoxelFormat            Success
   CubeGame.World.ColumnSemantics        Success
   CubeGame.World.SeedDeterminism        Success
   CubeGame.World.TerrainReproducibility Success
   CUBE_TEST_RELIEF min=142 max=284 range=142
   CUBE_TEST chunk=(524810,524805) quads=324 verts=1296 caves=0 surface=[167..169]
       hash=3DF7E2C7FFFE3B30
```

### 5.3 Детерминизм в живом мире

```
CUBE_REPRO chunk=(524805,524813) seed=20261125 hash_a=E15B4AD752B723B6 hash_b=E15B4AD752B723B6
  quads=384 verts=1536 caves=144 hash_other_seed=124DFA27F2627115 other_quads=350
  runtime_hash=E15B4AD752B723B6 runtime_matches=1
CUBE_REPRO_RESULT PASS (deterministic=1 seed_sensitive=1 terrain_hash=BAE56ADF141611A3)
```

Тот же seed воспроизводит тот же мир (две независимые генерации и уже загруженный чанк совпали), другой seed даёт другой мир.

### 5.4 Коллизии

```
CUBE_COLLISION_TRACE hit=1 actor=CubeChunkActor_6 location_z=17400.0
```

Вертикальная трассировка `ECC_WorldStatic` из (2000, 2000, 30000) вниз упирается в чанк на высоте 17400 uu — коллизия воксельных чанков создаётся и доступна запросам. Ходьба персонажем по миру не проверялась (временный Pawn — летающая камера); это следующий проверяемый шаг.

### 5.5 Производительность (реальные замеры)

Конфигурация замера: `-game -windowed -resx=1600 -resy=900`, Development, редакторские бинарники, seed 20261125, радиус 8, Ryzen 5 7535HS / RTX 4060 Laptop 8 GB / 32 GB RAM.

| Показатель | Значение |
| --- | --- |
| Чанков в кадре | 289 (радиус 8), пик 325 |
| Вершин / квадов | 403 280 / 100 820 (пик 483 096) |
| FPS (устойчиво) | 242–277 (кадр 3.6–4.1 мс) |
| Провалы при стриминге после телепорта | 89–115 FPS (кадр 8.7–11.2 мс) на 1–2 с, пока строится 169–289 чанков |
| Время сборки чанка (воркер) | 3.6–5.0 мс (в среднем 4.1–4.5 мс) |
| Сборок чанков за тур (6 телепортов, ~26 с) | 1 385 |
| RAM процесса | ~2.9–3.0 ГБ |
| Загрузка GPU (nvidia-smi, внешний замер) | 20–61 % |
| VRAM (всего по GPU) | 5.0–5.1 ГБ из 8.19 ГБ; в это число входит параллельно открытый второй редактор UE |

Методика: `CUBE_STAT`/`CUBE_STATS` каждые 2 с в логе `LogCubePerf`, внешний опрос `nvidia-smi --query-gpu=utilization.gpu,memory.used` раз в 2 с во время тура.

### 5.6 Скриншоты (реальный мир из Unreal Engine)

| Файл | Что показывает |
| --- | --- |
| [01_spawn_ridge](../media/ue59_world_01/CubeWorld_01_spawn_ridge.png) | гребень у точки старта, террасы воксельного рельефа |
| [02_ground_level](../media/ue59_world_01/CubeWorld_02_ground_level.png) | вид с высоты человека: ступени рельефа, дальняя вершина, небо |
| [03_ridges](../media/ue59_world_01/CubeWorld_03_ridges.png) | хребты и склоны, счётчики HUD |
| [04_second_region](../media/ue59_world_01/CubeWorld_04_second_region.png) | второй регион (иная климатическая ячейка) |
| [05_far_region](../media/ue59_world_01/CubeWorld_05_far_region.png) | дальний регион после стриминга |
| [06_high_vista](../media/ue59_world_01/CubeWorld_06_high_vista.png) | обзор с высоты 62 вокселя над поверхностью |

## 6. Обнаруженные проблемы и честные ограничения

1. **Авторские световые акторы из commandlet-созданной карты не работали** в полностью динамическом мире (чёрный кадр при любых настройках exposure). Диагностировано пробами; решение — освещение создаётся кодом в GameMode, авторские акторы заменяются (лог `CUBE_LIGHT replaced N authored light actor(s)`).
2. **Порядок вершин (winding) был обратным** относительно конвенции UE: двусторонний материал маскировал это, но нормали переворачивались и верхние грани получали тень вместо света. Исправлено обратным порядком индексов (после правки верхние грани освещены).
3. **Физическая проба шара** на runtime-созданном `UStaticMeshComponent` не симулировала (оставлена как диагностический код); коллизия проверена трассировкой.
4. **Граница стриминга видна** с высокой точки: мир обрывается на радиусе чанков. Нужны LOD/дальний фон/увеличенный радиус.
5. **Небо ниже горизонта** в этом регионе тёмно-синее (атмосфера без ground albedo; море находится на 166 вокселей ниже точки старта и в этой итерации визуально не проверялось).
6. **Палитра очень насыщенная** — это перенесённые цвета существующих блоков; визуальная настройка — решение владельца, а не агента.
7. **Не реализовано** (следующие этапы): биомы и микробиомы, растительность, структуры, ресурсы, существа/NPC, сохранение изменений мира, LOD/greedy-меши, реки/озёра как система, использование персонажа вместо камеры.
8. Карта `L_CubeWorld` — оболочка (PlayerStart); свет, пост-процесс и туман создаются кодом.

## 7. Следующий этап (предложение, не открыто)

1. Проверить коллизии и перемещение по земле (walking Pawn или персонаж) — критерий «по миру можно ходить», а не только летать.
2. Биомный слой строго по утверждённому списку GDD (9 регионов D79/D82; схема микробиомов — `UNDECIDED`), с естественными переходами на уже существующей климатической сетке.
3. Растительность/структуры/ресурсы из наработок G2 (`claude/g2-1-content-binding`) — после утверждения владельцем.
4. Оптимизация: greedy-меширование/LOD, односторонний материал, дальний фон, бюджет кадра при стриминге.
5. Решение владельца: считать ли `Unreal/CubeGame` каноническим проектом игры и как переносить параллельную работу по персонажам из `D:\CubeGame`.

## 8. Git

- Ветка: `deepseek/ue59-procedural-world`
- Коммит: `52b8af1a92cb2dc7b804f399ea15666f9080f593` (плюс follow-up коммит с этим SHA в отчёте)
- Merge в `main` не выполнялся, push не выполнялся.

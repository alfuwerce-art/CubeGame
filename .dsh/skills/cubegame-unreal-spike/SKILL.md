---
name: cubegame-unreal-spike
description: Plan and inspect an explicitly authorized isolated Unreal Engine experiment (editor scripting, Geometry Scripting, C++ gameplay, rigging) — with the UE 5.9 session guards and the project guard applied. Use for research spikes, not for product asset work.
---

# Unreal isolated spike — исследование, не миграция

Целевой движок проекта — **UE 5.9** ([D98](../../../docs/decisions/D98-ue59-target-engine-and-procedural-world.md)).
Этот навык — для изолированного эксперимента, у которого есть собственное разрешение и
собственный контракт задачи.

## Guard

1. Прочитать [Unreal spike](../../../docs/research/UNREAL_SCRIPTING_SPIKE.md) и
   подтвердить, что владелец разрешил именно эксперимент.
2. `node tools/harness/cg.mjs task start --json <contract>` — область эксперимента
   (`allowedPackages`, `allowedLevels`, `allowedToolsets`). Без контракта изменяющие
   вызовы UE отклоняются.
3. `node tools/harness/cg.mjs ue status --deep` — фактический проект/редактор/движок.
   Чужой проект (`D:\CubeGame`) не трогать; игровые карты и освещение защищены.
4. Не устанавливать UE/плагины/подписки, не менять C++ тулчейн без разрешения.

## Порядок

1. Зафиксировать версии: движок, плагины (`PythonScriptPlugin`, `GeometryScripting`,
   `ModelingToolsEditorMode`), доступные ресурсы; записать рабочую директорию.
2. Эксперимент — в отдельном каталоге контента (`/Game/CubeGame/Research/<SPIKE>/`) и,
   если нужен уровень, в отдельной карте, никогда поверх открытой игровой.
3. Один идемпотентный Editor-Python шаг (или вызов инструмента), результат — JSON-лог.
   Запускать дважды и сравнивать: counts, side effects, dirty packages.
4. Для commandlet — `UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<py>
   -AllowCommandletRendering -unattended -nopause -nosplash -stdout -FullStdOutLogOutput`
   ([причина флага](../../../docs/agents/UE_GUARD.md#commandlet-ue)).
5. Геометрию проверять `cubegame-mesh-validation`, визуально — `cubegame-ue-asset-review`.
6. Не перезапускать редактор ради результата; не закрывать сессию владельца.

## Выход

Команды, версии, логи, кадры, изменённые файлы, замеры, статусы
`NOT_RUN/BLOCKED/FAIL/PASS` и предложение владельцу. Никакой автоматической миграции,
никакого `ACCEPTED`.

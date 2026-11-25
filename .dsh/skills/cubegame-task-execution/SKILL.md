---
name: cubegame-task-execution
description: Start any CubeGame task in Unreal Engine 5.9 — write the scope contract, route to the minimal skill set, and finish with verified evidence instead of intentions. Use for every new owner request that will change files or the engine.
---

# CubeGame — исполнение задачи

## 1. Контракт до первого изменения (ETAP 5)

Запрос владельца — обычный текст. Технический контракт составляет агент, не владелец:

```json
{
  "taskId": "CUBEGAME-<ТЕМА>-NN",
  "goal": "один проверяемый результат",
  "allowedPaths": ["Unreal/CubeGame/Content/CubeGame/Vegetation/", "docs/"],
  "ue": {
    "allowedToolsets": ["EditorToolset.StaticMeshToolset", "EditorToolset.MaterialToolset"],
    "allowedTools": ["EditorToolset.StaticMeshToolset.*"],
    "allowedPackages": ["/Game/CubeGame/Vegetation/"],
    "allowedLevels": ["/Game/CubeGame/Review/L_CG_VegetationReview"],
    "allowLighting": false
  },
  "checks": ["validate-mesh", "открыть ассет в редакторе"],
  "stopConditions": ["редактор открыт на чужом проекте", "нужна игровая карта"]
}
```

```powershell
node tools/harness/cg.mjs task start --json .scratch/contract.json
node tools/harness/cg.mjs ue status --deep
```

Без активного контракта слой контроля (`cubegame-enforce`) отклоняет записи файлов и
изменяющие вызовы UE. Это блокировка, а не пожелание.

## 2. Минимальный маршрут

| Запрос | Навык |
|---|---|
| модель, меш, воксельный ассет | `cubegame-voxel-asset` → `cubegame-mesh-validation` → `cubegame-ue-asset-review` |
| текстуры, материалы | `cubegame-texture-material` |
| «покажи в движке» | `cubegame-ue-asset-review` |
| редактор, проект, commandlet | `cubegame-ue-editor-control` |
| правка готового ассета | `cubegame-safe-asset-edit` |
| Unity-код, старые этапы | `cubegame-unity-change` (историческое, не текущий движок) |

Не загружать больше двух-трёх навыков за раз. Документацию читать по ссылке из навыка,
не целиком.

## 3. Указания владельца во время работы (ETAP 7)

- Новое указание владельца отменяет прежние обязательные критерии в пределах ограничений.
- «Не снимай, оставь открытый движок» → скриншоты исключаются из критериев, редактор
  остаётся открытым на ассете, диагностика съёмки прекращается.
- Слой контроля читает сообщение владельца на границе шага. Фразы «стоп», «остановись»,
  «не снимай», «больше ничего не делай» включают режим остановки: следующий же вызов
  инструмента отклоняется. Снять — `node tools/harness/cg.mjs resume` только по новой
  команде владельца.
- Немедленно прервать уже выполняющийся вызов нельзя: отмена в Harness кооперативная.
  Честная формулировка: «текущая операция дорабатывает, новые заблокированы».

## 4. Бюджет вспомогательных операций (ETAP 8)

- Однотипная неудачная попытка — максимум две. Третья блокируется слоем контроля.
- После двух неудач: записать гипотезу и разрешить одну попытку
  `cg retry grant --tool mcp__unreal__call_tool --args '<json>' --hypothesis "..."`.
- Первичная диагностика необязательной операции — до 5 минут, поиск альтернативы — до
  10 минут. Это не лимит на модель/импорт/компиляцию.
- Не создавать третий вариант того же диагностического скрипта без новой проверяемой
  гипотезы (так в VEGETATION-01 появились probe_rt → diagnose_render 1/2/3).

## 5. Отчёт

`TASK`, `STATUS (PASS/PARTIAL/BLOCKED/NOT_RUN)`, что изменено (пути), какие команды
реально выполнены с результатом, что не подтверждено, ветка и SHA. Четыре разных
состояния механизма: описано / реализовано / активировано / проверено вызовом.
Максимум — `READY_FOR_OWNER_REVIEW`.

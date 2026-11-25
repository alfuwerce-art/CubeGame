---
name: cubegame-safe-asset-edit
description: Change one existing CubeGame asset without damaging it or its neighbours — checkpoints, narrow edits, isolated trial, and a restore that touches only the files of the current operation. Use for "исправь текстуру/крону", re-import, material replacement or any in-place asset fix.
---

# Safe Asset Edit

## 1. До изменения

```powershell
node tools/harness/cg.mjs snapshot asset --path <obj|png|uasset|folder> --note "до правки кроны"
node tools/harness/geometry/validate-mesh.mjs <obj> --json
```

Контрольная точка = копия файлов + SHA-256 + состояние UE (проект, уровень) + активный
contract id. Исходник, seed и параметры генератора фиксировать в отчёте.

## 2. Границы правки

| Задача | Не менять |
|---|---|
| «исправить текстуру дерева» | геометрию, UV, материалы других частей |
| «исправить крону» | ствол, корни, утверждённые материалы |
| «объединить дерево и камни» | принятую форму и расположение элементов |

Сначала пробовать рискованное исправление на копии или отдельном тестовом ассете.

## 3. Регрессия обязательна

После правки — тот же набор, что до неё: валидатор меша, превью силуэта, открытие в UE,
плюс сравнение габаритов/секций/материалов с baseline. Отсутствие регрессии после
«исправления» — отдельная ошибка (в VEGETATION-01 после переворота намотки запускали
только ту же сломанную метрику).

## 4. Откат

```powershell
node tools/harness/cg.mjs restore --checkpoint <id>
```

Восстанавливаются только файлы из манифеста этой операции. Запрещено: `git reset --hard`,
`git checkout -- .`, `git clean`, удаление каталогов проекта «для очистки».

## 5. Сохранение пакетов UE

- Сохранять только пакеты своей области; перед сохранением смотреть список грязных
  пакетов.
- `save_current_level` для игровых карт запрещён. Сохранение уровня допустимо только если
  его пакет разрешён контрактом и это изолированная review-сцена.
- `NewLevel` без проверки результата приводит к записи в открытую игровую карту —
  проверять `does_asset_exist`, результат `new_level`/`delete_asset` и
  `get_editor_world().get_path_name()`.

## 6. Защищённые объекты

Проверка после работы:

```powershell
node tools/harness/cg.mjs verify protected --check
```

Отчёт обязан показать отсутствие изменений защищённых пакетов (карты, освещение,
World Settings, общие материалы).

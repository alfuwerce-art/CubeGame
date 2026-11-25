---
name: cubegame-ue-editor-control
description: Control the Unreal Engine 5.9 editor session for CubeGame — verify which project is really open, reuse the running editor, avoid a second GUI instance, and diagnose MCP connection problems. Use before any engine-side work or when the editor/MCP seems wrong.
---

# UE Editor Control

## 1. Установить факты, а не поверить ответу

```powershell
node tools/harness/cg.mjs ue status --deep
```

Проверка идёт по цепочке ОС, а не по документации и не по ответу MCP:

`MCP url → слушающий порт → PID → командная строка → .uproject`, плюс `Build.version`
движка и текущий уровень из самого редактора.

- Основной проект игры — `D:\Projects\CubeGame\Unreal\CubeGame\CubeGame.uproject`
  (D98, под Git). Чужой параллельный проект — `D:\CubeGame` (персонажи), его не менять.
- Если подключённый редактор — чужой проект, все изменяющие вызовы UE запрещены. Это
  техническая блокировка, а не совет. Читать разрешено.
- Успешный ответ MCP **не** доказывает, что открыт нужный проект (ошибка VEGETATION-01:
  MCP был на `D:\CubeGame`, ассеты писались «куда-то в /Game»).

## 2. Сессия редактора

- Нужный редактор уже открыт → использовать его. Второй GUI-экземпляр того же проекта не
  запускать.
- Не закрывать редактор владельца (`quit_editor`, `ExitEditor`, `taskkill` запрещены).
- Не перезапускать редактор ради скриншота. Не переключать игровой уровень без нужды.
- Учитывать несохранённые изменения: не сохранять пакеты вне области задачи.
- Commandlet допустим, когда GUI не нужен (импорт, материалы, коллизии), и обязан
  работать в своей области:

```powershell
& "D:\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "D:\Projects\CubeGame\Unreal\CubeGame\CubeGame.uproject" `
  -run=pythonscript -script="<abs path>.py" -AllowCommandletRendering -unattended -nopause -nosplash -stdout -FullStdOutLogOutput
```

`-AllowCommandletRendering` обязателен: без него компиляция материала падает с
«this editor has no renderer» (проверено в VEGETATION-01).

- Commandlet и GUI не должны одновременно писать один пакет: конфликт даёт
  `NewLevel: Failed to validate the destination. An asset already exists at this location`
  и «тихую» запись в открытую игровую карту.

## 3. Диагностика MCP

| Симптом | Проверка | Действие |
|---|---|---|
| нет `mcp__unreal__*` | профиль `desktop`, строка `mcp-unreal` | сообщить, не править профиль |
| порт занят, проект не тот | `cg ue status --deep` | остановить изменяющие UE-операции |
| редактор не отвечает | `probeMcpFacts` в `lib/ue-process.mjs` | не перезапускать, доложить |
| несколько редакторов | список `editors` в статусе | использовать тот, что слушает порт MCP |

Профиль DSH и права (`danger-full-access`, `approval: never`) — решение владельца
(D97); агент их не меняет.

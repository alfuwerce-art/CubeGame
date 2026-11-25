# CubeGame — UE Guard и контролируемый интерфейс операций

**Статус:** реализовано и проверено в рамках `CUBEGAME-DSH-HARDENING-01` (ветка
`deepseek/dsh-hardening-01`). Не является `ACCEPTED`: приёмка — за владельцем.
**Дата:** 2026-11-25. **DSH:** 0.2.2-rc.1 (Desktop 44.7.0). **UE:** 5.9.0-60738873
(`++UE5+Release-5.9`).

Документ описывает, что именно технически защищает проект при работе DeepSeek Harness, где
этот механизм вызывается, что он **не** может, и как его проверить.

---

## 1. Где стоит контроль в реальном конвейере DSH

Проверено по коду установки (`resources/app.asar` → `@deepseek-ai/dsh-tools`,
`lib/pipeline.js:386-418`), а не по документации:

```
модель → tool call
   → tools/pre-execute   (waterfall, allow/deny/ask/cancel)   ← наш gate
   → ctx.tools.guard()   (монотонный синхронный запрет)        ← наш fail-closed
   → dispatch инструмента (MCP / файлы / shell / subagent)
   → tools/post-execute  (наблюдение/замена, бюджет повторов)  ← наш учёт
   → результат модели
```

Дополнительно используется `agent/pre-step` — на границе шага видны новые сообщения
владельца, поэтому указание «остановись» действует на следующий же вызов.

**Чего в этой версии Harness нет** (проверено поиском по всему дереву установки): нет
`PreToolUse`/`PostToolUse`, нет `hooks.json`, нет проектного `.dsh/hooks.example.json`
(файл в репозитории инертен), нет поля `hooks` в профиле. Пакеты-мосты
`@deepseek-ai/dsh-hooks-claude-code` / `-codex` **не установлены**. Поэтому «хук» в
проекте — это Cordis-плагин в пресете, а не файл конфигурации.

| Механизм | Файл | Реальность |
|---|---|---|
| gate до вызова | `plugins/cubegame-dev-preset/enforce/index.js` | реализовано, проверено пробой на настоящем pipeline |
| скрытие инструментов | `plugins/cubegame-dev-preset/guard/index.js` | было реализовано ранее (Rogalik-инструменты) |
| правила | `.dsh/guard.config.json` | версионируется, без секретов |
| состояние | `.dsh/state/*` | локально, в `.gitignore` |
| контролируемый интерфейс | `tools/harness/cg.mjs` | CLI: факты UE, контракт, вызовы UE, контрольные точки |
| валидатор геометрии | `tools/harness/geometry/validate-mesh.mjs` | с контрольным набором |

## 2. UE Project Guard (фактический проект)

```
MCP url → TCP listener → PID → командная строка процесса → .uproject
                              ↳ Build.version → версия движка
                              ↳ MCP GetCurrentLevel → открытый уровень
```

- Основной проект: `D:\Projects\CubeGame\Unreal\CubeGame\CubeGame.uproject` — под Git, цель
  [D98](../decisions/D98-ue59-target-engine-and-procedural-world.md).
- `D:\CubeGame` — параллельная работа по персонажам, для этого пресета **чужой**.
- Несовпадение проекта (или устаревший снимок > 45 с) → изменяющие операции UE запрещены.
  Чтение разрешено.
- Ответ MCP не считается доказательством проекта: проект определяется по ОС, а MCP
  спрашивается только о том, что он может подтвердить (уровень).

Фактическое состояние на 2026-11-25: MCP-порт 8000 слушает PID 21856 →
`D:\CubeGame\CubeGame.uproject`, уровень `/Game/ThirdPerson/Lvl_ThirdPerson`. То есть
**изменяющие операции UE в этой конфигурации запрещены по существу**, пока не открыт
основной проект. Это не ошибка настройки, а корректное срабатывание.

## 3. Editor Session Guard

- Правила: использовать открытый редактор; не запускать второй GUI того же проекта; не
  закрывать и не убивать процесс владельца (`ExitEditor`, `taskkill` — в списке
  запрещённых команд); не перезапускать редактор ради скриншота.
- Слой контроля запрещает `UnrealEditor*.exe` и `Stop-Process`/`taskkill` в shell, а
  `EditorToolset.EditorAppToolset.ExitEditor`, `LevelToolset.LoadLevel/CreateLevel` —
  в UE-инструментах.
- Commandlet разрешён как отдельный безопасный путь; правила и проверенный рецепт — ниже.
- Конфликт commandlet и GUI на одном пакете — источник «тихой» записи в чужую карту
  (в VEGETATION-01 `NewLevel` падал, скрипт продолжал работу и сохранял `L_CubeWorld`).

<a id="commandlet-ue"></a>
### Commandlet: проверенный рецепт

```powershell
& "D:\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" `
  "D:\Projects\CubeGame\Unreal\CubeGame\CubeGame.uproject" `
  -run=pythonscript -script="<abs path>.py" `
  -AllowCommandletRendering -unattended -nopause -nosplash -stdout -FullStdOutLogOutput
```

`-AllowCommandletRendering` обязателен: без него компиляция материала падает с
`RuntimeError: MaterialEditingLibrary: Cannot compile material ... this editor has no
renderer`. Доказательство: логи `Saved/VegWork/build1.log` (падение) против
`build3.log`/`build4.log` (успех, 3 секции, 24 оболочки).

## 4. Task Scope Guard

Контракт задачи (агент пишет сам из обычного сообщения владельца):

```json
{
  "taskId": "CUBEGAME-VEGETATION-02",
  "goal": "единый меш дерева с камнями",
  "allowedPaths": ["Unreal/CubeGame/Content/CubeGame/Vegetation/"],
  "ue": {
    "allowedToolsets": ["EditorToolset.StaticMeshToolset", "EditorToolset.MaterialToolset"],
    "allowedPackages": ["/Game/CubeGame/Vegetation/"],
    "allowedLevels": ["/Game/CubeGame/Review/L_CG_VegetationReview"],
    "allowLighting": false
  }
}
```

Проверяется до выполнения:

| Что | Как |
|---|---|
| файловые записи | путь внутри workspace, внутри `allowedPaths`, не `.git`, не защищённый префикс |
| shell | разрушительные шаблоны запрещены всегда; изменяющая команда требует контракта и своего пути; посторонние проекты (`D:\CubeGame`, Alpha) — запрещены |
| UE-вызовы | toolset/tool в allowlist, пакеты `/Game/...` внутри `allowedPackages`, уровень в `allowedLevels` |
| MCP | только сервер `unreal`; другие MCP-серверы отклоняются |
| правило по умолчанию | **deny** для неизвестных изменяющих вызовов (fail-closed) |

Ограничение, о котором нужно говорить прямо: аргументы вызова анализируются по именам и
строкам. Инструмент, выполняющий произвольный код (`PythonScriptingTools.execute_python`),
нельзя проверить статически — он закрыт по умолчанию и требует явного `allowedTools`.
Обход через shell теоретически возможен (в сессии владельца включён
`danger-full-access` по D97), поэтому shell-эвристика — барьер, а не изоляция ОС.

## 5. Protected Scene Guard

Защищены: игровые карты (`/Game/CubeGame/Maps/`, `/Game/ThirdPerson/`, варианты,
`/Game/CubeGame/World/`), освещение и World Settings, классы `DirectionalLight`,
`SkyLight`, `SkyAtmosphere`, `ExponentialHeightFog`, `VolumetricCloud`, `SkySphere`,
`PostProcessVolume`, подсказки свойств (exposure, lumen, renderer settings).

- Изменение защищённого пакета или актора отклоняется, даже если контракт перечисляет его
  в `allowedPackages` (проверено тестом T04b).
- Разрешено только при `ue.allowLighting: true`, то есть после прямого поручения владельца
  о работе с освещением.
- Базовая линия хешей защищённых пакетов: `cg verify protected --record`, проверка —
  `cg verify protected --check` (последняя проверка после работы: без изменений).

## 6. Instruction Override и Stop Controller

- `agent/pre-step` читает последнее сообщение владельца, сохраняет его в
  `.dsh/state/harness-state.json` (`owner.text`) — это переживает компакцию контекста.
- Фразы из `guard.config.json → stop.patterns` («стоп», «остановись», «не снимай»,
  «больше ничего не делай», «ничего не делай») включают режим остановки: все
  инструменты, кроме `skill`, `todo_write`, `ask_user_question`, `present`, отклоняются.
- Снять режим можно только командой владельца и `cg resume`.
- **Честно:** мгновенно прервать уже выполняющийся вызов нельзя — отмена в DSH
  кооперативная (`exec.signal`). Блокируются следующие вызовы, а о текущем сообщается.

## 7. Retry Controller

- Однотипный вызов (имя + аргументы) после двух неудач блокируется: `kind=retry-budget`.
- Продолжение — только с новой гипотезой:
  `cg retry grant --tool mcp__unreal__call_tool --args '<json>' --hypothesis "..."`.
- Бюджеты: 2 одинаковые неудачи, 5 минут на первичную диагностику необязательной операции,
  10 минут на альтернативный метод. Это не лимит времени на модель/импорт/компиляцию.
- Дополнительно в базовом бандле уже работает `dsh-repeat-tool-reminder` (порог 3/5/8,
  только напоминание).

## 8. Контрольные точки ассетов

```powershell
node tools/harness/cg.mjs snapshot asset --path <obj|png|uasset|folder> --note "до правки"
node tools/harness/cg.mjs restore --checkpoint <id>
```

Манифест: путь, SHA-256, размер, contract id, состояние UE (проект, уровень, время).
Восстановление затрагивает **только** файлы этого манифеста. `git reset --hard`,
`git checkout -- .`, `git clean` запрещены и отклоняются слоем контроля.

## 9. Как проверить

```powershell
node --test tools/harness/policy.test.mjs                      # правила (19 тестов)
node --test tools/harness/geometry/validate-mesh.test.mjs      # геометрия (9 тестов)
node tools/harness/guard-activation-probe.mjs                  # срабатывание в реальном pipeline
node tools/harness/validate-project-knowledge.mjs              # навыки и ссылки
node tools/harness/cg.mjs ue status --deep                     # факты редактора
node tools/harness/cg.mjs verify protected --check             # защищённые пакеты
```

`guard-activation-probe.mjs` извлекает настоящие пакеты DSH из `app.asar` во временный
каталог, поднимает настоящий `dsh-tools` + native executor, монтирует пресетный сторож и
прогоняет вызовы через `ctx.tools.execute()` — это доказательство «срабатывает», а не
«файл существует».

## 10. Активация и восстановление

- Активация строки `cubegame-enforce` происходит при запуске Harness: пресет подключён в
  профиле как bundle `@local/cubegame-dev-preset` (`package.json` профиля `desktop`).
  Текущая сессия загрузила конфигурацию **до** правки, поэтому живая активация проверяется
  после перезапуска Harness.
- Резервные копии до изменения: `C:\Users\bow\.dsh\backups\20261125-dsh-hardening-01\`
  (`preset-cordis.patch.yml.pre-hardening`, `preset-package.json.pre-hardening`,
  `gitignore.pre-hardening` — совпадают с blob-хешами Git, проверено `git hash-object`).
- Откат: вернуть эти файлы на место (или `git show 50a2b9b:<path> > <path>`), удалить
  строку `cubegame-enforce` из пресета, перезапустить Harness. Состояние в `.dsh/state/`
  можно удалить без последствий — это локальные данные.

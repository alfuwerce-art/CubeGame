# CUBEGAME-DSH-LOCAL-SETUP-03 — фактический отчёт по локальной настройке

**Дата:** 2026-11-21
**Ветка:** `local/dsh-setup-20261121`, HEAD `515d501` (коммиты в этой задаче не создавались)
**Основание:** [D97](../decisions/D97-dsh-local-profile-configuration.md) · [поручение](DSH_LOCAL_SETUP_03.md)
**Статус отчёта:** `READY_FOR_OWNER_REVIEW` — работа не принята владельцем.

```
STATUS=PARTIAL
DSH_VERSION=0.2.2-rc.1 (DeepSeek Harness Desktop, Electron; профиль desktop)
PRESET=cubegame-dev (источник: D:\Projects\CubeGame\plugins\cubegame-dev-preset)
MODEL=deepseek-official/deepseek-flash (не менялась)
PERMISSIONS=danger-full-access + approval: never (не менялись, по D97)
ROGALIK_SCOPE=preset-scoped deny в cubegame-dev; глобальная регистрация и пресет rogalik-dev не изменены
SKILLS=9 из 9 обнаружены; загрузка cubegame-doc-audit штатным skill проверена
HARNESS_TESTS=hook-pretool 10/10 pass (exit 0); validate-project-knowledge PASS (exit 0); preflight exit 0; dsh-tool-scope-probe 13/13 (exit 0)
BRANCH=local/dsh-setup-20261121 @ 515d501
BLOCKERS=runtime-проверка обеих сторон требует перезапуска Desktop (см. §6)
```

## 1. Что проверено фактически

| Проверка | Результат |
|---|---|
| `git fetch origin` | `origin/review/ai-game-development-suite-20261121` = `c3fb7d9` |
| Рабочая ветка / HEAD | `local/dsh-setup-20261121` / `515d501` |
| `origin` | `https://github.com/alfuwerce-art/CubeGame.git` |
| Версия DSH | `runtime.json` → `desktopVersion: 0.2.2-rc.1`; `@deepseek-ai/dsh` → `0.2.2-rc.1` |
| Профиль | `C:\Users\bow\.dsh\profiles\desktop` (bundle-список в `package.json`, патчи в `cordis.patch.yml`) |
| Node | в `PATH` отсутствует; используется встроенный `...\dsh-runtimes\dsh-primary-runtime\dependencies\node\bin\node.exe` (v24.21.0) |
| Навыки | 9 каталогов в `.dsh/skills`, загрузка `cubegame-doc-audit` через `skill` выполнена |
| Unity / PlayMode | не запускались (вне объёма и без установленного проекта) |

Права и модель не изменялись: в сессии действует `danger-full-access` при отключённых подтверждениях, что совпадает с D97.

## 2. Аудит: где на самом деле регистрируются инструменты Rogalik

Инструменты `rogalik_env_check` и `rogalik_pixel_pipeline` **не являются preset-scoped**. Они зарегистрированы в Host-global слое профиля `desktop`:

- `C:\Users\bow\.dsh\profiles\desktop\package.json` — `dsh.profile.bundles` содержит `@local/rogalik-env-check` и `@local/rogalik-pixel-pipeline`; зависимости — `link:` на `C:\Users\bow\Desktop\Rogalik\plugins\...`.
- `node_modules\@local\*` — симлинки на реальные каталоги плагинов (не копии).
- Каждый плагин вставляет строку `rogalik-env-check` / `rogalik-pixel-pipeline` через собственный `cordis.patch.yml`.
- `plugins/cubegame-dev-preset` (пресет) в исходном виде **не** регистрировал эти инструменты — они наследуются от глобального слоя.
- Пресет Rogalik (`rogalik-dev-preset`) описывает инструменты только в persona-тексте; сами строки — глобальные.

Поэтому отключение общего bundle или правка чужого пресета были бы неверным решением.

## 3. Изоляция: что изменено

Встроенный механизм проверен по коду установленной версии (`dsh-tools/lib/index.js`, `dsh-scope`, `dsh-agent-preset-registry`):

- `ctx.tools.restrict({ deny })` требует scoped context, маска попадает в слой области пресета, `view(scope)` пересекает маски по цепочке областей и используется как для описаний инструментов модели, так и для допуска к вызову;
- строка пресета монтируется под областью «generation» пресета (`agent-preset-registry.activate` → `createScope` → `mountPreset`), а агентская область привязывается к ней (`join` → `bindScopeParent`), то есть ограничение действует на всех агентов `cubegame-dev` и ни на какой другой пресет;
- `dsh-subagent`-параметр `toolFilter` не использовался.

Изменения (все — внутри пресета CubeGame; профиль, чужие пресеты и пакеты Rogalik не тронуты):

| Файл | Изменение |
|---|---|
| `plugins/cubegame-dev-preset/guard/index.js` | новый preset-scoped плагин: `ctx.tools.restrict({ deny })`, повтор при поздней регистрации глобальных инструментов, отказ не ломает монтирование пресета |
| `plugins/cubegame-dev-preset/cordis.patch.yml` | новая строка `cubegame-tool-guard` (`name: '@local/cubegame-dev-preset/guard'`, `deny: [rogalik_env_check, rogalik_pixel_pipeline]`); исправлен устаревший комментарий о `workspace-write`/`ask` на фактическое состояние по D97 |
| `plugins/cubegame-dev-preset/package.json` | добавлен экспорт `./guard` и файл в `files` |

`plugins/` исключён из Git (`.git/info/exclude`), поэтому изменения пресета не попадают в репозиторий.

**Резервные копии (вне Git):** `C:\Users\bow\.dsh\backups\cubegame-setup-03-20261121-2005\` — `profile/{package.json,cordis.patch.yml,cordis.yml}`, `preset/{package.json,cordis.patch.yml}`; размеры и SHA-256 проверены после копирования.

## 4. Как доказана изоляция

`tools/harness/dsh-tool-scope-probe.mjs` — воспроизводимая проверка: распаковывает runtime-пакеты из установленного `app.asar` во временный каталог, поднимает **настоящие** `dsh-tools` / `dsh-scope` / `cordis` версии 0.2.2-rc.1, монтирует **настоящий** guard в области пресета и воспроизводит цепочку областей пресета и агента.

```
extracted 9965 files from app.asar in 13200 ms
PASS  guard row context is scoped            PASS  CubeGame agent does not SEE rogalik tools: ["rogalik_neighbour_tool"]
PASS  late global registration does not fail PASS  CubeGame dispatch DENIES rogalik_env_check / pixel_pipeline
PASS  global view keeps rogalik tools        PASS  Rogalik agent still SEES both rogalik tools
PASS  Rogalik dispatch still allows          PASS  after guard disposal tools are inherited again
-- probe summary: 13/13 checks passed (exit 0)
```

Проверено и то, что guard не ломает пресет, если глобальные строки активируются позже (маска применяется по событию `tools/change`).

`node tools/harness/dsh-tool-scope-probe.mjs` — запуск встроенным Node; `DSH_ASAR` / `DSH_PROBE_TREE` — необязательные переменные.

## 5. Документационный слой

Импортировано из `origin/review/ai-game-development-suite-20261121` без правок игрового кода (`git restore --source=... --worktree`, затем `git add -N` для ревью):

- `tools/harness/*` (preflight, validate-project-knowledge, symbol-audit, hook-pretool + тест, `windows/Inspect-Dsh.ps1`), `tools/experiments/unreal/*`;
- новые документы: `docs/CONCEPT.md`, `docs/QUALITY_ATTRIBUTES.md`, `docs/art/ART_DIRECTION.md`, `docs/architecture/{DEPENDENCY_MAP,NAME_REGISTRY}.md`, `docs/agents/*` (10 файлов + `experience/README.md`), `docs/decisions/D95–D97`, `docs/research/*`, `.dsh/hooks.example.json`, `.github/workflows/harness-guard.yml`;
- `.dsh/skills` — сравнены с веткой: содержимое всех 9 навыков совпадает, различия только в переводах строк; каталог оставлен как есть (untracked).

Существующие AGENTS/GDD/Roadmap/память/активная задача и четыре агентских документа сведены трёхсторонним ревью: база — состояние ветки (D95/D96/D97), сохранены локальные факты (закрытый `HUMAN_MALE_BASE_V1`, исторические отчёты и контракты как HISTORICAL, роли, PR #16/Factoria #2 — как исторические). Ни один файл не удалён; материалы, которых нет в подготовленной ветке, помечены HISTORICAL.

`docs/agents/SKILLS_INDEX.md` обновлён по факту: навыки не «не установлены», а обнаружены установленным DSH.

### 5.1 Выполненные команды и exit codes

| Команда (встроенный Node v24.21.0) | Результат |
|---|---|
| `node --test tools/harness/hook-pretool.test.mjs` | 10 pass / 0 fail, exit 0 |
| `node tools/harness/validate-project-knowledge.mjs` | `PASS`, 9 навыков, 14 документов, exit 0 |
| `node tools/harness/preflight.mjs` | данные ветки/HEAD/remote, `missing: []`, exit 0 (NOTICE о незакоммиченных изменениях — ожидаемо) |
| `node tools/harness/dsh-tool-scope-probe.mjs` | 13/13, exit 0 |
| структура `cordis.patch.yml` пресета (js-yaml) | 23 строки плагинов, дублей id нет, строка guard с `deny` на месте, `!!js`-выражения сохранены |
| импорт `@local/cubegame-dev-preset/guard` из каталога профиля | резолвится, `name`/`inject`/`apply` на месте |
| `git diff --check` | exit 2: 6 предупреждений о trailing whitespace — это намеренные markdown-переносы строки (два пробела) в D95/D96/D97 и в историческом ROADMAP_DRAFT, а не дефект текста |
| проверка относительных markdown-ссылок (354 ссылки в 40 изменённых файлах) | 1 «битая» — шаблонная заглушка `относительный-путь.md` внутри OBSIDIAN_WORKSPACE.md |
| `git status --short`, `git diff --stat` | 48 изменённых/добавленных файлов (+1711/−345) плюс 3 untracked: `.dsh/skills/`, отчёт, probe |

Unity, PlayMode, компиляция C#, Unity CLI — не запускались.


## 6. Что осталось неподтверждённым (причина PARTIAL)

Изменение конфигурации пресета применяется при следующем запуске DSH Desktop: пресеты монтируются на старте, а эта сессия уже работает с составом, загруженным до правки. Принудительный перезапуск приложения, в котором выполняется сессия, недопустим (оборвал бы работу владельца и сам отчёт), а `dsh --profile desktop --dump-config` намеренно заблокирован CLI: «profile "desktop" is managed exclusively by the Electron application».

Поэтому проверено: механизм и код (13/13 на реальных модулях), состав конфигурации, отсутствие влияния на другие пресеты. Не проверено в живой сессии: фактический список инструментов нового агента CubeGame и то, что агент Rogalik по-прежнему видит обе команды **после перезапуска**.

Минимальная проверка владельца (2 минуты):

1. Перезапустить DeepSeek Harness Desktop.
2. Новая сессия с пресетом `cubegame-dev` в `D:\Projects\CubeGame`: в списке инструментов не должно быть `rogalik_env_check` и `rogalik_pixel_pipeline`.
3. Новая сессия с пресетом `rogalik-dev` в `C:\Users\bow\Desktop\Rogalik`: обе команды должны остаться.
4. Если в логе есть строка `cubegame tool guard: hidden global tools for preset cubegame-dev: ...` — ограничение применилось; строка `guard inactive` или `gave up` означает дефект и требует разбора.

## 7. Вопросы владельцу

1. **Судьба исторических материалов.** Подготовленная ветка удаляет D94, M1, S05, UNIVERSAL_*, playbooks, `CHARACTER_ASSET_HANDOFF`, `docs/reports/*`; локальное дерево их сохраняет как HISTORICAL. Нужен явный выбор: оставить (текущее состояние) или удалить.
2. **ADR-0002** отсутствует в дереве, на него есть только внешняя ссылка на исторический blob — восстанавливать файл или оставить ссылку.
3. **Статус пакета `REPOSITORY_SINGLE_SOURCE_CLEANUP`** переведён в закрытые, активной задачей стала `CUBEGAME-DSH-LOCAL-SETUP-03`; требуется подтверждение.
4. **`approval: never` и опасные операции.** В persona пресета остались формулировки «только после разрешения» и «не включай danger-full-access», хотя подтверждения отключены: разрешением может быть только явная инструкция владельца в задаче. Текст persona не менялся — нужно решение, приводить ли его к D97.
5. **Два исполнителя.** Claude исключён по D96/AGENTS; исторические документы (`CLAUDE_ONBOARDING.md`) помечены HISTORICAL.

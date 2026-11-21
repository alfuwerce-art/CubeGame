# CUBEGAME-DSH-FINALIZATION-07 — отчёт финализации конфигурации

**Дата:** 2026-11-21
**Ветка:** `local/dsh-setup-20261121`, HEAD `515d501` (коммит не создавался)
**Основание:** [D97](../decisions/D97-dsh-local-profile-configuration.md) · задачи `DSH_LOCAL_SETUP_03`, `DSH_STABILIZATION_06`

```
STATUS=READY_FOR_COMMIT
CUBEGAME_TOOLS=30 (Rogalik-команд нет, запрос 20:14:57)
ROGALIK_LIVE=NOT_CHECKED (живая сессия rogalik-dev не запускалась)
GUARD_SOURCE_TRACKED=yes (5 файлов пресета в индексе)
GIT_DIFF_CHECK=PASS (exit 0)
GIT_DIFF_CACHED_CHECK=PASS (exit 0)
NODE_TESTS=hook-pretool 10/10; validate PASS (9 навыков, 14 документов); preflight exit 0; probe 13/13
SKILLS=9/9
BRANCH=local/dsh-setup-20261121 @ 515d501
COMMIT_CREATED=none (push/merge не выполнялись)
```

## 1. Пресет `plugins/cubegame-dev-preset`

| Вопрос | Факт | Решение |
|---|---|---|
| `locale/en.json`, `locale/ru.json` | Содержат только `meta.title`/`meta.description`. Реестр пресетов 0.2.2-rc.1 не читает локали из пакета: `dsh-agent-preset-registry/lib/types/display.js` переводит только встроенные пресеты (`BUILT_IN_PRESET_KEYS`), а для пользовательского берёт `name`/`description` из `cordis.patch.yml` | Файлы не критичны для работы, но объявлены в `exports`/`files`; включены в Git точными путями, чтобы пакет был целостным после клонирования |
| `icon.svg` | Файла нет; в коде 0.2.2-rc.1 нет резолва иконки пресета (UI рисует встроенный `IconAgentPresetOutlineRegular`); монтирование пресета работало без файла | Ссылка `./icon` удалена из `exports`, `icon.svg` — из `files`; фиктивный файл не создавался |
| Воспроизводимость | В индексе: `cordis.patch.yml`, `guard/index.js`, `package.json`, `locale/en.json`, `locale/ru.json`; после клонирования требуется только `pnpm link` пресета в профиль DSH | Секретов, `node_modules`, локальных зависимостей и чужих проектов нет |

`package.json` после правки разбирается как JSON и остаётся валидным; `@local/cubegame-dev-preset/guard` резолвится, probe 13/13 проходит.

## 2. Подготовленный Git-набор

Staged ровно по точным путям (без `git add plugins/`, без массового добавления):

- `.dsh/skills/` — 9 файлов `SKILL.md`;
- `plugins/cubegame-dev-preset/` — 5 файлов (2 исходника guard/patch, package.json, 2 локали);
- `tools/harness/` — 7 файлов; `tools/experiments/unreal/` — 2;
- `.github/workflows/harness-guard.yml`, `.dsh/hooks.example.json`;
- `docs/` — 38 файлов (включая этот отчёт; D93–D97, агентские документы, архитектура, арт, research, ROADMAP/GDD/ACTIVE_STAGE, отчёты 03 и 06);
- корень: `AGENTS.md`, `PROJECT_MEMORY.md`, `README.md`;
- `docs/agents/DSH_FINALIZATION_07_REPORT.md` — этот отчёт.

Бинарников, `node_modules`, `.credentials`, `.env` и файлов других проектов в индексе нет. Удалённых файлов нет.

## 3. Финальные проверки

| Команда | Результат |
|---|---|
| `git diff --check` | exit 0 |
| `git diff --cached --check` | exit 0 |
| `git diff --cached --shortstat` | 66 files changed, 2731 insertions(+), 345 deletions(-) |
| `.dsh/skills` + `validate-project-knowledge.mjs` | 9 навыков, 14 документов, `status PASS`, exit 0 |
| `node --test tools/harness/hook-pretool.test.mjs` | 10 pass / 0 fail, exit 0 |
| `node tools/harness/preflight.mjs` | branch/HEAD/remote, `missing: []`, exit 0 |
| `node tools/harness/dsh-tool-scope-probe.mjs` | 13/13 PASS, exit 0 |
| скан секретов по `git diff --cached` | совпадений `sk-…`, `ghp_…`, `BEGIN … PRIVATE KEY`, `password=`, `.credentials` нет |

`C:\Users\bow\…` встречается в 9 файлах (документация по локальной установке и probe), это локальные пути-доказательства, а не секреты; probe принимает `DSH_ASAR` для другой машины.

## 4. Документы: решения не потеряны

- D95/D96/D97 присутствуют и не переписаны; D94 помечен `HISTORICAL / SUPERSEDED BY D95`, в GDD и Roadmap способ производства — `UNDECIDED`.
- Factoria везде описана как закрытая история (D95); активных разрешений на прежний конвейер нет.
- Стадии Roadmap переименованы без удаления (G3 — Characters and Character Editor, G10 — Characters & Animation Content), D96 вынесен как исследование вне G0–G15.
- Контракты персонажей (`UNIVERSAL_ENTITY_CONTRACT`, `CHARACTER_ASSET_HANDOFF`, `PARAMETRIC_LOCOMOTION_SPEC`, `UNIVERSAL_ASSET_ANIMATION_PIPELINE`) остаются в дереве как HISTORICAL; `REFERENCE_ATLAS.md`, на который ссылается `docs/design/DECISIONS.md`, существует.
- Удалений файлов в diff нет; правила `HISTORICAL` сохранены.

## 5. Остающиеся ограничения

1. `ROGALIK_LIVE=NOT_CHECKED`: живую сессию `rogalik-dev` я не запускал, двусторонняя изоляция подтверждена только со стороны CubeGame и моделью probe.
2. `.git/info/exclude` всё ещё игнорирует `/plugins/`: уже отслеживаемые файлы это не затрагивает, но новые файлы пресета потребуют `git add -f`.
3. Локали пресета включены для целостности пакета, хотя реестр 0.2.2-rc.1 их не читает — при смене версии DSH стоит перепроверить.
4. Права `danger-full-access` + `approval: never`, модель `deepseek-flash` и пресеты других проектов не изменялись.

Коммит не создан. Готовность: `READY_FOR_COMMIT` — локальный коммит выполняет владелец после ревью; push и merge не выполнялись.

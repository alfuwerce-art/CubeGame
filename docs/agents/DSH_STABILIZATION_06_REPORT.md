# CUBEGAME-DSH-STABILIZATION-06 — фактический отчёт

**Дата:** 2026-11-21
**Ветка:** `local/dsh-setup-20261121`, HEAD `515d501` (коммитов в задаче не создавалось)
**Основание:** [D97](../decisions/D97-dsh-local-profile-configuration.md) · ТЗ `DSH_STABILIZATION_06.md` на `origin/review/ai-game-development-suite-20261121` (`c5657a4`)
**Статус отчёта:** `READY_FOR_OWNER_REVIEW` — работа не принята владельцем.

```
STATUS=PARTIAL
CUBEGAME_TOOLS=30 (обе команды Rogalik отсутствуют; подтверждено запросом 20:14:57 текущей сессии)
ROGALIK_LIVE=NOT_CHECKED (отдельная сессия rogalik-dev не запускалась; живая двусторонняя изоляция не подтверждена)
GUARD_SOURCE_TRACKED=yes (3 файла в индексе: git add -f по точным путям)
GIT_DIFF_CHECK=PASS (exit 0)
GIT_DIFF_CACHED_CHECK=PASS (exit 0)
NODE_TESTS=hook-pretool 10/10; validate PASS (9 навыков, 14 документов); preflight exit 0; probe 13/13
SKILLS=9/9 CubeGame обнаружены
FILES_CHANGED=4 Markdown + 3 исходника пресета в индексе + этот отчёт
BRANCH=local/dsh-setup-20261121 @ 515d501
COMMIT_CREATED=none (push/merge не выполнялись)
BLOCKERS=живой live-check Rogalik; непроверенная переносимость локали пресета; отсутствует icon.svg, на который ссылается package.json
```

## 1. Markdown и Git

| Проверка | Команда | Результат |
|---|---|---|
| незакоммиченные изменения | `git status --porcelain=v1` | 34 intent-to-add (включая этот отчёт), 17 modified, 1 untracked (`.dsh/skills/`), 3 staged (после §2) |
| пробелы в рабочем дереве | `git diff --check` | было 6 замечаний, **exit 0 после правок** |
| пробелы в индексе | `git diff --cached --check` | **exit 0** (до правок — тоже 0, индекс был пуст по содержимому) |

Исправлены ровно 6 добавленных строк с двойным пробелом в конце (Markdown hard break). Двойной пробел заменён на обратный слэш перед переводом строки — штатный перенос GFM/CommonMark, визуальный результат сохраняется, документ и смысл не менялись:

| Файл | Строки (до правки) |
|---|---|
| `docs/decisions/D95-single-repository-close-model-pipeline.md` | 3 (`**Дата:** 2026-11-21`), 4 (`**Источник:** …`) |
| `docs/decisions/D96-ai-harness-unreal-research.md` | 3 (`**Дата решения владельца:** …`), 4 (`**Статус решения:** …`) |
| `docs/decisions/D97-dsh-local-profile-configuration.md` | 3 (`**Дата:** 2026-11-21`) |
| `docs/planning/ROADMAP_DRAFT.md` | 7 (`**Статус:** HISTORICAL …`) |

Массового удаления переводов строк и правок содержания не было: изменены только эти 6 окончаний строк.

## 2. Почему `plugins/cubegame-dev-preset` был исключён и что подготовлено

- Причина: локальное (не версионируемое) правило `D:\Projects\CubeGame\.git\info\exclude:9` — `/plugins/` с комментарием «local-only DSH preset data, must stay untracked». В `.gitignore` правила нет; в индексе плагинов не было (`git ls-files plugins` → пусто).
- `git check-ignore -v` до подготовки: `guard/index.js`, `cordis.patch.yml`, `package.json` игнорировались именно этим правилом.
- Проверка содержимого (только три файла по ТЗ): секретов, credential, токенов, приватных путей `C:\Users\…`, бинарников и `node_modules` нет; каталог `plugins/` содержит только `cubegame-dev-preset` (guard, cordis.patch.yml, package.json, locale/*.json). Абсолютные пути в persona (`D:\Projects\CubeGame`, `D:\Games\Cube world`) — проектные, а не пользовательские, и уже присутствуют в `AGENTS.md`.
- Подготовлено к отслеживанию точным `git add -f` (без `git add -f plugins`, без symlink и без других плагинов):

```
A  plugins/cubegame-dev-preset/cordis.patch.yml   (SHA-256 580C02DB…C7D4F0CAD, 13402 B)
A  plugins/cubegame-dev-preset/guard/index.js     (SHA-256 3D0232DF…07A9E3F7, 5293 B)
A  plugins/cubegame-dev-preset/package.json       (SHA-256 A72877C4…16D1C2, 608 B)
```

- `locale/en.json`, `locale/ru.json` оставлены игнорируемыми (по ТЗ в whitelist не входят), правило `.git/info/exclude` не изменялось. Замечание: `package.json` ссылается на `./icon.svg`, но файла нет; на монтирование пресета это не влияет, отдельного решения не принималось.
- Три файла с реальным содержимым теперь в индексе; остальные 34 записи — пустые intent-to-add (из прошлой задачи и этот отчёт), их содержимое не затрагивалось.

## 3. Тесты Harness (встроенный Node v24.21.0, `PATH` без Node)

| Команда | Результат |
|---|---|
| `node --test tools/harness/hook-pretool.test.mjs` | 10 pass / 0 fail, exit 0 |
| `node tools/harness/validate-project-knowledge.mjs` | `{"status":"PASS","skillsValidated":9,"documentsChecked":14,"errors":[]}`, exit 0 |
| `node tools/harness/preflight.mjs` | branch `local/dsh-setup-20261121`, sha `515d501`, remote CubeGame, `missing: []`, exit 0 (NOTICE о незакоммиченных изменениях — ожидаемо) |
| `node tools/harness/dsh-tool-scope-probe.mjs` | 13/13 PASS, exit 0; распаковка `app.asar` 9965 файлов / 12147 мс |

Probe запускался как скрипт (`node tools/harness/dsh-tool-scope-probe.mjs`), а не через `node --test`: файл не содержит `node:test`-сьютов, это автономная проверка с собственным итогом и кодом выхода. Он поднимает настоящие `dsh-tools`/`dsh-scope`/`cordis` из установленного `app.asar` и **моделирует** области пресетов, поэтому его результат не заменяет живую сессию `rogalik-dev`.

## 4. Навыки и конфигурация `cubegame-dev` (только чтение)

- `.dsh/skills` — 9 каталогов, `validate-project-knowledge` подтвердил 9 валидных навыков: `cubegame-art-validation`, `cubegame-debug-regression`, `cubegame-doc-audit`, `cubegame-feature-planning`, `cubegame-rig-animation`, `cubegame-unity-change`, `cubegame-unity-editor-automation`, `cubegame-unreal-spike`, `cubegame-voxel-asset`.
- Пресет: `~/.dsh/profiles/desktop/cordis.patch.yml:24` → `selectedDefault: cubegame-dev`; `package.json:21` → bundle `@local/cubegame-dev-preset` (link на `D:/Projects/CubeGame/plugins/cubegame-dev-preset`); строка `cubegame-tool-guard` с deny-списком на месте.
- Профиль и пресет не изменялись: mtime `cordis.patch.yml` профиля 10.11.2026, `package.json` профиля 13.11.2026, файлы пресета 21.11.2026 20:03:15.
- Модель `deepseek-official/deepseek-flash`, права `danger-full-access` + `approval: never` — не изменялись (факт из журнала сессии, запрос 20:14:57).

## 5. Rogalik live-check — не выполнялся

Живой сеанс с пресетом `rogalik-dev` в рабочем пространстве Rogalik владельцем не запускался, поэтому:

```
ROGALIK_LIVE=NOT_CHECKED
```

Не подтверждено, что агент `rogalik-dev` в своём workspace по-прежнему видит `rogalik_env_check` и `rogalik_pixel_pipeline`; полный PASS двусторонней изоляции не заявляется. Для закрытия блокера нужно: открыть существующий workspace `C:\Users\bow\Desktop\Rogalik`, выбрать пресет `rogalik-dev`, в новом запросе проверить список tool schemas (не вызывая сами инструменты). Новые workspace создавать не требуется.

## 6. Ограничения

Коммиты, push, merge, reset/clean, удаление данных не выполнялись. Unity, PlayMode, C#-компиляция и Unity CLI не запускались. Настройки прав, модель и чужие пресеты (`rogalik-dev`, `cubegame-factory`) не изменялись.

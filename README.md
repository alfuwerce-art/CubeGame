# CubeGame

Самостоятельная 3D action RPG на Unity с процедурными регионами, воксельным окружением и развивающимся миром.

**Единственный рабочий репозиторий игры — CubeGame.** Отдельный конвейер автоматического производства моделей закрыт по [D95](docs/decisions/D95-single-repository-close-model-pipeline.md).

- [GDD](docs/GDD.md), [Roadmap](docs/ROADMAP.md) и [действующие решения](docs/design/DECISIONS.md).
- [Активная задача](docs/ACTIVE_STAGE.md), [память](PROJECT_MEMORY.md), [правила ИИ](AGENTS.md).

## Навигация по разработке через ИИ

- [Карта проекта](docs/CONCEPT.md), [Art Direction](docs/art/ART_DIRECTION.md), [качество](docs/QUALITY_ATTRIBUTES.md).
- [Сравнение подходов из трёх видео](docs/agents/AI_WORKFLOW_COMPARISON.md) и [решение D96](docs/decisions/D96-ai-harness-unreal-research.md).
- [Навыки DeepSeek Harness](docs/agents/SKILLS_INDEX.md), [оценка плагинов](docs/agents/DSH_PLUGIN_EVALUATION.md), [настройка DSH](docs/agents/DEEPSEEK_HARNESS_SETUP.md).
- [Реестр технических имён](docs/architecture/NAME_REGISTRY.md) и [карта зависимостей](docs/architecture/DEPENDENCY_MAP.md).
- [Unreal scripting spike](docs/research/UNREAL_SCRIPTING_SPIKE.md) — отдельное исследование, **не** миграция игры и **не** разрешение на установку.

## Настройка DeepSeek Harness на Windows

[Проверка и первый запуск](docs/agents/WINDOWS_DSH_FIRST_RUN.md): read-only диагностика установленного DSH, обзор девяти навыков, изолированный Git worktree для ревью, тесты без автоматической установки плагинов. Действующее локальное поручение — [CUBEGAME-DSH-LOCAL-SETUP-03](docs/agents/DSH_LOCAL_SETUP_03.md) по [D97](docs/decisions/D97-dsh-local-profile-configuration.md); оно выполняется в ветке `local/dsh-setup-20261121` и **ещё не принято владельцем**.

**ИИ-исполнители разработки:** DeepSeek Harness и Codex (без Claude/Claude Code). Использование стороннего hook-формата не добавляет другого агента.

## HISTORICAL — историческая доказательная база

Эти материалы остаются в репозитории и не удаляются, но не являются действующими обязательствами: [отчёты](docs/reports/), [M1_MODEL_ANIMATION_EVOLUTION_STAGE](docs/stages/M1_MODEL_ANIMATION_EVOLUTION_STAGE.md), [S05_ANIMATION_TRANSFER_PIPELINE](docs/stages/S05_ANIMATION_TRANSFER_PIPELINE.md), [UNIVERSAL_ASSET_ANIMATION_PIPELINE](docs/architecture/UNIVERSAL_ASSET_ANIMATION_PIPELINE.md), [UNIVERSAL_ENTITY_CONTRACT](docs/architecture/UNIVERSAL_ENTITY_CONTRACT.md), [PARAMETRIC_LOCOMOTION_SPEC](docs/architecture/PARAMETRIC_LOCOMOTION_SPEC.md), [CHARACTER_ASSET_HANDOFF](docs/architecture/CHARACTER_ASSET_HANDOFF.md) (прежняя связка с закрытым производством [Factoria](https://github.com/alfuwerce-art/factoria)), [D94](docs/decisions/D94-g3-humanoid-modular-appearance.md) (отменён как стратегия по D95), [PARAMETRIC_WALK_PLAYBOOK](docs/agents/PARAMETRIC_WALK_PLAYBOOK.md), [UNIVERSAL_TRANSFER_PLAYBOOK](docs/agents/UNIVERSAL_TRANSFER_PLAYBOOK.md), [.github/workflows/character-docs.yml](.github/workflows/character-docs.yml). Историческое ревью `HUMAN_MALE_BASE_V1` — [решение от 21.11.2026](docs/decisions/2026-11-21-human-male-base-v1.md): `REVIEW_CLOSED / NOT_SELECTED`.

# HISTORICAL — ориентация для Claude (внешний ревьюер)

**Статус:** `HISTORICAL / SUPERSEDED`. Документ не описывает действующий порядок работы CubeGame, **не является** инструкцией по установке, подключению или использованию Claude и не даёт полномочий.

**Почему:** по [D96](../decisions/D96-ai-harness-unreal-research.md) единственные рабочие ИИ-исполнители проекта — **DeepSeek Harness и Codex**. Claude/Claude Code не используется ни как исполнитель, ни как субагент, ни как внешний API, ни как эталон оценки. Этот текст писался 2026-11-05 для внешнего архитектора-ревьюера Claude и содержал действовавшие тогда инструкции роли; они отменены.

## Где читать действующие правила

- [AGENTS](../../AGENTS.md) — роли, полномочия, Git-дисциплина и проверки.
- [Навыки DSH](SKILLS_INDEX.md) — девять проектных навыков `.dsh/skills`, включая `cubegame-doc-audit` и `cubegame-unity-change`.
- [ACTIVE_STAGE](../ACTIVE_STAGE.md) — что разрешено делать сейчас.
- [PROJECT_MEMORY](../../PROJECT_MEMORY.md) — межчатовая память.
- [MULTI_AGENT_WORKFLOW](MULTI_AGENT_WORKFLOW.md) — действующий протокол: DeepSeek Harness + Codex.
- [DEEPSEEK_HARNESS_SETUP](DEEPSEEK_HARNESS_SETUP.md) — локальная среда DeepSeek Harness.
- Действующие решения: [D95](../decisions/D95-single-repository-close-model-pipeline.md), [D96](../decisions/D96-ai-harness-unreal-research.md), [D97](../decisions/D97-dsh-local-profile-configuration.md).
- Архитектура и концепция: [ADR-0001](../architecture/ADR-0001-modular-monolith.md), [CONCEPT](../CONCEPT.md).

## Историческая ценность

Документ сохраняется как карта проекта на момент 2026-11-05: структура репозитория и `docs/`, таблица asmdef-модулей Unity-проекта (`CubeGame.Core` без ссылок на UnityEngine и зависимые сборки), подсистемы S01–S04, словарь статусов этапа (`ACCEPTED` присваивает только продюсер, максимум исполнителя — `READY_FOR_REVIEW`) и маркировка достоверности фактов (`VERIFIED_ALPHA`, `PROXY_NOT_ALPHA`, `ORIGINAL_NOT_ALPHA` и др.). Эти сведения не являются текущим состоянием: сверять с `ACTIVE_STAGE.md`, решениями и реальным кодом.

Исходный полный текст остаётся в истории Git (`git log -- docs/agents/CLAUDE_ONBOARDING.md`), но **не** является утверждённой процедурой. Не восстанавливать его как рабочие инструкции.

_При рассинхронизации доверять `AGENTS.md`, `docs/ACTIVE_STAGE.md` и последнему решению владельца._

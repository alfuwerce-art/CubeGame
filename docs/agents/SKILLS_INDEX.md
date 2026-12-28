# Профили CubeGame
Codex обнаруживает [cubegame-rig-animation](../../.agents/skills/cubegame-rig-animation/SKILL.md) в .agents/skills. Для движения, рига и манекенов это обязательный профиль. DSH открывает его через одноимённый файл в .dsh/skills. Другие профили DSH читать по пути при необходимости. Unity относится к историческим задачам, UE 5.9 — основной движок.

По локальному отчёту DSH обнаруживает девять навыков из `.dsh/skills`. Обнаружение не подтверждает установку сторонних программ или работу hook.

| Skill | Назначение |
|---|---|
| cubegame-doc-audit | Согласование документации, ссылок и решений |
| cubegame-feature-planning | Задание, зависимости, критерии приёмки |
| cubegame-unity-change | Изменение игрового Unity-кода |
| cubegame-unity-editor-automation | Узкая автоматизация Unity Editor/CLI |
| cubegame-debug-regression | Воспроизведение ошибки, исправление, регрессии |
| cubegame-voxel-asset | Создание одного оригинального игрового ассета |
| cubegame-rig-animation | Риг и анимация конкретного ассета |
| cubegame-art-validation | Проверка одного визуального результата |
| cubegame-unreal-spike | Изолированное исследование Unreal по разрешению |

Использовать один релевантный skill; не запускать все подряд. Вход — конкретный TASK, выход — измеряемый результат и воспроизводимые доказательства. Статус `READY_FOR_OWNER_REVIEW` ставится до решения владельца.

## Дополнительные локальные профили DSH
Состав зависит от ветки. Проверяй наличие .dsh/skills/<имя>/SKILL.md. В локальной базе bbc6bbd также есть профили cubegame-task-execution, cubegame-safe-asset-edit, cubegame-mesh-validation, cubegame-texture-material и cubegame-visual-loop. Для специализированных задач UE смотри доступные cubegame-ue-* по теме editor-control, asset-review, asset-optimization, geometry-scripting, surface-modeling, material-authoring, texture-graph, texture-baking, vegetation или visual-diagnostics. Они не заменяют обязательный профиль анимации.

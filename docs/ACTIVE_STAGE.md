# Контрольная точка · двуручный меч · 28.12.2026
- Поручение владельца — создать один удар двуручным мечом. Изолированная проба на мужском манекене UE 5.9, без изменений боя, локомоции и порядка ядра.
- Основа — codex/agent-workflow-02, def9f4366fc63fd07bc4ca9b3da3189514a7a41e. Рабочая ветка codex/two-hand-sword-cut, отдельное дерево .scratch/cut. Не включать изменения и историю исходной копии bbc6bbd.
- [Эталоны и проблемы](reports/UE59_ANIM_01_REPORT.md). Step 17 только визуальный ориентир, 18–20 UNKNOWN, обе TwoHandCleave REJECTED. Исходные материалы остаются локально.
- READY_FOR_OWNER_REVIEW · [клип, видеозапись, фазы и воспроизведение](reports/UE59_GREATSWORD_CUT.md). AS_Greatsword_Cut, 1,8 с при 60 Гц. Ключи и проверка в SwordCutCommandlet.cpp, просмотр с габаритным мечом через Cube.SwordReview. Клип из двуручной стойки возвращается в неё же.
- PASS — preflight, CubeGameEditor, риг, хват, проверка 79 314 вершин × 109 поз, неподвижный корень и капсула, запись пяти проходов в игре. Вблизи заметна складка у плеча. Вход из безоружного Idle, урон и боевой граф вне задачи. OWNER_ACCEPTANCE PENDING.
- Промежуточный a9f4a092c4a59592e3ff7fbd0f541c1611db69dc опубликован, SHA совпал. Итоговый SHA сверить через git rev-parse HEAD и git ls-remote --heads origin refs/heads/codex/two-hand-sword-cut.
- Далее — просмотр владельцем, без merge и изменения статуса приёмки.

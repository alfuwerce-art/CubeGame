---
name: cubegame-ue-visual-diagnostics
description: Produce and judge visual evidence of a CubeGame surface in Unreal Engine 5.9 — view states A–D with a single-tone material, diagnostic view modes, working capture paths, and the hard limit that a black frame is a capture defect, not a model verdict. Use before claiming that relief, material or silhouette is correct.
---

# CubeGame — визуальные доказательства (UE 5.9)

## Что требуется доказать

1. Рельеф существует в геометрии, а не в текстуре: однотонный серый материал, без normal map.
2. Крупная форма сохранена после детализации.
3. Материал согласован с формой (не «камуфляж»).
4. Вид с игровой дистанции.

## Обязательные состояния

| Состояние | Что показывает | Проверенный ассет |
|---|---|---|
| A | исходная геометрия, однотонный/служебный материал | `SM_SurfaceFoliage_Base` |
| B | детализированная геометрия, серый материал, без normal map | `SM_SurfaceFoliage_A_Gray` |
| C | детализированная геометрия с рабочими материалами | `SM_SurfaceFoliage_A` |
| C2 | оптимизированная геометрия с материалами | `SM_SurfaceFoliage_Optimized` |
| D | то же, что C, с игровой дистанции | камера с distance ×9–10 |

A и B — одинаковый ракурс и одинаковое окружение. Если рельеф пропадает при сером материале,
он не был создан в меше.

## Рабочий путь съёмки (проверен)

`EditorToolset.EditorAppToolset.OpenEditorForAsset` → `SceneCaptureToolset.ListEditorViewports`
→ `CaptureEditorViewport(viewportId, bShowUI=false)`. Кадры состояния A/B/C получены так
(`docs/reports/media/dsh_hardening_02/`), окружение Static Mesh Editor даёт нейтральный свет.

## Что не сработало (не повторять без новой гипотезы)

| Путь | Симптом | Вывод |
|---|---|---|
| `SceneCaptureToolset.Capture` (offscreen, `Lit`/`DetailLighting`) | чёрный кадр, одинаковый sha256 на разные режимы | отказ пути, а не модели |
| `SceneCapture2D` + `RenderTarget` + `export_render_target` | файлы пишутся без расширения и чёрные | нужен продуманный flush кадра; не использовать как основной путь |
| Ручная экспозиция (`AEM_MANUAL`, bias 8–12) на уровне/компоненте | затемнение всего кадра | не «чинить» съёмку глобальным светом |
| `ShowFlagsSetting` для Unlit/Wireframe | `unreal.ShowFlagsSetting` отсутствует | режимы вызывать из viewport, не из скрипта |

Диагностические режимы в редакторе зарегистрированы (`ListModes`: Lit, Unlit, Wireframe,
DetailLighting, LightingOnly, BaseColor, Normal, Roughness, SceneDepth, ShaderComplexity,
VisualizeNanite) — но кадры Roughness/SceneDepth/ShaderComplexity в этой задаче не получены.

## Как судить кадр

- Сначала проверить, что кадр не пустой (размер, яркость, отличимость от предыдущего).
- Описывать факт: «на гранях видны выступы ~10 см», а не «выглядит хорошо».
- Отделённо фиксировать дефекты в `docs/agents/experience/surface/visual-findings.json`
  с id, статусом и доказательством.

## Ограничения текущей модели

Изображения модель получает (кадры читаются и описываются), но оценка качественная и
субъективная: нет измерения яркости по областям, нет сравнения с референсом по метрике.
Поэтому визуальная оценка агента не заменяет приёмку владельца, а `Visual Quality Gate`
блокирует статус готовности, пока открытые визуальные дефекты не закрыты.

## Проверка

```
node tools/harness/cg.mjs surface gate
```
Гейт требует кадры A, B, C, D и отсутствие открытых дефектов; иначе `PARTIAL`.

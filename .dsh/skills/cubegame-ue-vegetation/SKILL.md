---
name: cubegame-ue-vegetation
description: Build volumetric CubeGame foliage in Unreal Engine 5.9 on top of voxel crown blocks — leaf groups as geometry on exposed faces, moss as a separate layer, instancing and LOD decisions. Use for tree crowns, bushes and any plant surface in the voxel-pixel style.
---

# CubeGame — объёмная листва и растительный слой (UE 5.9)

## Жёсткое ограничение владельца

Крупные воксельные блоки кроны остаются основой. Запрещено: Actor/Component/Static Mesh на
каждый лист, невидимые листья внутри объёма, замена кроны реалистичной растительностью,
накладывание картинки листвы на каждую грань куба.

Разрешено: небольшое число переиспользуемых шаблонов листовых групп, объединённых в один
оптимизированный Static Mesh.

## Три уровня

1. **Форма** — воксельная оболочка (`surface_relief.voxel_shell`: union + remove_hidden).
2. **Средний рельеф** — `leaf_groups`: на каждой внешней грани 5–7 групп на м², глубина
   12–16 см, второй перекрещённый лепесток у 35% групп, 15% групп — врез boolean.
3. **Мелкая фактура** — материал: base colour, normal, roughness (см. `cubegame-ue-material-authoring`).

## Проверенный результат

`SM_SurfaceFoliage_A`: 5 воксельных блоков 100 см → 20 внешних граней → 164 группы →
2159 треугольников, выступ до 8.35 см, силуэт +8…+18%, 101 КБ. Один ассет, ноль новых
Actor/Component.

## Что делать с мхом

Мох — отдельный растительный слой: подушки `append_sphere_lat_long` со squash 0.35–0.55,
слот материала 1, перекрытие края блока. Проверено: `SM_SurfaceMoss_A` — 540 треугольников,
7 компонент, `materialIds = [0, 1]`.

## Методы и их цена (измерено)

| Метод | Треугольники | Рельеф/1000 tri | Размер | Вывод |
|---|---|---|---|---|
| A — локальная геометрия | 2159 | 3.87 | 101 КБ | рабочий по умолчанию |
| B — displacement по карте высот | 8918 | 1.07 | 542 КБ | дорого; только для крупных плоскостей |
| C — крупная геометрия + запечённые карты | 854 | 8.59 | 42 КБ | дешёвый, мелкий силуэт в текстуре |

## Инстансирование

Группы 1/100/500 экземпляров созданы в `/Game/CubeGame/Tests/Surface/L_SurfaceLab`
(`Lab_Inst<count>_<i>`, 613 акторов). Замер кадровых времён для групп **не выполнен** —
не заявлять числа, которых нет.

## Ограничения и известный дефект

- Тонкие штампы (толщина 7 см при размере 34 см) читаются как пластины, а не листья —
  открытый дефект D1 в `docs/agents/experience/surface/visual-findings.json`.
- Процедурная карта базового цвета с крупным контрастом читается как камуфляж — дефект D2.
- Procedural Vegetation Editor в этой сборке **отсутствует** (`_unreal_proceduralvegetation*`
  не загружен) — маршрут не должен на него опираться.

## Проверка

```
node tools/harness/cg.mjs surface route --task foliage
node tools/harness/cg.mjs surface validate --sample foliage
node tools/harness/cg.mjs surface gate
```

Гейт вернёт `PARTIAL`, пока дефекты D1–D3 открыты: готовность без закрытых визуальных дефектов
не присваивается.

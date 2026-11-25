---
name: cubegame-ue-texture-graph
description: Inspect and author Texture Graph assets in Unreal Engine 5.9 through the TextureGraphToolset — list node types, build a small graph, validate it, export Texture2D maps. Use to decide whether Texture Graph is suitable for CubeGame surface maps, and to record what is verified versus merely available.
---

# CubeGame — Texture Graph (UE 5.9)

## Факт о доступности

Плагин загружен в этой сборке: модули `_unreal_texturegraph`, `_unreal_texturegrapheditor`,
`_unreal_texturegraphtoolset` присутствуют, и MCP-набор
`TextureGraphToolset.TextureGraphTools` зарегистрирован. Статус в реестре Harness —
`PARTIAL`: символы есть, ни один граф в задаче не создавался и не экспортировался.

Проверка: `node tools/harness/cg.mjs surface registry` → строка `texture-graph`.

## Инструменты (реальные имена MCP-инструментов)

Проверено в MATERIAL-01: набор зарегистрирован, 18 инструментов.

| Инструмент | Назначение |
|---|---|
| `TextureGraphToolset.TextureGraphTools.CreateTextureGraph` | создать ассет графа |
| `...ListNodeTypes` | все доступные типы узлов (для проверки, что узел существует) |
| `...AddNode`, `...AddInputParam`, `...AddOutput` | наполнить граф |
| `...ConnectPins`, `...SetPinValue`, `...SetNodeAlias` | связи, значения, имена |
| `...SetOutputSettings` | имя выхода, папка, пресет текстуры (компрессия/LODGroup/sRGB) |
| `...GetGraph`, `...GetGraphIssues` | чтение структуры и валидация графа |
| `...ExportTextureGraph` | выгрузка выходов в Texture2D |
| `...RemoveNode`, `...RemoveOutput`, `...RemoveInputParam`, `...DisconnectPins`, `...ListOutputs`, `...ListInputParams` | правка графа |

**Порядок, проверенный по инфраструктуре (прогон в редакторе — в `cg material resume`):**
`ListNodeTypes` → `CreateTextureGraph` → `AddInputParam` → `AddNode` → `ConnectPins` → `SetPinValue`
→ `AddOutput` + `SetOutputSettings` → `GetGraphIssues` (ноль ошибок) → `ExportTextureGraph`.
Перед первой постройкой полезно вызвать `get_symbol('TextureGraphToolset.TextureGraphTools.AddNode')`
и посмотреть фактическую сигнатуру: параметры у инструментов этой сборки не совпадают с примерами
из документации автоматически.

Инструментарий требует GUI-контекста ассета только для открытия графа; операции доступны из
MCP. `CreateTextureGraph` по описанию инструмента требует явного разрешения владельца.

## Порядок, который стоит применять

1. `ListNodeTypes` — убедиться, что нужный генератор (шум, свёртка, normal-from-height) есть.
2. `CreateTextureGraph` → `AddInputParam` (Scalar/Color) → `AddNode` → `ConnectPins` → `AddOutput`.
3. `GetGraphIssues` — ноль ошибок до выгрузки.
4. `ExportTextureGraph` в `/Game/CubeGame/Tests/Surface/Textures/`.
5. Проверить получившиеся текстуры через `cubegame-ue-material-authoring`: sRGB, сжатие, фильтр,
   мипы — экспорт не выставляет их автоматически под нужный тип карты.

## Почему это не основной путь CubeGame

Проверенный маршрут задачи использует процедурные карты, сгенерированные в Python
(`make_textures.py`) и проверенные валидатором: 16 карт, sRGB/сжатие/фильтр/мипы под
контролем. Texture Graph остаётся кандидатом на пересобираемые графы (например, «normal из
height»), но пока не подтверждён ни одним графом — не выдавать за проверенный инструмент.

## Ограничения

- Экспорт графа не гарантирует корректные настройки импорта: `srgb`, `compression_settings`,
  `filter`, `mip_gen_settings` проверять отдельно.
- Узлы помечаются как экспериментальные в UI; статус плагина в этой сборке — включён, но
  API-стабильность не подтверждена.
- Не использовать Texture Graph как способ «нарисовать» рельеф вместо геометрии.

## Проверка

```
node tools/harness/cg.mjs surface registry     # texture-graph: PARTIAL
node tools/harness/cg.mjs surface material     # настройки получившихся карт
```

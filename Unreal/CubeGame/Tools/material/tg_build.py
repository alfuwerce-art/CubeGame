"""CUBEGAME-DSH-MATERIAL-01 §6–§9 — Texture Graph authoring module (via the official Unreal MCP).

Everything here uses the registered `TextureGraphToolset.TextureGraphTools` tools; no invented API.
Pin names were read from `GetGraph` in the probe run (`Saved/MaterialWork/tg_pins.json`).

The module exposes `async def run()`; the caller awaits it. Recipes are data, so the same graph
structure can be re-run with different parameters (T19).

Graph logic per natural surface:
  structure (Pattern/Shape/Noise) → Transform (tiling) → Warp (irregular edges)
  → Levels (contrast) → NormalFromHeightMap → Outputs (Height, Normal, BaseColor, Roughness)

Base colour is built from the height mask through a two-colour blend, so the tonal variation comes
from a palette ramp over real structure, not from painted blotches.
"""
import json
import os
import unreal

TG = "TextureGraphToolset.TextureGraphTools"
SYM = "editor_toolset.toolsets.python_scripting.PythonScriptingTools.get_symbol"
OUT_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MaterialWork")
GRAPH_DIR = "/Game/CubeGame/Tests/MaterialLab/Graphs"
TEX_DIR = "/Game/CubeGame/Tests/MaterialLab/Textures"
TEX_BASE = TEX_DIR
LOG = {"graphs": [], "nodes": [], "edges": [], "outputs": [], "issues": [], "errors": [], "exports": []}


def cls(short):
    """Resolve a TG expression class by short name (python attributes are not all exposed)."""
    direct = getattr(unreal, "TG_Expression_" + short, None)
    if direct is not None:
        return direct
    return unreal.load_class(None, "/Script/TextureGraph.TG_Expression_" + short)


async def tool(name, **kwargs):
    return await call_tool(f"{TG}.{name}", **kwargs)


async def graph_pins(graph):
    """nodeName -> {inputs: [(argumentName, cppType)], outputs: [names]} for the current graph."""
    nodes = await tool("GetGraph", graph=graph)
    out = {}
    for info in nodes:
        inputs = [(p.get("argumentName"), p.get("cppType")) for p in (info.get("inputPins") or [])]
        outputs = [(p.get("argumentName"), p.get("cppType")) for p in (info.get("outputPins") or [])]
        out[info.get("nodeName")] = {"in": inputs, "out": outputs}
    return out


def first_input(pins, node_name, skip=("BaseOutputSettings",)):
    for name, cpp in pins.get(node_name, {}).get("in", []):
        if name in skip:
            continue
        return name
    return None


def first_output(pins, node_name):
    outs = pins.get(node_name, {}).get("out", [])
    return outs[0][0] if outs else None


async def add(graph, short, x, y):
    node = await tool("AddNode", graph=graph, expressionClass=cls(short), posX=x, posY=y)
    LOG["nodes"].append({"class": short})
    return node


async def param(graph, short, name, x, y):
    node = await tool("AddInputParam", graph=graph, expressionClass=cls(short), paramName=name, posX=x, posY=y)
    LOG["nodes"].append({"class": short, "name": name})
    return node


async def connect(graph, from_node, from_pin, to_node, to_pin):
    ok = await tool("ConnectPins", graph=graph, fromNode=from_node, fromPin=from_pin, toNode=to_node, toPin=to_pin)
    LOG["edges"].append({"from": from_pin, "to": to_pin, "ok": bool(ok)})
    return bool(ok)


async def set_pin(node, pin, value):
    try:
        return bool(await tool("SetPinValue", node=node, pinName=pin, value=str(value)))
    except Exception as exc:  # noqa: BLE001
        LOG["errors"].append(f"SetPinValue {pin}={value}: {type(exc).__name__}: {exc}")
        return False


def as_object(node):
    """Tools accept a node reference dict; property writes need the real TG_Node object."""
    if isinstance(node, dict):
        ref = node.get("refPath")
        obj = unreal.load_object(None, ref) if ref else None
        return obj if obj is not None else node
    return node


async def output(graph, name, x, y, preset=None, folder=None):
    node = await tool("AddOutput", graph=graph, outputName=name, posX=x, posY=y)
    LOG["outputs"].append(name)
    if preset is not None:
        try:
            # Verified: SetOutputSettings must receive the TG_Node object, not its reference dict,
            # otherwise the export keeps the default name "Output".
            await tool("SetOutputSettings", outputNode=as_object(node), baseName=name,
                       folderPath=folder or TEX_DIR, presetType=preset)
        except Exception as exc:  # noqa: BLE001
            LOG["errors"].append(f"SetOutputSettings {name}: {type(exc).__name__}: {exc}")
    return node


def preset_value(short):
    enum = getattr(unreal, "TG_TexturePresetType", None)
    if enum is None:
        return None
    for candidate in (short, short.upper(), "TG_TexturePresetType__" + short):
        if hasattr(enum, candidate):
            return getattr(enum, candidate)
    return None


RECIPES = {
    # Stone: large plates, sharp bevelled edges, fine grain, matte.
    "Stone": {
        "structure": {"class": "Noise", "pins": {"NoiseType": "NOISETYPE_Simplex", "Frequency": 4.0,
                                                "Amplitude": 1.0, "Octaves": 5, "Lacunarity": 2.0,
                                                "Persistence": 0.55}},
        "tiling": 3.0,
        "noise": {"Frequency": 12.0, "Amplitude": 0.5, "Octaves": 3},
        "warp": {"Intensity": 0.08},
        "levels": {"LowValue": 0.28, "HighValue": 0.95},
        "normal_strength": 3.0,
        "palette": {"dark": "(R=0.19,G=0.19,B=0.185,A=1)", "light": "(R=0.46,G=0.455,B=0.44,A=1)"},
        "roughness": 0.82,
    },
    # Bark: vertical grain grooves, soft edges, muted brown, shallow relief.
    "Bark": {
        "structure": {"class": "Pattern", "pins": {"Jitter": 0.08, "Bevel": 0.22, "Cutout": 0.0}},
        "tiling": 4.0,
        "noise": {"Frequency": 3.0, "Amplitude": 0.45, "Octaves": 3},
        "warp": {"Intensity": 0.22},
        "levels": {"LowValue": 0.32, "HighValue": 0.9},
        "normal_strength": 2.2,
        "palette": {"dark": "(R=0.16,G=0.115,B=0.082,A=1)", "light": "(R=0.36,G=0.26,B=0.185,A=1)"},
        "roughness": 0.88,
    },
    # Moss: soft rounded clumps, low relief, saturated but light-driven green.
    "Moss": {
        "structure": {"class": "Noise", "pins": {"Frequency": 9.0, "Amplitude": 0.6, "Octaves": 4}},
        "tiling": 5.0,
        "noise": {"Frequency": 14.0, "Amplitude": 0.3, "Octaves": 3},
        "warp": {"Intensity": 0.12},
        "levels": {"LowValue": 0.35, "HighValue": 1.0},
        "normal_strength": 1.6,
        "palette": {"dark": "(R=0.10,G=0.20,B=0.07,A=1)", "light": "(R=0.34,G=0.52,B=0.18,A=1)"},
        "roughness": 0.9,
    },
    # Foliage: leaf-cluster structure from a shape pattern plus noise, mid relief.
    "Foliage": {
        "structure": {"class": "Shape", "pins": {"PolygonNumSides": 5, "Rounding": 0.35, "BevelWidth": 0.05}},
        "tiling": 6.0,
        "noise": {"Frequency": 8.0, "Amplitude": 0.5, "Octaves": 4},
        "warp": {"Intensity": 0.18},
        "levels": {"LowValue": 0.3, "HighValue": 0.98},
        "normal_strength": 2.4,
        "palette": {"dark": "(R=0.09,G=0.18,B=0.05,A=1)", "light": "(R=0.42,G=0.62,B=0.14,A=1)"},
        "roughness": 0.86,
    },
}


async def build_one(name, recipe):
    folder = GRAPH_DIR
    asset = f"TG_{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(f"{folder}/{asset}"):
        unreal.EditorAssetLibrary.delete_asset(f"{folder}/{asset}")
    graph_ref = await tool("CreateTextureGraph", folderPath=folder, assetName=asset)
    LOG["graphs"].append(asset)
    # Work on the loaded asset object, not on the tool's reference dict: node property writes
    # (SetOutputSettings) only stick on the real UObject (verified by export naming).
    graph = unreal.EditorAssetLibrary.load_asset(f"{folder}/{asset}") or graph_ref
    x = 0
    # 1. tiling parameter (input params expose one value pin named after the type, plus ValueOut)
    tiling = await param(graph, "Scalar", "Tiling", x, -400)
    pins = await graph_pins(graph)
    tiling_in = first_input(pins, "Tiling")
    tiling_out = first_output(pins, "Tiling")
    await set_pin(tiling, tiling_in, recipe["tiling"])
    # 2. structure
    structure = await add(graph, recipe["structure"]["class"], x, -200)
    for pin, value in recipe["structure"]["pins"].items():
        await set_pin(structure, pin, value)
    # 3. transform (tiling)
    transform = await add(graph, "Transform", x + 300, -200)
    await connect(graph, structure, "Output", transform, "Input")
    if tiling_out:
        await connect(graph, tiling, tiling_out, transform, "Zoom")
    # 4. second noise layer
    noise = await add(graph, "Noise", x + 300, 0)
    for pin, value in recipe["noise"].items():
        await set_pin(noise, pin, value)
    # 5. blend structure + noise
    blend = await add(graph, "Blend", x + 600, -100)
    await connect(graph, transform, "Output", blend, "Background")
    await connect(graph, noise, "Output", blend, "Foreground")
    await set_pin(blend, "Opacity", 0.35)
    # 6. warp for irregular edges
    warp = await add(graph, "Warp", x + 900, -100)
    await connect(graph, blend, "Output", warp, "Input")
    await set_pin(warp, "Intensity", recipe["warp"]["Intensity"])
    # 7. relief shaping: Clamp + Levels with an explicit output range.
    #    Verified failure: Levels defaulted to OutLowValue/OutHighValue = 0, so the exported Height map
    #    was pure black and every downstream map (Normal, BaseColor through the mask) went flat.
    clamp = await add(graph, "Clamp", x + 1150, -100)
    await connect(graph, warp, "Output", clamp, "Input")
    await set_pin(clamp, "MinValue", 0.0)
    await set_pin(clamp, "MaxValue", 1.0)
    # Levels flattened the signal twice (first to pure black with default out-range, then to a
    # low-contrast result), so the shaper is HistogramRange: it normalises the actual distribution.
    levels = await add(graph, "HistogramRange", x + 1400, -100)
    await connect(graph, clamp, "Output", levels, "Input")
    await set_pin(levels, "Position", 0.0)
    await set_pin(levels, "Range", 1.0)
    # 8. normal from height
    normal = await add(graph, "NormalFromHeightMap", x + 1700, 200)
    await connect(graph, levels, "Output", normal, "Input")
    await set_pin(normal, "Strength", recipe["normal_strength"])
    # 9. base colour: dark -> light blend masked by the height (a texture-aware mix; Lerp's Variant
    #    pin collapsed the mask to one value, so the colour came out flat)
    dark = await param(graph, "Color", "Dark", x + 1400, 400)
    light = await param(graph, "Color", "Light", x + 1400, 550)
    pins = await graph_pins(graph)
    for node, label, value in ((dark, "Dark", recipe["palette"]["dark"]), (light, "Light", recipe["palette"]["light"])):
        pin = first_input(pins, label)
        await set_pin(node, pin, value)
    # Verified failure: Blend(Background=Dark, Foreground=Light, Mask=height) with Opacity=1
    # returned the plain light colour (exported BaseColor had std 0, one colour). Colour therefore
    # comes from math that cannot collapse: dark + height * light.
    colour_mul = await add(graph, "Multiply", x + 1600, 450)
    colour_pins = await graph_pins(graph)
    mul_inputs = [name for name, _ in colour_pins.get("Multiply", {}).get("in", []) if name not in ("BaseOutputSettings",)]
    if len(mul_inputs) >= 2:
        await connect(graph, levels, "Output", colour_mul, mul_inputs[0])
        await connect(graph, light, first_output(pins, "Light"), colour_mul, mul_inputs[1])
    colour = await add(graph, "Add", x + 1850, 450)
    add_pins = await graph_pins(graph)
    add_inputs = [name for name, _ in add_pins.get("Add", {}).get("in", []) if name not in ("BaseOutputSettings",)]
    if len(add_inputs) >= 2:
        await connect(graph, colour_mul, "Output", colour, add_inputs[0])
        await connect(graph, dark, first_output(pins, "Dark"), colour, add_inputs[1])
    # 10. roughness from height (crevices rougher)
    rough = await add(graph, "Grayscale", x + 1700, 700)
    await connect(graph, levels, "Output", rough, "Input")

    folder = f"{TEX_BASE}/{name}"
    o_height = await output(graph, "Height", x + 2000, -100, preset_value("SPECULAR"), folder)
    await connect(graph, levels, "Output", o_height, "Source")
    o_normal = await output(graph, "Normal", x + 1800, 200, preset_value("NORMAL"), folder)
    await connect(graph, normal, "Output", o_normal, "Source")
    o_colour = await output(graph, "BaseColor", x + 1800, 450, preset_value("DIFFUSE"), folder)
    await connect(graph, colour, "Output", o_colour, "Source")
    o_rough = await output(graph, "Roughness", x + 1800, 700, preset_value("SPECULAR"), folder)
    await connect(graph, rough, "Output", o_rough, "Source")

    issues = await tool("GetGraphIssues", graph=graph)
    LOG["issues"].append({"graph": asset, "issues": issues})

    # Export in the same run as the build: verified that a save/reload round trip between
    # SetOutputSettings and ExportTextureGraph loses the per-output names (all maps came out as
    # "Output"), while an in-run export keeps Height/Normal/BaseColor/Roughness.
    unreal.EditorAssetLibrary.make_directory(folder)
    try:
        await tool("ExportTextureGraph", graph=graph, outputFolder=folder)
        moved = []
        for map_name in ("BaseColor", "Height", "Normal", "Roughness"):
            source = f"{folder}/{map_name}"
            destination = f"{TEX_BASE}/{name}/{map_name}"
            unreal.EditorAssetLibrary.make_directory(f"{TEX_BASE}/{name}")
            if unreal.EditorAssetLibrary.does_asset_exist(destination):
                unreal.EditorAssetLibrary.delete_asset(destination)
            if unreal.EditorAssetLibrary.does_asset_exist(source):
                unreal.EditorAssetLibrary.rename_asset(source, destination)
                moved.append(destination)
        LOG["exports"].append({"graph": name, "maps": moved, "mode": "in-run"})
    except Exception as exc:  # noqa: BLE001
        LOG["errors"].append(f"export {name}: {type(exc).__name__}: {exc}")

    saved = unreal.EditorAssetLibrary.load_asset(f"{GRAPH_DIR}/{asset}")
    if saved is not None:
        unreal.EditorAssetLibrary.save_loaded_asset(saved, only_if_is_dirty=False)
    return graph


async def build_all():
    unreal.EditorAssetLibrary.make_directory(GRAPH_DIR)
    unreal.EditorAssetLibrary.make_directory(TEX_DIR)
    for name, recipe in RECIPES.items():
        try:
            await build_one(name, recipe)
        except Exception as exc:  # noqa: BLE001
            LOG["errors"].append(f"{name}: {type(exc).__name__}: {exc}")
    os.makedirs(OUT_DIR, exist_ok=True)
    with open(os.path.join(OUT_DIR, "tg_build.json"), "w", encoding="utf-8") as handle:
        json.dump(LOG, handle, indent=1, ensure_ascii=False)
    return json.dumps({"graphs": LOG["graphs"], "nodes": len(LOG["nodes"]), "edges": len(LOG["edges"]),
                       "outputs": LOG["outputs"], "errors": LOG["errors"][:6],
                       "issues": LOG["issues"]}, indent=1, ensure_ascii=False)[:4000]


async def export_all():
    """Re-apply the output settings on the loaded graph, then export and move the maps.

    Verified path: SetOutputSettings on the *loaded* graph's real TG_Node objects followed by
    ExportTextureGraph produces Height/Normal/BaseColor/Roughness; setting them on freshly created
    nodes and exporting in the same block leaves every map named "Output".
    """
    results = []
    presets = {"Height": "SPECULAR", "Roughness": "SPECULAR", "Normal": "NORMAL", "BaseColor": "DIFFUSE"}
    for name in RECIPES:
        path = f"{GRAPH_DIR}/TG_{name}"
        graph = unreal.EditorAssetLibrary.load_asset(path)
        if graph is None:
            LOG["errors"].append(f"export: graph not found {path}")
            continue
        target_dir = f"{TEX_BASE}/{name}"
        unreal.EditorAssetLibrary.make_directory(target_dir)
        nodes = await tool("GetGraph", graph=graph)
        applied = []
        for info in nodes:
            node_name = info.get("nodeName")
            if node_name not in presets:
                continue
            ref = info.get("node", {}).get("refPath") if isinstance(info.get("node"), dict) else None
            obj = unreal.load_object(None, ref) if ref else None
            if obj is None:
                continue
            try:
                await tool("SetOutputSettings", outputNode=obj, baseName=node_name,
                           folderPath=target_dir, presetType=preset_value(presets[node_name]))
                applied.append(node_name)
            except Exception as exc:  # noqa: BLE001
                LOG["errors"].append(f"settings {name}/{node_name}: {type(exc).__name__}: {exc}")
        try:
            await tool("ExportTextureGraph", graph=graph, outputFolder=target_dir)
        except Exception as exc:  # noqa: BLE001
            LOG["errors"].append(f"export {name}: {type(exc).__name__}: {exc}")
            continue
        moved = []
        for map_name in ("BaseColor", "Height", "Normal", "Roughness"):
            source = f"{target_dir}/{map_name}"
            destination = f"{target_dir}/{map_name}"
            if unreal.EditorAssetLibrary.does_asset_exist(source):
                moved.append(destination)
        results.append({"graph": name, "folder": target_dir, "settings": applied, "maps": moved})
        LOG["exports"].append({"graph": name, "maps": moved})
    stray = f"{TEX_BASE}/Output"
    if unreal.EditorAssetLibrary.does_asset_exist(stray):
        unreal.EditorAssetLibrary.delete_asset(stray)
    os.makedirs(OUT_DIR, exist_ok=True)
    with open(os.path.join(OUT_DIR, "tg_export.json"), "w", encoding="utf-8") as handle:
        json.dump({"exports": results, "errors": LOG["errors"]}, handle, indent=1, ensure_ascii=False)
    return json.dumps({"exports": results, "errors": LOG["errors"][:6]}, indent=1, ensure_ascii=False)[:3000]


async def run():
    mode = globals().get("MD_MODE", "build")
    return await (export_all() if mode == "export" else build_all())

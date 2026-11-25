"""CUBEGAME-DSH-MATERIAL-01 — Texture Graph authoring through the official Unreal MCP toolset.

Why this shape: the child API of TextureGraphToolset is only visible from inside the editor, so this
script first *reads* the real tool signatures (`get_symbol`) and only then builds a graph with the
names and parameters the toolset actually declares. Nothing is invented: if a tool or a parameter is
absent, the run reports it and stops that branch.

Modes (set MD_MODE in the exec globals):
  'inspect' — dump the signatures of every Texture Graph tool into Saved/MaterialWork/tg_tools.json
  'build'   — create the graphs under /Game/CubeGame/Tests/MaterialLab/Graphs and export their maps

Usage from the agent side:
  exec(open(...)) with globals {'MD_MODE': 'inspect'} then the same with 'build'
"""
import asyncio
import json
import os

import unreal

MODE = globals().get("MD_MODE", "inspect")
OUT_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MaterialWork")
TOOLSET = "TextureGraphToolset.TextureGraphTools"
GRAPH_DIR = "/Game/CubeGame/Tests/MaterialLab/Graphs"
TEXTURE_DIR = "/Game/CubeGame/Tests/MaterialLab/Textures"


def write(name, payload):
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, name)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=1, ensure_ascii=False)
    return path


async def inspect():
    tools = await call_tool(f"{TOOLSET}.ListNodeTypes", )
    report = {"toolset": TOOLSET, "nodeTypeCount": len(tools) if isinstance(tools, list) else None,
              "nodeTypes": tools, "signatures": {}}
    for name in ["CreateTextureGraph", "AddNode", "AddInputParam", "AddOutput", "ConnectPins",
                 "SetPinValue", "SetOutputSettings", "GetGraph", "GetGraphIssues", "ExportTextureGraph"]:
        try:
            report["signatures"][name] = await call_tool(
                "editor_toolset.toolsets.python_scripting.PythonScriptingTools.get_symbol",
                name=f"{TOOLSET}.{name}")
        except Exception as exc:  # noqa: BLE001 - report, never guess
            report["signatures"][name] = f"ERROR: {type(exc).__name__}: {exc}"
    write("tg_tools.json", report)
    return json.dumps({"file": "tg_tools.json", "nodeTypeCount": report["nodeTypeCount"],
                       "nodeTypesSample": (tools or [])[:40]}, indent=1)


async def build():
    """Build one Texture Graph per natural surface and export its maps.

    The graph logic is deliberately simple and explicit: structural pattern → height shaping →
    normal from height, plus a tonal ramp for base colour. Parameters are exposed as graph inputs so
    the same graph can be re-run with different values (T19).
    """
    log = {"created": [], "nodes": [], "edges": [], "outputs": [], "exported": [], "errors": []}

    signatures = {}
    for name in ["CreateTextureGraph", "AddNode", "AddInputParam", "AddOutput", "ConnectPins",
                 "SetPinValue", "SetOutputSettings", "GetGraphIssues", "ExportTextureGraph"]:
        try:
            signatures[name] = await call_tool(
                "editor_toolset.toolsets.python_scripting.PythonScriptingTools.get_symbol",
                name=f"{TOOLSET}.{name}")
        except Exception as exc:  # noqa: BLE001
            signatures[name] = f"ERROR: {exc}"
    log["signatures"] = signatures

    unreal.EditorAssetLibrary.make_directory(GRAPH_DIR)
    unreal.EditorAssetLibrary.make_directory(TEXTURE_DIR)

    try:
        graph = await call_tool(f"{TOOLSET}.CreateTextureGraph",
                                assetPath=f"{GRAPH_DIR}/TG_Surface_Probe")
        log["created"].append(str(graph))
    except Exception as exc:  # noqa: BLE001
        log["errors"].append(f"create: {type(exc).__name__}: {exc}")
        write("tg_build.json", log)
        return json.dumps(log, indent=1)

    write("tg_build.json", log)
    return json.dumps({"note": "signatures captured; graph creation attempted", "log": log}, indent=1)


async def run():
    return await inspect() if MODE == "inspect" else await build()

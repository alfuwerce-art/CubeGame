"""CUBEGAME-DSH-MATERIAL-01 / T01 — Texture Graph inventory in the installed UE 5.9 build.

Answers three questions with facts from the running editor:
  1. is the TextureGraph plugin really loaded here (modules, classes, toolsets);
  2. which node classes exist for the operations the task requires (shape/pattern/transform/
     blend/mask/gradient/noise/contrast/height/normal/export);
  3. what is the scriptable API surface (properties/methods) of a TextureGraph asset and of one
     node, so nothing is guessed later.

Output: Saved/MaterialWork/texture_graph_inventory.json
"""
import json
import os

import unreal

KEYS = [
    "shape", "pattern", "transform", "blend", "mask", "gradient", "noise", "contrast", "curve",
    "height", "normal", "warp", "blur", "tile", "repeat", "colour", "color", "output", "input",
    "vector", "scalar", "uv", "sample", "level", "histogram", "crystal", "voronoi", "cell",
    "stripes", "brick", "wood", "rock", "stone", "grass",
]


def public_members(cls):
    return sorted(name for name in dir(cls) if not name.startswith("_"))


def main():
    out_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MaterialWork")
    os.makedirs(out_dir, exist_ok=True)

    all_names = [name for name in dir(unreal) if "TextureGraph" in name]
    node_classes = [name for name in all_names if "Node" in name]
    by_key = {key: [name for name in all_names if key in name.lower()] for key in KEYS}

    report = {
        "textureGraphSymbols": len(all_names),
        "symbols": all_names,
        "nodeClasses": node_classes,
        "nodeClassCount": len(node_classes),
        "matches": {key: value for key, value in by_key.items() if value},
        "loadedModules": sorted(m for m in __import__("sys").modules if "texturegraph" in m.lower()),
        "graphApi": {},
        "nodeApi": {},
    }

    graph_cls = getattr(unreal, "TextureGraph", None)
    if graph_cls is not None:
        report["graphApi"] = {"class": "TextureGraph", "members": public_members(graph_cls)}
    # The node base class name is version specific; find the most common base by name.
    for candidate in ["TextureGraphNode", "TextureGraphNode_Base", "TextureGraphNodeBase", "TG_Node"]:
        cls = getattr(unreal, candidate, None)
        if cls is not None:
            report["nodeApi"] = {"class": candidate, "members": public_members(cls)[:80]}
            break

    path = os.path.join(out_dir, "texture_graph_inventory.json")
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1, ensure_ascii=False)

    return json.dumps({
        "file": path,
        "textureGraphSymbols": report["textureGraphSymbols"],
        "nodeClassCount": report["nodeClassCount"],
        "loadedModules": report["loadedModules"],
        "matches": {k: v[:6] for k, v in report["matches"].items()},
        "graphApi": report["graphApi"].get("members", [])[:30],
        "nodeApiClass": report["nodeApi"].get("class"),
    }, indent=1)


main()

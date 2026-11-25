"""MATERIAL-01 / T12 — read back the settings of the 16 Texture Graph maps.

Texture Graph writes the texture settings from the output preset, so the question is factual: did
NORMAL/DIFFUSE/SPECULAR presets produce the right sRGB, compression and mip settings without manual
fixing? This script only reads.
"""
import json
import os

import unreal

TEX = "/Game/CubeGame/Tests/MaterialLab/Textures"
OUT_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MaterialWork")
RESULT = {"textures": [], "errors": []}

for surface in ("Stone", "Bark", "Moss", "Foliage"):
    for map_name in ("BaseColor", "Normal", "Roughness", "Height"):
        path = f"{TEX}/{surface}/{map_name}"
        texture = unreal.EditorAssetLibrary.load_asset(path)
        if texture is None:
            RESULT["errors"].append(f"missing {path}")
            continue
        def read(prop):
            try:
                return str(texture.get_editor_property(prop))
            except Exception as exc:  # noqa: BLE001
                return f"ERR {exc}"
        size = None
        try:
            platform_data = texture.get_platform_data()
            size = [platform_data.get_size_x(), platform_data.get_size_y()]
        except Exception:
            size = None
        RESULT["textures"].append({
            "asset": path,
            "srgb": read("srgb"),
            "compression": read("compression_settings"),
            "filter": read("filter"),
            "mipGen": read("mip_gen_settings"),
            "lodGroup": read("lod_group") if hasattr(texture, "get_editor_property") else None,
            "size": size,
        })

os.makedirs(OUT_DIR, exist_ok=True)
with open(os.path.join(OUT_DIR, "tg_texture_settings.json"), "w", encoding="utf-8") as handle:
    json.dump(RESULT, handle, indent=1, ensure_ascii=False)
json.dumps({"count": len(RESULT["textures"]), "errors": RESULT["errors"],
            "sample": RESULT["textures"][:4]}, indent=1, ensure_ascii=False)[:2500]

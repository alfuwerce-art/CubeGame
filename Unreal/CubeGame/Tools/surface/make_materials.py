"""T09 / §14 — material authoring for the surface samples.

Creates one master Material per natural surface (foliage, bark, stone, moss) plus a
single-tone grey material for the A/B volume test states. Maps are connected to the
material inputs with the real MaterialEditingLibrary API; every connection is verified by
reading the compiled material back, not by assuming the call worked.

Output: /Game/CubeGame/Tests/Surface/Materials/M_Surface{Name}, M_SurfaceGray
        Saved/SurfaceWork/materials.json
"""
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

MAT_DIR = "/Game/CubeGame/Tests/Surface/Materials"
TEX_DIR = "/Game/CubeGame/Tests/Surface/Textures"
SAMPLES_DIR = sc.WORK_ROOT + "/Samples"
RESULT = {"materials": [], "errors": [], "assignments": []}


def load(path):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if asset is None:
        raise RuntimeError(f"missing asset: {path}")
    return asset


def create_material(name):
    path = f"{MAT_DIR}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, MAT_DIR, unreal.Material, unreal.MaterialFactoryNew(),
    )
    if material is None:
        raise RuntimeError(f"material asset not created: {path}")
    return material, path


def add_sample(material, texture_path, x, y, parameter_name):
    expression = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionTextureSampleParameter2D, x, y,
    )
    texture = load(texture_path)
    expression.set_editor_property("texture", texture)
    expression.set_editor_property("parameter_name", parameter_name)
    return expression


def textured_material(name, surface):
    material, path = create_material(name)
    base = add_sample(material, f"{TEX_DIR}/T_Surface{surface}_BC", -400, -200, "BaseColor")
    normal = add_sample(material, f"{TEX_DIR}/T_Surface{surface}_N", -400, 100, "Normal")
    rough = add_sample(material, f"{TEX_DIR}/T_Surface{surface}_R", -400, 400, "Roughness")
    unreal.MaterialEditingLibrary.connect_material_property(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    unreal.MaterialEditingLibrary.connect_material_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    unreal.MaterialEditingLibrary.connect_material_property(rough, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    unreal.MaterialEditingLibrary.layout_material_expressions(material)
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    return material, path


def gray_material(name="M_SurfaceGray", value=0.35, roughness=0.55):
    material, path = create_material(name)
    colour = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionConstant3Vector, -400, -200,
    )
    colour.set_editor_property("constant", unreal.LinearColor(value, value, value, 1.0))
    rough = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionConstant, -400, 100,
    )
    rough.set_editor_property("r", float(roughness))
    unreal.MaterialEditingLibrary.connect_material_property(colour, "", unreal.MaterialProperty.MP_BASE_COLOR)
    unreal.MaterialEditingLibrary.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    unreal.MaterialEditingLibrary.layout_material_expressions(material)
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    return material, path


def describe(material, path, inputs):
    """Verify the compiled material: which expression feeds each input, shader stats, textures."""
    used = []
    for name in inputs:
        entry = {"input": name}
        try:
            prop = getattr(unreal.MaterialProperty, name)
            node = unreal.MaterialEditingLibrary.get_material_property_input_node(material, prop)
            output = unreal.MaterialEditingLibrary.get_material_property_input_node_output_name(material, prop)
            entry["connected"] = node.get_name() if node is not None else None
            entry["output"] = str(output)
        except Exception as exc:  # noqa: BLE001
            entry["error"] = str(exc)
        used.append(entry)
    stats = {}
    try:
        raw = unreal.MaterialEditingLibrary.get_statistics(material)
        stats = {key: getattr(raw, key) for key in dir(raw) if not key.startswith("_") and
                 isinstance(getattr(raw, key, None), (int, float, str, bool))}
    except Exception as exc:  # noqa: BLE001
        stats = {"error": str(exc)}
    textures = []
    try:
        textures = [t.get_path_name() for t in unreal.MaterialEditingLibrary.get_used_textures(material)]
    except Exception as exc:  # noqa: BLE001
        textures = [f"ERROR: {exc}"]
    return {
        "asset": path,
        "class": material.get_class().get_name(),
        "bytes": sc.content_size_bytes(path),
        "expressions": len(unreal.MaterialEditingLibrary.get_material_expressions(material)),
        "inputs": used,
        "shaderStatistics": stats,
        "usedTextures": textures,
    }


def assign(mesh_path, material_paths):
    mesh = load(mesh_path)
    materials = [unreal.StaticMaterial(material_interface=load(path), material_slot_name=f"Slot{index}")
                 for index, path in enumerate(material_paths)]
    mesh.set_editor_property("static_materials", materials)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
    slots = mesh.get_editor_property("static_materials")
    return {"mesh": mesh_path, "slots": [str(slot.material_interface.get_path_name()) for slot in slots]}


def main():
    unreal.EditorAssetLibrary.make_directory(MAT_DIR)
    try:
        gray, gray_path = gray_material()
        RESULT["materials"].append(describe(gray, gray_path, ["MP_BASE_COLOR", "MP_ROUGHNESS"]))
    except Exception as exc:  # noqa: BLE001
        RESULT["errors"].append(f"gray: {exc}\n{traceback.format_exc()}")

    produced = {}
    for surface in ["Foliage", "Bark", "Stone", "Moss"]:
        try:
            material, path = textured_material(f"M_Surface{surface}", surface)
            produced[surface] = path
            RESULT["materials"].append(describe(material, path,
                                                ["MP_BASE_COLOR", "MP_NORMAL", "MP_ROUGHNESS"]))
        except Exception as exc:  # noqa: BLE001
            RESULT["errors"].append(f"{surface}: {exc}\n{traceback.format_exc()}")

    # Apply the finished materials: state C of the volume test.
    plan = {
        "SM_SurfaceFoliage_A": [produced.get("Foliage")],
        "SM_SurfaceBark_A": [produced.get("Bark")],
        "SM_SurfaceStone_A": [produced.get("Stone")],
        "SM_SurfaceMoss_A": [produced.get("Stone"), produced.get("Moss")],
    }
    for mesh_name, paths in plan.items():
        if any(path is None for path in paths):
            RESULT["errors"].append(f"assignment skipped (missing material): {mesh_name}")
            continue
        try:
            RESULT["assignments"].append(assign(f"{SAMPLES_DIR}/{mesh_name}", paths))
        except Exception as exc:  # noqa: BLE001
            RESULT["errors"].append(f"assign {mesh_name}: {exc}\n{traceback.format_exc()}")

    RESULT["file"] = sc.write_json("materials.json", RESULT)
    return {"materials": len(RESULT["materials"]), "assignments": len(RESULT["assignments"]),
            "errors": RESULT["errors"]}


main()

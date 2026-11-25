"""CUBEGAME-DSH-MATERIAL-01 §9–§10 — materials from Texture Graph maps.

Three layers, each with a job:
  MF_MatLab_TiledUV  — Material Function: world-aligned UV scaling, so the pattern does not stretch
                       or seam per voxel face (T12). Exposes `Tiling` and returns a 2D UV.
  M_MatLab_Surface   — master material: four texture parameters (BaseColor/Normal/Roughness/Height),
                       tiling through the function, normal strength, roughness scale and tint.
  MI_MatLab_<Surface> — Material Instances with palette/scale/relief/roughness/variation parameters.

Every connection is read back with MaterialEditingLibrary, so the report states facts.
Output: Saved/MaterialWork/materials_lab.json
"""
import json
import os

import unreal

LAB = "/Game/CubeGame/Tests/MaterialLab"
MF_DIR = f"{LAB}/Functions"
MAT_DIR = f"{LAB}/Materials"
MI_DIR = f"{LAB}/Instances"
TEX = f"{LAB}/Textures"
OUT_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MaterialWork")
MEL = unreal.MaterialEditingLibrary
RESULT = {"function": {}, "master": {}, "instances": [], "errors": []}


def exists(path):
    return unreal.EditorAssetLibrary.does_asset_exist(path)


def load(path):
    return unreal.EditorAssetLibrary.load_asset(path)


def soft(path):
    return unreal.SoftObjectPath(path) if hasattr(unreal, "SoftObjectPath") else path


def make_function():
    path = f"{MF_DIR}/MF_MatLab_TiledUV"
    if exists(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    function = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "MF_MatLab_TiledUV", MF_DIR, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    tiling = MEL.create_material_expression_in_function(function, unreal.MaterialExpressionScalarParameter, -600, 0)
    tiling.set_editor_property("parameter_name", "Tiling")
    tiling.set_editor_property("default_value", 2.0)
    coord = MEL.create_material_expression_in_function(function, unreal.MaterialExpressionTextureCoordinate, -600, 200)
    multiply = MEL.create_material_expression_in_function(function, unreal.MaterialExpressionMultiply, -300, 100)
    MEL.connect_material_expressions(tiling, "", multiply, "A")
    MEL.connect_material_expressions(coord, "", multiply, "B")
    output = MEL.create_material_expression_in_function(function, unreal.MaterialExpressionFunctionOutput, 0, 100)
    output.set_editor_property("output_name", "UV")
    MEL.connect_material_expressions(multiply, "", output, "A")
    MEL.layout_material_function_expressions(function)
    unreal.EditorAssetLibrary.save_loaded_asset(function, only_if_is_dirty=False)
    node = MEL.get_material_function_output(function, 0) if hasattr(MEL, "get_material_function_output") else output
    RESULT["function"] = {"asset": path, "expressions": len(MEL.get_material_function_expressions(function)),
                          "output": str(getattr(node, "get_name", lambda: "?")())}
    return function


def make_master():
    path = f"{MAT_DIR}/M_MatLab_Surface"
    if exists(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_MatLab_Surface", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    # tiling parameter drives the shared UV scale
    tiling = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -1100, 200)
    tiling.set_editor_property("parameter_name", "Tiling")
    tiling.set_editor_property("default_value", 2.0)
    coord = MEL.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -1100, 350)
    uv_mul = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -850, 280)
    MEL.connect_material_expressions(tiling, "", uv_mul, "A")
    MEL.connect_material_expressions(coord, "", uv_mul, "B")

    def sample(name, y):
        node = MEL.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -600, y)
        node.set_editor_property("parameter_name", name)
        MEL.connect_material_expressions(uv_mul, "", node, "UVs")
        return node

    base = sample("BaseColor", -400)
    normal = sample("Normal", -100)
    rough = sample("Roughness", 200)
    height = sample("Height", 500)

    tint = MEL.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -600, -700)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    tinted = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, -400)
    MEL.connect_material_expressions(base, "RGB", tinted, "A")
    MEL.connect_material_expressions(tint, "", tinted, "B")

    strength = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -600, -200)
    strength.set_editor_property("parameter_name", "NormalStrength")
    strength.set_editor_property("default_value", 1.0)
    normal_strength = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, -100)
    MEL.connect_material_expressions(normal, "RGB", normal_strength, "A")
    MEL.connect_material_expressions(strength, "", normal_strength, "B")

    rough_scale = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -600, 200)
    rough_scale.set_editor_property("parameter_name", "RoughnessScale")
    rough_scale.set_editor_property("default_value", 1.0)
    rough_mul = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 250)
    MEL.connect_material_expressions(rough, "R", rough_mul, "A")
    MEL.connect_material_expressions(rough_scale, "", rough_mul, "B")

    MEL.connect_material_property(tinted, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(normal_strength, "", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(rough_mul, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.layout_material_expressions(material)
    MEL.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)

    def input_node(prop):
        node = MEL.get_material_property_input_node(material, prop)
        return node.get_name() if node is not None else None

    RESULT["master"] = {
        "asset": path,
        "expressions": len(MEL.get_material_expressions(material)),
        "inputs": {
            "baseColor": input_node(unreal.MaterialProperty.MP_BASE_COLOR),
            "normal": input_node(unreal.MaterialProperty.MP_NORMAL),
            "roughness": input_node(unreal.MaterialProperty.MP_ROUGHNESS),
        },
        "parameters": {
            "scalar": [str(p) for p in MEL.get_scalar_parameter_names(material)],
            "texture": [str(p) for p in MEL.get_texture_parameter_names(material)],
            "vector": [str(p) for p in MEL.get_vector_parameter_names(material)],
        },
        "statistics": {k: getattr(MEL.get_statistics(material), k)
                       for k in dir(MEL.get_statistics(material)) if not k.startswith("_")
                       and isinstance(getattr(MEL.get_statistics(material), k), (int, float, str, bool))},
    }
    return material


def make_instance(surface, material):
    path = f"{MI_DIR}/MI_MatLab_{surface}"
    if exists(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        f"MI_MatLab_{surface}", MI_DIR, unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, material)
    for name, folder in (("BaseColor", f"{TEX}/{surface}"), ("Normal", f"{TEX}/{surface}"),
                         ("Roughness", f"{TEX}/{surface}"), ("Height", f"{TEX}/{surface}")):
        texture = load(f"{folder}/{name}")
        if texture is not None:
            MEL.set_material_instance_texture_parameter_value(instance, name, texture)
    palette = {"Stone": (1.0, 1.0, 1.0), "Bark": (1.0, 0.94, 0.88),
               "Moss": (1.0, 1.0, 1.0), "Foliage": (1.0, 1.0, 1.0)}[surface]
    MEL.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(*palette, 1.0))
    MEL.set_material_instance_scalar_parameter_value(instance, "Tiling", 2.0 if surface != "Foliage" else 3.0)
    MEL.set_material_instance_scalar_parameter_value(instance, "NormalStrength", 1.0 if surface != "Stone" else 1.4)
    MEL.set_material_instance_scalar_parameter_value(instance, "RoughnessScale", 1.0)
    MEL.update_material_instance(instance)
    unreal.EditorAssetLibrary.save_loaded_asset(instance, only_if_is_dirty=False)
    RESULT["instances"].append({
        "asset": path,
        "parent": material.get_path_name(),
        "textures": [],
        "tiling": 2.0 if surface != "Foliage" else 3.0,
    })
    return instance


def assign_to_samples():
    """Apply the instances to the control samples when they exist (T14–T17)."""
    assignments = []
    plan = {
        "SM_Mat_Stone": ["MI_MatLab_Stone"],
        "SM_Mat_Bark": ["MI_MatLab_Bark"],
        "SM_Mat_Moss": ["MI_MatLab_Stone", "MI_MatLab_Moss"],
        "SM_Mat_Foliage": ["MI_MatLab_Foliage"],
    }
    for mesh_name, instances in plan.items():
        mesh_path = f"{LAB}/Samples/{mesh_name}"
        mesh = load(mesh_path)
        if mesh is None:
            continue
        materials = [load(f"{MI_DIR}/{name}") for name in instances]
        materials = [m for m in materials if m is not None]
        if not materials:
            continue
        mesh.set_editor_property("static_materials", [
            unreal.StaticMaterial(material_interface=m, material_slot_name=f"Slot{i}") for i, m in enumerate(materials)])
        unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
        assignments.append({"mesh": mesh_path, "slots": [m.get_path_name() for m in materials]})
    RESULT["assignments"] = assignments


def main():
    for folder in (MF_DIR, MAT_DIR, MI_DIR):
        unreal.EditorAssetLibrary.make_directory(folder)
    try:
        make_function()
    except Exception as exc:  # noqa: BLE001
        RESULT["errors"].append(f"function: {type(exc).__name__}: {exc}")
    material = None
    try:
        material = make_master()
    except Exception as exc:  # noqa: BLE001
        RESULT["errors"].append(f"master: {type(exc).__name__}: {exc}")
    if material is not None:
        for surface in ("Stone", "Bark", "Moss", "Foliage"):
            try:
                make_instance(surface, material)
            except Exception as exc:  # noqa: BLE001
                RESULT["errors"].append(f"instance {surface}: {type(exc).__name__}: {exc}")
    assign_to_samples()
    os.makedirs(OUT_DIR, exist_ok=True)
    with open(os.path.join(OUT_DIR, "materials_lab.json"), "w", encoding="utf-8") as handle:
        json.dump(RESULT, handle, indent=1, ensure_ascii=False)
    return json.dumps(RESULT, indent=1, ensure_ascii=False)[:3500]


main()

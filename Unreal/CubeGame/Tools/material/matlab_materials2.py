"""CUBEGAME-DSH-MATERIAL-01 §10 — Material Function + Material Instances, step by step.

The single-run version timed out inside the MCP call (material compile is slow), so the work is split
into steps and each step writes its own JSON. The caller sets MD_STEP:
  'function' — MF_MatLab_TiledUV (world-aligned UV tiling)
  'instances' — MI_MatLab_<Surface> for the four exported map sets
  'assign' — put the instances on the control samples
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
STEP = globals().get("MD_STEP", "function")
RESULT = {"step": STEP, "errors": []}


def save(name, payload):
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, name)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=1, ensure_ascii=False)
    return path


def build_function():
    path = f"{MF_DIR}/MF_MatLab_TiledUV"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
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
    MEL.update_material_function(function)
    unreal.EditorAssetLibrary.save_loaded_asset(function, only_if_is_dirty=False)
    RESULT["function"] = {
        "asset": path,
        "expressions": len(MEL.get_material_function_expressions(function)),
        "outputs": len(MEL.get_material_function_outputs(function)),
        "inputs": len(MEL.get_material_function_inputs(function)),
    }


def build_instances():
    master = unreal.EditorAssetLibrary.load_asset(f"{MAT_DIR}/M_MatLab_Surface")
    if master is None:
        raise RuntimeError("master material missing")
    created = []
    for surface in ("Stone", "Bark", "Moss", "Foliage"):
        path = f"{MI_DIR}/MI_MatLab_{surface}"
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            unreal.EditorAssetLibrary.delete_asset(path)
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            f"MI_MatLab_{surface}", MI_DIR, unreal.MaterialInstanceConstant,
            unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(instance, master)
        loaded = {}
        for map_name in ("BaseColor", "Normal", "Roughness", "Height"):
            texture = unreal.EditorAssetLibrary.load_asset(f"{TEX}/{surface}/{map_name}")
            if texture is not None:
                MEL.set_material_instance_texture_parameter_value(instance, map_name, texture)
                loaded[map_name] = texture.get_path_name()
        tiling = 3.0 if surface == "Foliage" else 2.0
        MEL.set_material_instance_scalar_parameter_value(instance, "Tiling", tiling)
        MEL.set_material_instance_scalar_parameter_value(instance, "NormalStrength", 1.4 if surface == "Stone" else 1.0)
        MEL.set_material_instance_scalar_parameter_value(instance, "RoughnessScale", 1.0)
        palette = {"Stone": (1.0, 1.0, 1.0), "Bark": (1.0, 0.94, 0.88),
                   "Moss": (1.0, 1.0, 1.0), "Foliage": (1.0, 1.0, 1.0)}[surface]
        MEL.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(*palette, 1.0))
        MEL.update_material_instance(instance)
        unreal.EditorAssetLibrary.save_loaded_asset(instance, only_if_is_dirty=False)
        created.append({
            "asset": path,
            "parent": master.get_path_name(),
            "textures": loaded,
            "tiling": tiling,
            "readback": {
                "tiling": MEL.get_material_instance_scalar_parameter_value(instance, "Tiling"),
                "normalStrength": MEL.get_material_instance_scalar_parameter_value(instance, "NormalStrength"),
                "baseColor": str(MEL.get_material_instance_texture_parameter_value(instance, "BaseColor")),
            },
        })
    RESULT["instances"] = created


def assign():
    assignments = []
    plan = {
        "SM_Mat_Stone": ["MI_MatLab_Stone"],
        "SM_Mat_Bark": ["MI_MatLab_Bark"],
        "SM_Mat_Moss": ["MI_MatLab_Stone", "MI_MatLab_Moss"],
        "SM_Mat_Foliage": ["MI_MatLab_Foliage"],
    }
    for mesh_name, instances in plan.items():
        mesh_path = f"{LAB}/Samples/{mesh_name}"
        mesh = unreal.EditorAssetLibrary.load_asset(mesh_path)
        if mesh is None:
            RESULT["errors"].append(f"missing sample {mesh_path}")
            continue
        materials = [unreal.EditorAssetLibrary.load_asset(f"{MI_DIR}/{name}") for name in instances]
        materials = [m for m in materials if m is not None]
        if not materials:
            continue
        mesh.set_editor_property("static_materials", [
            unreal.StaticMaterial(material_interface=m, material_slot_name=f"Slot{i}") for i, m in enumerate(materials)])
        unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
        assignments.append({"mesh": mesh_path, "slots": [m.get_path_name() for m in materials]})
    RESULT["assignments"] = assignments


for folder in (MF_DIR, MAT_DIR, MI_DIR):
    unreal.EditorAssetLibrary.make_directory(folder)
try:
    if STEP == "function":
        build_function()
    elif STEP == "instances":
        build_instances()
    elif STEP == "assign":
        assign()
except Exception as exc:  # noqa: BLE001
    RESULT["errors"].append(f"{STEP}: {type(exc).__name__}: {exc}")
save(f"materials_{STEP}.json", RESULT)
json.dumps(RESULT, indent=1, ensure_ascii=False)[:2000]

"""MATERIAL-01 / T10 — Material Function without the full-function update call.

Hypothesis after the failed attempts: `MaterialEditingLibrary.update_material_function` triggers a
slow editor task (the same compile that made the previous call fail with "editor is running a slow
task" and then trip the retry budget). The function graph does not need that call to be authored and
read back, so this script creates it and verifies the expressions without forcing a refresh.
"""
import json
import os

import unreal

MEL = unreal.MaterialEditingLibrary
MF_DIR = "/Game/CubeGame/Tests/MaterialLab/Functions"
OUT_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MaterialWork")
RESULT = {"errors": []}

path = f"{MF_DIR}/MF_MatLab_TiledUV"
if unreal.EditorAssetLibrary.does_asset_exist(path):
    unreal.EditorAssetLibrary.delete_asset(path)
unreal.EditorAssetLibrary.make_directory(MF_DIR)
function = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    "MF_MatLab_TiledUV", MF_DIR, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
if function is None:
    RESULT["errors"].append("function asset not created")
else:
    tiling = MEL.create_material_expression_in_function(function, unreal.MaterialExpressionScalarParameter, -600, 0)
    tiling.set_editor_property("parameter_name", "Tiling")
    tiling.set_editor_property("default_value", 2.0)
    coord = MEL.create_material_expression_in_function(function, unreal.MaterialExpressionTextureCoordinate, -600, 200)
    multiply = MEL.create_material_expression_in_function(function, unreal.MaterialExpressionMultiply, -300, 100)
    MEL.connect_material_expressions(tiling, "", multiply, "A")
    MEL.connect_material_expressions(coord, "", multiply, "B")
    output = MEL.create_material_expression_in_function(function, unreal.MaterialExpressionFunctionOutput, 0, 100)
    output.set_editor_property("output_name", "UV")
    connected = MEL.connect_material_expressions(multiply, "", output, "A")
    MEL.layout_material_function_expressions(function)
    expressions = [e.get_class().get_name() for e in MEL.get_material_function_expressions(function)]
    saved = unreal.EditorAssetLibrary.save_loaded_asset(function, only_if_is_dirty=False)
    RESULT.update({
        "asset": path,
        "saved": bool(saved),
        "connected": bool(connected),
        "expressions": expressions,
        "outputCount": len(MEL.get_material_function_outputs(function)),
        "inputCount": len(MEL.get_material_function_inputs(function)),
        "expressionNames": [e.get_name() for e in MEL.get_material_function_expressions(function)],
    })

os.makedirs(OUT_DIR, exist_ok=True)
with open(os.path.join(OUT_DIR, "materials_function.json"), "w", encoding="utf-8") as handle:
    json.dump(RESULT, handle, indent=1, ensure_ascii=False)
json.dumps(RESULT, indent=1, ensure_ascii=False)[:1500]

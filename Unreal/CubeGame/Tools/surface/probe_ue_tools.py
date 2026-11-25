"""CUBEGAME-DSH-HARDENING-02 / T01 вЂ” factual capability probe of the running UE 5.9 editor.

Runs inside the editor (python_scripting toolset). It answers one question per tool:
*is this API actually reachable from this session right now*, instead of trusting docs
or an older UE version's naming.

Discovery is by introspection of the live `unreal` module, not by a hand-written list:
UE 5.9 renamed the Geometry Script function libraries (no `GeometryScriptLibrary_*`
symbols exist here), so only the module itself can say what the real names are.

Writes to Saved/SurfaceWork/:
  tool_capabilities.json   вЂ” per-tool availability for the harness registry
  geometry_script_api.json вЂ” full method inventory of the Geometry Script classes
"""
import json
import os

import unreal

OUT_DIR = os.path.join(unreal.Paths.project_saved_dir(), "SurfaceWork")
CAPS_FILE = os.path.join(OUT_DIR, "tool_capabilities.json")
GS_FILE = os.path.join(OUT_DIR, "geometry_script_api.json")

# Capability groups: keyword -> how the harness names the technology.
GROUPS = {
    "dynamic_mesh": ["DynamicMesh", "DynamicMeshComponent", "DynamicMeshActor"],
    "modeling_tools": ["ModelingObjectsCreationAPI", "EditorModelingObjectsCreationAPI",
                       "InteractiveToolsContext", "ModelingToolsManagerActions", "MeshStatisticsProperties"],
    "material": ["MaterialEditingLibrary", "MaterialFactoryNew", "MaterialInstanceConstantFactoryNew",
                 "MaterialProperty", "MaterialExpressionTextureSample", "MaterialExpressionNormalize",
                 "MaterialEditorInstanceConstant"],
    "texture": ["TextureFactory", "Texture2D", "TextureRenderTarget2D", "TextureCompressionSettings",
                "TextureFilter", "TextureMipGenSettings", "TextureGroup", "TextureLODGroup"],
    "texture_graph": ["TextureGraph", "TextureGraphNode_Base", "TextureGraphPin"],
    "pcg": ["PCGComponent", "PCGGraph", "PCGEditorSubsystem"],
    "nanite": ["StaticMesh", "MeshNaniteSettings", "NaniteSettings", "StaticMeshEditorSubsystem"],
    "vegetation": ["FoliageType", "InstancedFoliageActor", "ProceduralFoliageComponent",
                   "ProceduralFoliageSpawner", "HierarchicalInstancedStaticMeshComponent",
                   "InstancedStaticMeshComponent"],
    "capture_bake": ["SceneCapture2D", "SceneCaptureComponent2D", "TextureRenderTarget2D",
                     "AssetImportTask", "ImageWriteBlueprintLibrary"],
    "assets": ["EditorAssetLibrary", "AssetTools", "AssetRegistry", "AssetImportTask"],
    "python": ["EditorLevelLibrary", "LevelEditorSubsystem", "EditorActorSubsystem",
               "UnrealEditorSubsystem", "EditorAssetSubsystem"],
}

# Operations the surface pipeline intends to use. Each is resolved against the real
# classes discovered in this session; nothing is advertised unless a real symbol holds it.
INTENT = {
    "primitive_box": ["append_box"],
    "primitive_rectangle": ["append_rectangle"],
    "append_mesh": ["append_mesh", "append_mesh_transformed"],
    "select_all": ["select_all"],
    "select_by_normal": ["select_by_normal"],
    "select_by_material": ["select_by_material"],
    "select_by_info": ["select_by_info"],
    "invert_selection": ["invert_selection"],
    "extrude_triangles": ["extrude_triangles"],
    "inset_triangles": ["inset_triangles"],
    "bevel": ["apply_mesh_bevel", "bevel_edges", "apply_iterative_smoothing", "apply_mesh_iterative_smoothing"],
    "offset_mesh": ["offset_mesh"],
    "translate_mesh": ["translate_mesh"],
    "scale_mesh": ["scale_mesh"],
    "delete_selected": ["delete_selected_triangles"],
    "perlin_noise": ["apply_perlin_noise_to_mesh", "apply_perlin_noise_to_mesh2"],
    "displacement_map": ["apply_displacement_map_to_mesh", "apply_displacement_to_mesh"],
    "mesh_boolean": ["apply_mesh_boolean", "apply_mesh_self_union"],
    "simplify": ["apply_simplify_to_tolerance", "apply_simplify_to_triangle_count"],
    "remesh": ["apply_uniform_remesh", "apply_voxel_meshing"],
    "recompute_normals": ["recompute_normals"],
    "flip_normals": ["flip_normals"],
    "set_uv_box_projection": ["set_uvs_from_box_projection"],
    "auto_uv": ["auto_generate_x_atlas_uvs", "recompute_mesh_uvs"],
    "compact_mesh": ["compact_mesh"],
    "weld": ["weld_vertices", "compact_mesh"],
    "material_id_by_selection": ["set_material_id_by_mesh_selection"],
    "get_material_ids": ["get_all_material_ids"],
    "copy_to_static_mesh": ["copy_mesh_to_static_mesh"],
    "copy_from_static_mesh": ["copy_mesh_from_static_mesh"],
    "bake_texture": ["bake_texture", "make_bake_image"],
    "tri_count": ["get_mesh_triangle_count"],
    "vertex_count": ["get_mesh_vertex_count"],
    "is_closed": ["get_is_closed_mesh"],
}


def public_methods(cls):
    return sorted(name for name in dir(cls) if not name.startswith("_"))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)

    world = None
    level_path = ""
    try:
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        level_path = world.get_path_name() if world else ""
    except Exception as exc:  # noqa: BLE001 - probe must never abort the run
        level_path = f"ERROR: {exc}"

    dirty = []
    try:
        dirty = [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()]
        dirty += [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]
    except Exception as exc:  # noqa: BLE001
        dirty = [f"ERROR: {exc}"]

    # в”Ђв”Ђ Geometry Script: discover the real classes and their full method inventory в”Ђв”Ђ
    gs_classes = sorted(
        name for name in dir(unreal)
        if name.startswith("GeometryScript") and isinstance(getattr(unreal, name, None), type)
    )
    gs_api = {}
    for name in gs_classes:
        cls = getattr(unreal, name)
        methods = public_methods(cls)
        # Only function libraries carry callable operations; structs/enums list fields.
        gs_api[name] = {"methods": methods, "methodCount": len(methods)}

    # DynamicMesh exposes the same operations as instance methods in 5.9 вЂ” record them too.
    dynamic_owner = "DynamicMesh"
    gs_api["__instance_methods_DynamicMesh"] = {
        "methods": public_methods(unreal.DynamicMesh),
        "methodCount": len(public_methods(unreal.DynamicMesh)),
    }

    # Resolve each intended operation to the exact owner symbol.
    intent = {}
    for capability, candidates in INTENT.items():
        found = []
        for candidate in candidates:
            owners = [cls for cls, info in gs_api.items() if candidate in info["methods"]]
            if owners:
                found.append({"method": candidate, "owners": [o for o in owners if not o.startswith("__")],
                              "instanceForm": any(candidate in gs_api.get(dynamic_owner, {"methods": []})
                                                  for _ in [0])})
        intent[capability] = {"available": bool(found), "resolved": found}

    groups = {name: {sym: hasattr(unreal, sym) for sym in symbols} for name, symbols in GROUPS.items()}

    report = {
        "engineVersion": unreal.SystemLibrary.get_engine_version(),
        "projectDir": os.path.abspath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())),
        "currentLevel": level_path,
        "dirtyPackages": dirty,
        "groups": groups,
        "geometryScriptClasses": gs_classes,
        "intent": intent,
        # Full loaded-module list: the registry decides plugin presence from it, so narrowing
        # it to a few keywords produced false "not loaded" findings in the first run.
        "pythonModules": sorted(str(name) for name in __import__("sys").modules.keys()),
    }
    with open(CAPS_FILE, "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1, ensure_ascii=False)
    with open(GS_FILE, "w", encoding="utf-8") as handle:
        json.dump(gs_api, handle, indent=1, ensure_ascii=False)

    return json.dumps({
        "engine": report["engineVersion"],
        "level": level_path,
        "dirty": dirty,
        "geometryScriptClasses": len(gs_classes),
        "intentAvailable": sum(1 for v in intent.values() if v["available"]),
        "intentMissing": [k for k, v in intent.items() if not v["available"]],
        "files": [CAPS_FILE, GS_FILE],
    }, indent=1)


main()

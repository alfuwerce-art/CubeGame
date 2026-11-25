"""T08 probe — why did bake_texture return no textures?

Two distinct hypotheses are tested in one run (each independent, each recorded):
  H1: projection_distance = 0 gives an empty ray interval → set an explicit distance;
  H2: the multi-type bake is the problem → bake one tangent-normal map alone.
"""
import json
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

SAMPLES_DIR = sc.WORK_ROOT + "/Samples"
OUT = {"attempts": []}


def load_mesh(asset_path):
    asset = unreal.EditorAssetLibrary.load_asset(asset_path)
    mesh = sc.new_mesh()
    sc.AssetUtils.copy_mesh_from_static_mesh(asset, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(),
                                             unreal.GeometryScriptMeshReadLOD(), None)
    return mesh


source = load_mesh(SAMPLES_DIR + "/SM_SurfaceFoliage_A")
target = load_mesh(SAMPLES_DIR + "/SM_SurfaceFoliage_Optimized")
OUT["sourceTris"] = int(sc.MeshQueries.get_num_triangle_i_ds(source))
OUT["targetTris"] = int(sc.MeshQueries.get_num_triangle_i_ds(target))
OUT["targetUvSets"] = int(sc.MeshQueries.get_num_uv_sets(target))
OUT["sourceUvSets"] = int(sc.MeshQueries.get_num_uv_sets(source))


def attempt(label, bake_types, distance, resolution=None):
    entry = {"label": label, "bakeTypes": len(bake_types), "projectionDistance": distance}
    try:
        options = unreal.GeometryScriptBakeTextureOptions()
        options.resolution = resolution or unreal.GeometryScriptBakeResolution.RESOLUTION256
        options.samples_per_pixel = unreal.GeometryScriptBakeSamplesPerPixel.SAMPLE1
        options.projection_distance = float(distance)
        options.gutter_size = 2
        target_options = unreal.GeometryScriptBakeTargetMeshOptions()
        target_options.target_uv_layer = 0
        source_options = unreal.GeometryScriptBakeSourceMeshOptions()
        textures = unreal.GeometryScript_Bake.bake_texture(
            target, sc.transform(), target_options, source, sc.transform(), source_options,
            bake_types, options, None,
        )
        entry["returned"] = len(textures)
        entry["names"] = [texture.get_name() for texture in textures]
        entry["sizes"] = [[int(t.blueprint_get_size_x()), int(t.blueprint_get_size_y())] for t in textures]
    except Exception as exc:  # noqa: BLE001
        entry["error"] = f"{type(exc).__name__}: {exc}"
        entry["trace"] = traceback.format_exc().splitlines()[-3:]
    OUT["attempts"].append(entry)
    return entry


attempt("H1 single type, distance 0", [unreal.GeometryScript_Bake.make_bake_type_tangent_normal()], 0.0)
attempt("H1b single type, distance 8cm", [unreal.GeometryScript_Bake.make_bake_type_tangent_normal()], 8.0)
attempt("H2 four types, distance 8cm",
        [unreal.GeometryScript_Bake.make_bake_type_tangent_normal(),
         unreal.GeometryScript_Bake.make_bake_type_height(),
         unreal.GeometryScript_Bake.make_bake_type_ambient_occlusion(),
         unreal.GeometryScript_Bake.make_bake_type_curvature()], 8.0)

OUT["file"] = sc.write_json("t08_bake_probe.json", OUT)
OUT

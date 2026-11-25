"""В§9 вЂ” three ways to get leaf relief on the same voxel crown, measured side by side.

A. local geometry      вЂ” Surface Relief Module stamps leaf groups (built by build_samples.py)
B. geometric displacement вЂ” adaptive tessellation + `apply_displace_from_texture_map` driven by
                           the structural leaf height map (not a brightened photo)
C. combined            вЂ” coarser geometry (fewer, larger groups) whose fine detail is carried by
                           the maps baked in T08

All three start from the same voxel cells, so the comparison is about the method, not the form.

Output: SM_SurfaceFoliage_B, SM_SurfaceFoliage_C, Saved/SurfaceWork/methods_bc.json
"""
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402
import surface_relief as sr  # noqa: E402

SAMPLES_DIR = sc.WORK_ROOT + "/Samples"
TEX_DIR = "/Game/CubeGame/Tests/Surface/Textures"
CELLS = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0), (0, 0, 1)]
CELL = 100.0
RESULT = {"ok": True, "methods": {}}


def step(name, fn):
    try:
        value = fn()
        RESULT["methods"][name] = value
        return value
    except Exception as exc:  # noqa: BLE001
        RESULT["ok"] = False
        RESULT["methods"][name] = {"error": f"{type(exc).__name__}: {exc}",
                                   "trace": traceback.format_exc().splitlines()[-4:]}


bbox = sr.base_bbox(CELLS, CELL)


# в”Ђв”Ђ B: geometric displacement from a structural height map в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def build_b():
    mesh = sr.voxel_shell(CELLS, CELL)
    sc.box_project_uvs(mesh, 0, 100.0)
    base_stats = sc.mesh_stats(mesh, "B before displacement")
    texture = unreal.EditorAssetLibrary.load_asset(f"{TEX_DIR}/T_SurfaceFoliage_H")
    if texture is None:
        raise RuntimeError("missing leaf height texture")
    tessellation = unreal.GeometryScriptAdaptiveTessellationOptions()
    tessellation.enable_tessellation = True
    tessellation.error_tolerance = 1.0
    tessellation.feature_sensitivity = 0.6
    tessellation.coplanarity = 0.2
    options = unreal.GeometryScriptDisplaceFromTextureOptions()
    options.magnitude = 6.0
    options.center = 0.5
    # ImageChannel is an int32 property in 5.9 (the enum cannot be assigned): 0 = red channel.
    options.image_channel = 0
    options.uv_scale = (1.0, 1.0)
    sc.MeshDeformers.apply_displace_from_texture_map(
        mesh, texture, sc.select_all(mesh), options, tessellation, 0, None,
    )
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    asset, stats = sr.finalize(mesh, asset_path=SAMPLES_DIR + "/SM_SurfaceFoliage_B", drop_hidden=False)
    report = sr.analyse(mesh, bbox, "B displacement")
    report["tessellation"] = {"errorTolerance": 1.0, "featureSensitivity": 0.6, "magnitude": 6.0}
    report["beforeDisplacement"] = base_stats
    report["asset"] = sc.static_mesh_stats(SAMPLES_DIR + "/SM_SurfaceFoliage_B")
    return report


# в”Ђв”Ђ C: coarse geometry + baked detail в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def build_c():
    params = dict(sr.PRESETS["foliage"])
    params["groups_per_face"] = 2.5      # fewer, larger groups: the silhouette is geometry
    params["group_size"] = 46.0
    params["relief_depth"] = 13.0
    params["layer_ratio"] = 0.2
    mesh = sr.voxel_shell(CELLS, CELL)
    faces = sr.exposed_faces(CELLS, CELL)
    groups = sr.leaf_groups(mesh, faces, params, material_id=0)
    asset, stats = sr.finalize(mesh, asset_path=SAMPLES_DIR + "/SM_SurfaceFoliage_C", drop_hidden=False)
    report = sr.analyse(mesh, bbox, "C combined")
    report["leafGroups"] = groups
    report["asset"] = sc.static_mesh_stats(SAMPLES_DIR + "/SM_SurfaceFoliage_C")
    report["bakedDetail"] = ["T_SurfaceFoliageBake_Normal", "T_SurfaceFoliageBake_Height",
                             "T_SurfaceFoliageBake_AO", "T_SurfaceFoliageBake_Curvature"]
    return report


step("B_displacement", build_b)
step("C_combined", build_c)
RESULT["file"] = sc.write_json("methods_bc.json", RESULT)
RESULT

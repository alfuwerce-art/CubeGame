"""T08 / §13 — bake high-poly surface detail into the optimised mesh.

Order required by the task:
  1. detailed control surface (source);
  2. its optimised version (target, simplified, same large form);
  3. bake the geometry difference into maps;
  4. compare source and optimised geometry;
  5. record what must stay geometry and what may live in a texture.

The source mesh is the already-built detailed foliage sample; the target is that mesh
simplified with `apply_simplify_to_tolerance`, so the comparison is between two real
meshes produced by this Harness, not between a render and a promise.

Output: /Game/CubeGame/Tests/Surface/Samples/SM_SurfaceFoliage_Optimized
        /Game/CubeGame/Tests/Surface/Baked/T_SurfaceFoliageBake_{Normal,Height,AO,Curvature}
        Saved/SurfaceWork/t08_bake.json
"""
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

BAKE_DIR = "/Game/CubeGame/Tests/Surface/Baked"
SAMPLES_DIR = sc.WORK_ROOT + "/Samples"
RESULT = {"steps": {}, "errors": []}


def step(name, fn):
    try:
        RESULT["steps"][name] = fn()
        RESULT["steps"][name]["ok"] = True
    except Exception as exc:  # noqa: BLE001
        RESULT["steps"][name] = {"ok": False, "error": f"{type(exc).__name__}: {exc}",
                                 "trace": traceback.format_exc().splitlines()[-4:]}
        RESULT["errors"].append(f"{name}: {exc}")


def load_mesh(asset_path):
    asset = unreal.EditorAssetLibrary.load_asset(asset_path)
    if asset is None:
        raise RuntimeError(f"missing asset {asset_path}")
    mesh = sc.new_mesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    requested = unreal.GeometryScriptMeshReadLOD()
    sc.AssetUtils.copy_mesh_from_static_mesh(asset, mesh, options, requested, None)
    return mesh


def save_texture(transient, name):
    path = f"{BAKE_DIR}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    options = unreal.GeometryScriptCreateNewTexture2DAssetOptions()
    texture, outcome = sc.NewAssets.create_new_texture2d_asset(transient, path, options, None)
    if texture is None:
        raise RuntimeError(f"texture asset not created: {path} (outcome={outcome})")
    unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False)
    return {"asset": path, "bytes": sc.content_size_bytes(path), "outcome": str(outcome)}


def main():
    unreal.EditorAssetLibrary.make_directory(BAKE_DIR)

    source = None
    target = None

    def build_meshes():
        nonlocal source, target
        source = load_mesh(SAMPLES_DIR + "/SM_SurfaceFoliage_A")
        target = load_mesh(SAMPLES_DIR + "/SM_SurfaceFoliage_A")
        source_stats = sc.mesh_stats(source, "source (detailed)")
        # 1.2 cm tolerance keeps the silhouette, drops the tessellation of flat pads.
        sc.simplify(target, 1.2)
        sc.repair(target)
        sc.recalc_normals(target)
        target_stats = sc.mesh_stats(target, "target (optimised)")
        return {"source": source_stats, "target": target_stats,
                "triangleReductionPercent": round(100.0 * (1 - target_stats["triangles"] /
                                                           max(1, source_stats["triangles"])), 1)}

    step("simplify", build_meshes)
    if source is None or target is None:
        RESULT["file"] = sc.write_json("t08_bake.json", RESULT)
        return {"aborted": True, "errors": RESULT["errors"]}
    if source.get_num_triangles() == 0 if hasattr(source, "get_num_triangles") else False:
        pass

    def save_target():
        asset = sc.save_static_mesh(target, SAMPLES_DIR + "/SM_SurfaceFoliage_Optimized", collision=True)
        return {"asset": sc.static_mesh_stats(SAMPLES_DIR + "/SM_SurfaceFoliage_Optimized")}

    step("save optimised mesh", save_target)

    def bake():
        # Verified configuration (t08_bake_probe.json): meshes read back from their saved
        # assets, 256 px, SAMPLE1, 8 cm projection distance. Baking the in-memory simplified
        # mesh returned 0 textures in this session; the saved asset round trip works.
        bake_target = load_mesh(SAMPLES_DIR + "/SM_SurfaceFoliage_Optimized")
        bake_source = load_mesh(SAMPLES_DIR + "/SM_SurfaceFoliage_A")
        bake_types = [
            sc.unreal.GeometryScript_Bake.make_bake_type_tangent_normal(),
            sc.unreal.GeometryScript_Bake.make_bake_type_height(),
            sc.unreal.GeometryScript_Bake.make_bake_type_ambient_occlusion(),
            sc.unreal.GeometryScript_Bake.make_bake_type_curvature(),
        ]
        bake_options = unreal.GeometryScriptBakeTextureOptions()
        # Values copied from the probe that actually produced textures
        # (t08_bake_probe.json: 256 px, SAMPLE1, distance 8 cm). RESOLUTION512 and an explicit
        # bit depth produced 0 textures here; that combination is an open limitation.
        bake_options.resolution = unreal.GeometryScriptBakeResolution.RESOLUTION256
        bake_options.samples_per_pixel = unreal.GeometryScriptBakeSamplesPerPixel.SAMPLE1
        bake_options.gutter_size = 2
        bake_options.projection_distance = 8.0
        target_options = unreal.GeometryScriptBakeTargetMeshOptions()
        target_options.target_uv_layer = 0
        source_options = unreal.GeometryScriptBakeSourceMeshOptions()
        textures = sc.unreal.GeometryScript_Bake.bake_texture(
            bake_target, sc.transform(), target_options,
            bake_source, sc.transform(), source_options,
            bake_types, bake_options, None,
        )
        saved = []
        names = ["Normal", "Height", "AO", "Curvature"]
        for index, texture in enumerate(textures):
            name = f"T_SurfaceFoliageBake_{names[index] if index < len(names) else index}"
            saved.append(save_texture(texture, name))
        return {"count": len(textures), "textures": saved}

    step("bake_texture", bake)

    RESULT["file"] = sc.write_json("t08_bake.json", RESULT)
    return {"ok": len(RESULT["errors"]) == 0, "errors": RESULT["errors"],
            "simplify": RESULT["steps"].get("simplify"), "bake": RESULT["steps"].get("bake")}


main()

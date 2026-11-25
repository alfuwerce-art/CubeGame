"""CUBEGAME-DSH-MATERIAL-01 §13–§16 — four isolated natural-surface control samples.

Each sample starts from the same voxel block scale as the game (100 cm) and differs only in the
surface treatment, so the comparison against the old Python route is fair:

  stone   — chamfered block, boolean chips, box-projected UVs, matte stone material
  bark    — short trunk segment, shallow grain grooves (axis aligned, no random rotation)
  moss    — stone block + moss layer with its own material slot and uneven pads
  foliage — crown fragment, dense axis-aligned stepped leaf clusters (VISION-01 critic guidance:
            coverage over accents, 2 depth layers, no random rotation)

All assets land under /Game/CubeGame/Tests/MaterialLab/; the existing tree is never touched.
Output: Saved/MaterialWork/lab_build.json
"""
import json
import os
import random
import sys

import unreal

SURFACE_TOOLS = r"D:\Projects\CubeGame\Unreal\CubeGame\Tools\surface"
if SURFACE_TOOLS not in sys.path:
    sys.path.insert(0, SURFACE_TOOLS)

import surface_common as sc  # noqa: E402
import surface_relief as sr  # noqa: E402

CELL = 100.0
LAB = "/Game/CubeGame/Tests/MaterialLab"
SAMPLES = f"{LAB}/Samples"
MATS = f"{LAB}/Materials"
RESULT = {"samples": [], "errors": []}
RND = random.Random(20261126)


def material(path):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    return asset if asset is not None else None


def finish(mesh, name, materials):
    asset, stats = sr.finalize(mesh, asset_path=f"{SAMPLES}/{name}", drop_hidden=False,
                               materials=[m for m in materials if m is not None])
    RESULT["samples"].append({
        "asset": f"{SAMPLES}/{name}",
        "stats": stats,
        "assetInfo": sc.static_mesh_stats(f"{SAMPLES}/{name}"),
        "materialSlots": len([m for m in materials if m is not None]),
    })
    return asset


def build_stone():
    cells = [(0, 0, 0)]
    mesh = sr.voxel_shell(cells, CELL)
    sc.bevel_all_polygroup_edges(mesh, 6.0, 2)
    sr.stone_chips(mesh, sr.base_bbox(cells, CELL), sr.PRESETS["stone"])
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    sc.box_project_uvs(mesh, 0, 100.0)
    return finish(mesh, "SM_Mat_Stone", [material(f"{MATS}/M_SurfaceStone")])


def build_bark():
    cells = [(0, 0, 0), (0, 0, 1), (0, 0, 2)]
    mesh = sr.voxel_shell(cells, CELL)
    sc.bevel_all_polygroup_edges(mesh, 2.0, 1)
    faces = sr.exposed_faces(cells, CELL)
    params = dict(sr.PRESETS["bark"])
    params["ridges_per_face_axis"] = 2.5
    sr.bark_ridges(mesh, faces, params, material_id=0)
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    sc.box_project_uvs(mesh, 0, 100.0)
    return finish(mesh, "SM_Mat_Bark", [material(f"{MATS}/M_SurfaceBark")])


def build_moss():
    cells = [(0, 0, 0)]
    mesh = sr.voxel_shell(cells, CELL)
    sc.bevel_all_polygroup_edges(mesh, 5.0, 2)
    faces = sr.exposed_faces(cells, CELL)
    params = dict(sr.PRESETS["moss"])
    params["pads_per_face"] = 7.0
    sr.moss_pads(mesh, faces, params, material_id=1)
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    sc.box_project_uvs(mesh, 0, 100.0)
    return finish(mesh, "SM_Mat_Moss", [material(f"{MATS}/M_SurfaceStone"), material(f"{MATS}/M_SurfaceMoss")])


def dense_leaf_cluster(mesh, face, centre_u, centre_v, scale, material_id=0):
    """Dense axis-aligned leaf cluster: 2 depth layers, lobes touching, no rotation.

    VISION-01 critics asked for: coverage instead of accents, >=2 depth levels, a leaf stamp with a
    lobed silhouette, and lobes that touch (no floating bricks). Without booleans a lobed silhouette
    is built by pairing each lobe with a half-size cube offset in-plane, so the outline steps instead
    of staying rectangular — cheap and axis aligned.
    """
    layer_one = [
        (0.0, 0.0, 0.0, 18.0, 9.0),
        (13.0, 3.0, 1.0, 14.0, 8.0),
        (-12.0, 5.0, 1.0, 13.0, 8.0),
        (2.0, -13.0, 1.0, 12.0, 8.0),
        (-4.0, 14.0, 2.0, 11.0, 7.0),
    ]
    layer_two = [
        (6.0, 6.0, 8.0, 12.0, 7.0),
        (-9.0, -7.0, 9.0, 11.0, 7.0),
        (10.0, -9.0, 10.0, 9.0, 6.0),
    ]
    placed = 0
    for index, (du, dv, lift, size, thickness) in enumerate(layer_one + layer_two):
        u = centre_u + du * scale
        v = centre_v + dv * scale
        sr.stamp_into_face(mesh, face, u, v, size * scale, size * scale * RND.uniform(0.85, 1.1),
                           thickness, lift, 0.0, material_id)
        placed += 1
        # Lobed outline: a half-size cube offset along the face plane, so the silhouette steps.
        lobe_sign = 1.0 if index % 2 == 0 else -1.0
        sr.stamp_into_face(mesh, face, u + lobe_sign * size * 0.42 * scale, v + size * 0.3 * scale,
                           size * 0.55 * scale, size * 0.5 * scale, thickness * 0.8, lift + thickness * 0.35,
                           0.0, material_id)
        placed += 1
    return placed


def build_foliage():
    cells = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0), (0, 0, 1)]
    mesh = sr.voxel_shell(cells, CELL)
    faces = sr.exposed_faces(cells, CELL)
    clusters = 0
    lobes = 0
    half = CELL * 0.5
    for face in faces:
        for _ in range(5):                       # dense: 5 clusters per face instead of 3
            u = RND.uniform(-half + 30.0, half - 30.0)
            v = RND.uniform(-half + 30.0, half - 30.0)
            lobes += dense_leaf_cluster(mesh, face, u, v, RND.uniform(0.9, 1.15))
            clusters += 1
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    sc.box_project_uvs(mesh, 0, 100.0)
    asset = finish(mesh, "SM_Mat_Foliage", [material(f"{MATS}/M_SurfaceFoliage")])
    RESULT["foliageClusters"] = clusters
    RESULT["foliageLobesPerCluster"] = round(lobes / max(1, clusters), 2)
    return asset


def main():
    unreal.EditorAssetLibrary.make_directory(SAMPLES)
    unreal.EditorAssetLibrary.make_directory(MATS)
    for name, builder in (("stone", build_stone), ("bark", build_bark), ("moss", build_moss),
                          ("foliage", build_foliage)):
        try:
            builder()
        except Exception as exc:  # noqa: BLE001
            RESULT["errors"].append(f"{name}: {type(exc).__name__}: {exc}")
    out_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "MaterialWork")
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, "lab_build.json")
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(RESULT, handle, indent=1, ensure_ascii=False)
    return json.dumps(RESULT, indent=1)


main()

"""T04вЂ“T07 / T10вЂ“T13 вЂ” isolated surface control samples built with Geometry Script.

Each sample starts from the *same* large voxel form, is detailed by the Surface Relief
Module, and is saved as one Static Mesh asset under /Game/CubeGame/Tests/Surface/Samples.
The driver records, per sample: exposed faces, stamp count, triangle cost, real relief
depth, silhouette before/after and the resulting geometry data for the offline validator.

Run one sample per call (`__sample__` in the exec globals) so a single UE call stays short.
"""
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402
import surface_relief as sr  # noqa: E402

SAMPLE = globals().get("__sample__", "foliage")
SAMPLES_DIR = sc.WORK_ROOT + "/Samples"
RESULT = {"sample": SAMPLE, "ok": True, "files": []}


def guard(name, fn):
    try:
        return fn()
    except Exception as exc:  # noqa: BLE001
        RESULT["ok"] = False
        RESULT.setdefault("errors", []).append({
            "stage": name,
            "error": f"{type(exc).__name__}: {exc}",
            "trace": traceback.format_exc().splitlines()[-4:],
        })
        return None


def write_final():
    path = sc.write_json(f"sample_{SAMPLE}.json", RESULT)
    RESULT["files"].append(path)


# в”Ђв”Ђ FOLIAGE (T04) в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def build_foliage():
    params = dict(sr.PRESETS["foliage"])
    cell = params["cell"]
    cells = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0), (0, 0, 1)]
    bbox = sr.base_bbox(cells, cell)
    RESULT["voxels"] = {"cells": cells, "cellCm": cell, "baseBBox": bbox}

    base = sr.voxel_shell(cells, cell)
    RESULT["base"] = sr.analyse(base, bbox, "foliage base")
    sc.save_static_mesh(base, SAMPLES_DIR + "/SM_SurfaceFoliage_Base", collision=True)
    RESULT["baseAsset"] = sc.static_mesh_stats(SAMPLES_DIR + "/SM_SurfaceFoliage_Base")

    mesh = sr.voxel_shell(cells, cell)
    faces = sr.exposed_faces(cells, cell)
    RESULT["exposedFaceCount"] = len(faces)
    groups = sr.leaf_groups(mesh, faces, params, material_id=0)
    RESULT["leafGroups"] = groups
    asset, stats = sr.finalize(mesh, asset_path=SAMPLES_DIR + "/SM_SurfaceFoliage_A", drop_hidden=False)
    details = sr.analyse(mesh, bbox, "foliage detailed")
    RESULT["detailed"] = details
    RESULT["detailedAsset"] = sc.static_mesh_stats(SAMPLES_DIR + "/SM_SurfaceFoliage_A")
    RESULT["cost"] = {
        "trianglesBase": RESULT["base"]["stats"]["triangles"],
        "trianglesDetailed": details["stats"]["triangles"],
        "triangleGrowthPercent": round(100.0 * details["stats"]["triangles"] /
                                      max(1, RESULT["base"]["stats"]["triangles"]) - 100.0, 1),
        "trianglesPerLeafGroup": round((details["stats"]["triangles"] - RESULT["base"]["stats"]["triangles"]) /
                                       max(1, groups), 2),
        "staticMeshAssets": 2,
        "newActors": 0,
        "newComponents": 0,
        "assetsPerLeaf": 0,
    }


# в”Ђв”Ђ BARK (T05) в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def build_bark():
    params = dict(sr.PRESETS["bark"])
    cell = params["cell"]
    # A 3-cell tall trunk segment: the grain needs length, the voxel grid stays visible.
    cells = [(0, 0, 0), (0, 0, 1), (0, 0, 2)]
    bbox = sr.base_bbox(cells, cell)
    RESULT["voxels"] = {"cells": cells, "cellCm": cell, "baseBBox": bbox}

    base = sr.voxel_shell(cells, cell)
    RESULT["base"] = sr.analyse(base, bbox, "bark base")
    sc.save_static_mesh(base, SAMPLES_DIR + "/SM_SurfaceBark_Base", collision=True)

    mesh = sr.voxel_shell(cells, cell)
    faces = sr.exposed_faces(cells, cell)
    RESULT["exposedFaceCount"] = len(faces)
    # Chamfer the large voxel segments first вЂ” the bevel belongs to the block, not to each ridge,
    # so it costs 6 shared edges instead of one bevel per stamp.
    sc.bevel_all_polygroup_edges(mesh, params["bevel"], 1)
    RESULT["shellTriangles"] = sc.mesh_stats(mesh, "beveled shell")["triangles"]
    pieces = sr.bark_ridges(mesh, faces, params, material_id=0)
    RESULT["ridgePieces"] = pieces
    asset, stats = sr.finalize(mesh, asset_path=SAMPLES_DIR + "/SM_SurfaceBark_A", drop_hidden=False)
    details = sr.analyse(mesh, bbox, "bark detailed")
    RESULT["detailed"] = details
    RESULT["detailedAsset"] = sc.static_mesh_stats(SAMPLES_DIR + "/SM_SurfaceBark_A")
    RESULT["cost"] = {
        "trianglesBase": RESULT["base"]["stats"]["triangles"],
        "trianglesDetailed": details["stats"]["triangles"],
        "triangleGrowthPercent": round(100.0 * details["stats"]["triangles"] /
                                      max(1, RESULT["base"]["stats"]["triangles"]) - 100.0, 1),
        "staticMeshAssets": 2,
        "newActors": 0,
        "newComponents": 0,
    }


# в”Ђв”Ђ STONE (T06) в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def build_stone():
    params = dict(sr.PRESETS["stone"])
    cell = params["cell"]
    cells = [(0, 0, 0)]
    bbox = sr.base_bbox(cells, cell)
    RESULT["voxels"] = {"cells": cells, "cellCm": cell, "baseBBox": bbox}

    base = sr.voxel_shell(cells, cell)
    RESULT["base"] = sr.analyse(base, bbox, "stone base")
    sc.save_static_mesh(base, SAMPLES_DIR + "/SM_SurfaceStone_Base", collision=True)

    mesh = sr.voxel_shell(cells, cell)
    sc.bevel_all_polygroup_edges(mesh, params["bevel"], 2)
    chips = sr.stone_chips(mesh, bbox, params)
    RESULT["chips"] = chips
    asset, stats = sr.finalize(mesh, asset_path=SAMPLES_DIR + "/SM_SurfaceStone_A")
    details = sr.analyse(mesh, bbox, "stone detailed")
    RESULT["detailed"] = details
    RESULT["detailedAsset"] = sc.static_mesh_stats(SAMPLES_DIR + "/SM_SurfaceStone_A")
    RESULT["cost"] = {
        "trianglesBase": RESULT["base"]["stats"]["triangles"],
        "trianglesDetailed": details["stats"]["triangles"],
        "triangleGrowthPercent": round(100.0 * details["stats"]["triangles"] /
                                      max(1, RESULT["base"]["stats"]["triangles"]) - 100.0, 1),
        "staticMeshAssets": 2,
        "newActors": 0,
        "newComponents": 0,
    }


# в”Ђв”Ђ MOSS (T07) в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def build_moss():
    params = dict(sr.PRESETS["moss"])
    cell = params["cell"]
    # Moss sits on a stone block: a separate plant layer over stone, not a green tint.
    cells = [(0, 0, 0)]
    bbox = sr.base_bbox(cells, cell)
    RESULT["voxels"] = {"cells": cells, "cellCm": cell, "baseBBox": bbox}

    stone = sr.voxel_shell(cells, cell)
    sc.bevel_all_polygroup_edges(stone, 5.0, 2)
    RESULT["base"] = sr.analyse(stone, bbox, "moss substrate (stone)")
    sc.save_static_mesh(stone, SAMPLES_DIR + "/SM_SurfaceMoss_Base", collision=True)

    mesh = sr.voxel_shell(cells, cell)
    sc.bevel_all_polygroup_edges(mesh, 5.0, 2)
    faces = sr.exposed_faces(cells, cell)
    pads = sr.moss_pads(mesh, faces, params, material_id=1)
    RESULT["mossPads"] = pads
    # Moss pads stay closed shells: dropping buried triangles here would open their borders.
    asset, stats = sr.finalize(mesh, asset_path=SAMPLES_DIR + "/SM_SurfaceMoss_A", drop_hidden=False)
    details = sr.analyse(mesh, bbox, "moss detailed")
    RESULT["detailed"] = details
    RESULT["detailedAsset"] = sc.static_mesh_stats(SAMPLES_DIR + "/SM_SurfaceMoss_A")
    # Material split is what makes the moss a layer rather than a paint job.
    RESULT["materialIdsPresent"] = details["surface"]["materialIds"]
    RESULT["cost"] = {
        "trianglesBase": RESULT["base"]["stats"]["triangles"],
        "trianglesDetailed": details["stats"]["triangles"],
        "triangleGrowthPercent": round(100.0 * details["stats"]["triangles"] /
                                      max(1, RESULT["base"]["stats"]["triangles"]) - 100.0, 1),
        "staticMeshAssets": 2,
        "newActors": 0,
        "newComponents": 0,
    }


BUILDERS = {"foliage": build_foliage, "bark": build_bark, "stone": build_stone, "moss": build_moss}
guard(SAMPLE, BUILDERS[SAMPLE])
write_final()
RESULT

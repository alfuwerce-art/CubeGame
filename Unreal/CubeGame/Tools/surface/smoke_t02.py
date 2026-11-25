"""T02 — first real Geometry Script call from this Harness session.

Purpose: prove that the verified 5.9 symbol names actually execute, not just exist, and
record the exact failure text of anything that does not. Every step is isolated with
try/except so one broken assumption cannot hide the rest of the report.

Output: Saved/SurfaceWork/t02_geometry_script.json
"""
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

RESULT = {"steps": [], "ok": True}


def step(name, fn):
    entry = {"step": name}
    try:
        value = fn()
        entry["ok"] = True
        if isinstance(value, dict):
            entry.update(value)
        elif value is not None:
            entry["value"] = value
        RESULT["steps"].append(entry)
        return value
    except Exception as exc:  # noqa: BLE001 - the point is to capture the real error
        entry["ok"] = False
        entry["error"] = f"{type(exc).__name__}: {exc}"
        entry["trace"] = traceback.format_exc().splitlines()[-3:]
        RESULT["steps"].append(entry)
        RESULT["ok"] = False
        return None


# 1. Dynamic mesh + closed box
def step_box():
    mesh = sc.new_mesh()
    sc.append_box(mesh, (100, 100, 100))
    return {"stats": sc.mesh_stats(mesh, "single voxel block 1 m")}


base = step("append_box 100cm", step_box)

# 2. Steps: verify subdivided faces are produced (relief needs subdivisions)
def step_subdivided():
    mesh = sc.new_mesh()
    sc.append_box(mesh, (100, 100, 100), steps=(2, 2, 2))
    return {"stats": sc.mesh_stats(mesh, "box with 2x2x2 steps")}


step("append_box with steps", step_subdivided)


# 3. Normal-angle selection + inset + extrude + bevel on the top face
def step_relief():
    if base is None:
        raise RuntimeError("base mesh missing")
    mesh = sc.new_mesh()
    sc.append_box(mesh, (100, 100, 100), steps=(2, 2, 0))
    before = sc.mesh_stats(mesh, "before relief")
    top = sc.select_by_normal(mesh, (0, 0, 1), 1.0)
    selected = sc.selection_triangle_count(mesh, top)
    sc.inset_faces(mesh, top, -8.0)
    after_inset = sc.mesh_stats(mesh, "after inset")
    top2 = sc.select_by_normal(mesh, (0, 0, 1), 1.0)
    sc.extrude_faces(mesh, top2, 12.0, (0, 0, 1))
    after_extrude = sc.mesh_stats(mesh, "after extrude")
    sc.bevel_all_polygroup_edges(mesh, 2.0)
    after_bevel = sc.mesh_stats(mesh, "after bevel")
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    return {
        "selectedTopTriangles": selected,
        "before": before,
        "afterInset": after_inset,
        "afterExtrude": after_extrude,
        "afterBevel": after_bevel,
        "final": sc.mesh_stats(mesh, "final"),
        "mesh": mesh,
    }


relief = step("inset/extrude/bevel on +Z faces", step_relief)

# 4. Save the result as a real Static Mesh asset
def step_save():
    mesh = relief.get("mesh") if isinstance(relief, dict) else None
    if mesh is None:
        # Rebuild a simple mesh so the save path itself is still verified.
        mesh = sc.new_mesh()
        sc.append_box(mesh, (100, 100, 100))
    path = sc.WORK_ROOT + "/Samples/SM_T02_GeometryScript"
    asset = sc.save_static_mesh(mesh, path, collision=True)
    return {
        "assetPath": path,
        "className": asset.get_class().get_name(),
        "readback": sc.static_mesh_stats(path),
        "bytes": sc.content_size_bytes(path),
    }


step("create_new_static_mesh_asset_from_mesh", step_save)

# 5. Read the saved geometry back into a Dynamic Mesh (round trip)
def step_readback():
    asset = unreal.EditorAssetLibrary.load_asset(sc.WORK_ROOT + "/Samples/SM_T02_GeometryScript")
    mesh = sc.new_mesh()
    options = unreal.GeometryScriptCopyMeshFromAssetOptions()
    requested = unreal.GeometryScriptMeshReadLOD()
    _, outcome = sc.AssetUtils.copy_mesh_from_static_mesh(asset, mesh, options, requested, None)
    return {"stats": sc.mesh_stats(mesh, "round-trip from asset"), "outcome": str(outcome)}


step("copy_mesh_from_static_mesh", step_readback)

RESULT["file"] = sc.write_json("t02_geometry_script.json", RESULT)
RESULT

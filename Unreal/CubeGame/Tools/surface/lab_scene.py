"""§18 / §20 — isolated review lab: view states A–D, instance scaling, performance samples.

Builds a dedicated level `/Game/CubeGame/Tests/Surface/L_SurfaceLab` (nothing in the game maps,
game lighting or game content is touched) that holds:
  * the four view states of the volume test, each framed by a fixed camera pose;
  * three instance groups (1 / 100 / 500 copies) for the performance comparison;
  * one directional light and one sky light so the states can be compared under the same light.

The lights exist only inside this test level. They are not the game's lighting, and the report
states this explicitly.

Output: Saved/SurfaceWork/lab.json (world path, actor names, camera poses, instance groups)
"""
import json
import os
import statistics
import sys
import time
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

LAB_LEVEL = "/Game/CubeGame/Tests/Surface/L_SurfaceLab"
SAMPLES = sc.WORK_ROOT + "/Samples"
MATS = "/Game/CubeGame/Tests/Surface/Materials"
RESULT = {"states": [], "groups": [], "errors": [], "lights": []}


def load(path):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if asset is None:
        raise RuntimeError(f"missing asset: {path}")
    return asset


def actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def spawn_mesh(asset_path, location, rotation=(0, 0, 0), label="sample", scale=(1.0, 1.0, 1.0)):
    asset = load(asset_path)
    actor = actors().spawn_actor_from_object(asset, unreal.Vector(*location), unreal.Rotator(*rotation))
    actor.set_actor_label(label)
    actor.set_actor_scale3d(unreal.Vector(*scale))
    return actor


def spawn_light(cls, location, rotation, intensity=None):
    light = actors().spawn_actor_from_class(cls, unreal.Vector(*location), unreal.Rotator(*rotation))
    light.set_actor_label(f"Lab_{cls.get_name()}")
    if intensity is not None:
        component = light.get_editor_property("light_component")
        if component is not None:
            component.set_editor_property("intensity", intensity)
    RESULT["lights"].append(light.get_actor_label())
    return light


def safe(name, fn):
    try:
        return fn()
    except Exception as exc:  # noqa: BLE001 - one failing prop must not lose the whole scene
        RESULT["errors"].append(f"{name}: {type(exc).__name__}: {exc}")
        RESULT["errors"].append(traceback.format_exc().splitlines()[-2])
        return None


def frame_metrics(asset, scale=1.0):
    """Bounds of the asset, used to place a camera that frames it identically in every state."""
    bounds = asset.get_bounding_box()
    centre, size = unreal.GeometryScript_Box.get_box_center_size(bounds)
    extent = [size.x * 0.5 * scale, size.y * 0.5 * scale, size.z * 0.5 * scale]
    return {"center": [centre.x * scale, centre.y * scale, centre.z * scale], "extent": extent}


def camera_for(center, extent, distance_factor=2.6, height_factor=0.7, fov=50.0):
    """One camera contract for all states: same direction, same framing rule."""
    distance = max(extent) * distance_factor
    return {
        "location": {"x": center[0] + distance, "y": center[1] - distance, "z": center[2] + max(extent) * height_factor},
        "rotation": {"pitch": -14.0, "yaw": 135.0, "roll": 0.0},
        "fOV": fov,
    }


def main():
    # 1. Isolated level (never the game map).
    level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not unreal.EditorAssetLibrary.does_asset_exist(LAB_LEVEL):
        if not level_subsystem.new_level(LAB_LEVEL):
            raise RuntimeError("could not create the isolated lab level")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    RESULT["world"] = world.get_path_name()
    RESULT["worldRefPath"] = world.get_path_name()

    # 2. Light: identical for every state inside this level only.
    safe("directional light", lambda: spawn_light(unreal.DirectionalLight, (0, 0, 600), (-38.0, 35.0, 0.0)))
    safe("sky light", lambda: spawn_light(unreal.SkyLight, (0, 0, 400), (0, 0, 0)))

    # 3. Backdrop, so silhouettes are readable and materials are not lit against pure black.
    def make_backdrop():
        backdrop = spawn_mesh(SAMPLES + "/SM_SurfaceFoliage_Base", (600, 0, -60), (0, 0, 0), "Lab_Backdrop",
                              scale=(6.0, 0.06, 6.0))
        component = backdrop.get_component_by_class(unreal.StaticMeshComponent)
        if component is not None:
            component.set_material(0, load(MATS + "/M_SurfaceGray"))
        return backdrop

    safe("backdrop", make_backdrop)

    # 4. View states A–D on the same large form.
    plans = [
        {"id": "A", "mesh": "SM_SurfaceFoliage_Base", "material": "gray",
         "note": "original geometry, single-tone grey"},
        {"id": "B", "mesh": "SM_SurfaceFoliage_A", "material": "gray",
         "note": "detailed geometry, single-tone grey, no normal map"},
        {"id": "C", "mesh": "SM_SurfaceFoliage_A", "material": "textured",
         "note": "detailed geometry with finished materials"},
        {"id": "C2", "mesh": "SM_SurfaceFoliage_Optimized", "material": "textured",
         "note": "optimised geometry (65% fewer triangles) with finished materials"},
        {"id": "D", "mesh": "SM_SurfaceFoliage_A", "material": "textured",
         "note": "the same as C seen from game distance", "distanceFactor": 9.0},
    ]
    gray = load(MATS + "/M_SurfaceGray")
    textured = load(MATS + "/M_SurfaceFoliage")
    x = 0.0
    for plan in plans:
        asset_path = f"{SAMPLES}/{plan['mesh']}"
        actor = spawn_mesh(asset_path, (x, 0, 0), (0, 30, 0), f"Lab_State{plan['id']}")
        component = actor.get_component_by_class(unreal.StaticMeshComponent)
        if component is not None:
            component.set_material(0, gray if plan["material"] == "gray" else textured)
        metrics = frame_metrics(load(asset_path))
        state = {
            "id": plan["id"],
            "actor": actor.get_actor_label(),
            "actorName": actor.get_name(),
            "mesh": asset_path,
            "material": plan["material"],
            "note": plan["note"],
            "bounds": metrics,
            "camera": camera_for(metrics["center"], metrics["extent"],
                                 distance_factor=plan.get("distanceFactor", 2.6)),
        }
        RESULT["states"].append(state)
        x += max(metrics["extent"]) * 4.0

    # 5. Instance groups for the performance comparison.
    base_bounds = frame_metrics(load(SAMPLES + "/SM_SurfaceFoliage_A"))
    spacing = max(base_bounds["extent"]) * 3.0
    origin_z = 2000.0
    for count in (1, 100, 500):
        started = time.time()
        group_actors = []
        side = int(count ** 0.5) + 1
        for index in range(count):
            row = index // side
            column = index % side
            location = (column * spacing, row * spacing, origin_z)
            actor = spawn_mesh(SAMPLES + "/SM_SurfaceFoliage_A", location, (0, 30, 0),
                               f"Lab_Inst{count}_{index}")
            group_actors.append(actor.get_name())
        RESULT["groups"].append({
            "count": count,
            "actors": len(group_actors),
            "components": len(group_actors),
            "secondsToSpawn": round(time.time() - started, 2),
            "firstActor": group_actors[0],
            "center": [side * spacing * 0.5, side * spacing * 0.5, origin_z],
        })

    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    RESULT["saved"] = True
    RESULT["actorCount"] = len(actors().get_all_level_actors())
    RESULT["file"] = sc.write_json("lab.json", RESULT)
    return {"world": RESULT["world"], "states": len(RESULT["states"]), "groups": [g["count"] for g in RESULT["groups"]],
            "actors": RESULT["actorCount"], "errors": RESULT["errors"]}


main()

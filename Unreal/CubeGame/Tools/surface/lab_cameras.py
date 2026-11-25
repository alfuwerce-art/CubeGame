"""§18 — camera contract for the view states A–D.

The first camera calculation used asset-local bounds and ignored the actor offset, so the
captures framed empty space (verified: Lit capture showed only the backdrop, Wireframe showed
the sample off to the side). This script reads each actor's real bounds and builds a
look-at camera aimed at that actor's centre, so every state is framed by the same rule.

Output: Saved/SurfaceWork/cameras.json
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

RESULT = {"cameras": [], "errors": []}
DIRECTION = unreal.Vector(1.0, -1.0, 0.45)


def camera_for_actor(actor, distance_factor=2.9, fov=50.0, height_bias=0.0):
    origin, extent = actor.get_actor_bounds(only_colliding_components=False)
    radius = max(extent.x, extent.y, extent.z)
    direction = DIRECTION.copy()
    direction.normalize()
    location = origin + direction * (radius * distance_factor)
    location.z += height_bias
    rotation = unreal.MathLibrary.find_look_at_rotation(location, origin)
    return {
        "stateCentre": [round(origin.x, 1), round(origin.y, 1), round(origin.z, 1)],
        "radiusCm": round(radius, 1),
        "camera": {
            "location": {"x": round(location.x, 2), "y": round(location.y, 2), "z": round(location.z, 2)},
            "rotation": {"pitch": round(rotation.pitch, 2), "yaw": round(rotation.yaw, 2), "roll": 0.0},
            "fOV": fov,
        },
    }


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    RESULT["world"] = world.get_path_name()
    if "L_SurfaceLab" not in RESULT["world"]:
        raise RuntimeError(f"not the lab level: {RESULT['world']}")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    for actor in actors:
        label = actor.get_actor_label()
        if not label.startswith("Lab_State"):
            continue
        try:
            entry = {"label": label, "name": actor.get_name()}
            entry.update(camera_for_actor(actor))
            entry["farCamera"] = camera_for_actor(actor, distance_factor=10.0)["camera"]
            RESULT["cameras"].append(entry)
        except Exception as exc:  # noqa: BLE001
            RESULT["errors"].append(f"{label}: {type(exc).__name__}: {exc}")
    RESULT["file"] = sc.write_json("cameras.json", RESULT)
    return RESULT


main()

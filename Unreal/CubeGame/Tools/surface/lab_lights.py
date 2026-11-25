"""§18 — add the two lights the review lab needs, idempotently.

The lab level was created without lights (the class-name call failed), so the states would
render black. This script is safe to re-run: it looks for `Lab_*` light labels first.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

RESULT = {"added": [], "existing": [], "errors": []}
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def existing_labels():
    return {actor.get_actor_label() for actor in actors.get_all_level_actors()}


def add_light(cls, label, location, rotation, intensity=None):
    if label in existing_labels():
        RESULT["existing"].append(label)
        return
    try:
        light = actors.spawn_actor_from_class(cls, unreal.Vector(*location), unreal.Rotator(*rotation))
        light.set_actor_label(label)
        if intensity is not None:
            component = light.get_editor_property("light_component")
            if component is not None:
                component.set_editor_property("intensity", float(intensity))
        RESULT["added"].append(label)
    except Exception as exc:  # noqa: BLE001
        RESULT["errors"].append(f"{label}: {type(exc).__name__}: {exc}")


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    RESULT["world"] = world.get_path_name()
    if "L_SurfaceLab" not in RESULT["world"]:
        raise RuntimeError(f"refusing to touch lights outside the lab level: {RESULT['world']}")
    add_light(unreal.DirectionalLight, "Lab_DirectionalLight", (0, 0, 600), (-38.0, 35.0, 0.0), 3.5)
    add_light(unreal.SkyLight, "Lab_SkyLight", (0, 0, 400), (0, 0, 0), 1.0)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    RESULT["lights"] = sorted(label for label in existing_labels() if label.startswith("Lab_") and "Light" in label)
    RESULT["file"] = sc.write_json("lab_lights.json", RESULT)
    return RESULT


main()

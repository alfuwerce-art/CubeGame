"""§18 — third lighting step: a real sky, and a brighter grey diagnostic material.

Findings so far (each from a capture that came back too dark to judge):
  * the lab level inherited two extra directional lights and two sky lights from the engine
    template — removed, one of each remains;
  * a real-time sky light needs a SkyAtmosphere component; without it the capture carries the
    engine warning and the sky contributes nothing;
  * offscreen capture has no temporal history, so auto exposure cannot adapt.

This step adds SkyAtmosphere, makes the directional light the atmosphere sun, and raises the
grey diagnostic material so the volume test can be judged without relying on exposure luck.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

RESULT = {"actions": [], "errors": []}
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    RESULT["world"] = world.get_path_name()
    if "L_SurfaceLab" not in RESULT["world"]:
        raise RuntimeError(f"not the lab level: {RESULT['world']}")

    labels = {actor.get_actor_label() for actor in actors.get_all_level_actors()}
    if "Lab_SkyAtmosphere" not in labels:
        atmosphere = actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        atmosphere.set_actor_label("Lab_SkyAtmosphere")
        RESULT["actions"].append("spawned Lab_SkyAtmosphere")

    for actor in actors.get_all_level_actors():
        cls = actor.get_class().get_name()
        if cls == "DirectionalLight":
            component = actor.get_component_by_class(unreal.DirectionalLightComponent)
            try:
                component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
                component.set_editor_property("atmosphere_sun_light", True)
                component.set_editor_property("intensity", 4.0)
                RESULT["actions"].append("directional light is now the atmosphere sun (intensity 4)")
            except Exception as exc:  # noqa: BLE001
                RESULT["errors"].append(f"directional: {exc}")
        if cls == "SkyLight":
            component = actor.get_component_by_class(unreal.SkyLightComponent)
            try:
                component.set_editor_property("real_time_capture", True)
                component.set_editor_property("intensity", 1.0)
                component.recapture_sky()
                RESULT["actions"].append("sky light recaptured against the new atmosphere")
            except Exception as exc:  # noqa: BLE001
                RESULT["errors"].append(f"sky light: {exc}")

    # Brighter grey diagnostic material: relief must be judgeable without exposure luck.
    material = unreal.EditorAssetLibrary.load_asset("/Game/CubeGame/Tests/Surface/Materials/M_SurfaceGray")
    if material is None:
        RESULT["errors"].append("M_SurfaceGray missing")
    else:
        changed = 0
        for expression in unreal.MaterialEditingLibrary.get_material_expressions(material):
            if expression.get_class().get_name() == "MaterialExpressionConstant3Vector":
                expression.set_editor_property("constant", unreal.LinearColor(0.8, 0.8, 0.8, 1.0))
                changed += 1
        unreal.MaterialEditingLibrary.recompile_material(material)
        unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
        RESULT["actions"].append(f"grey material brightened ({changed} constant changed)")

    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    RESULT["inventory"] = {}
    for actor in actors.get_all_level_actors():
        cls = actor.get_class().get_name()
        RESULT["inventory"][cls] = RESULT["inventory"].get(cls, 0) + 1
    RESULT["file"] = sc.write_json("lab_lighting3.json", RESULT)
    return RESULT


main()

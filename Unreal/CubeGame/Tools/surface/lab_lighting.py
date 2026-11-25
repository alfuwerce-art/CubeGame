"""§18 — diagnose and fix the review lab's lighting so A/B/C images are comparable.

Facts to establish first (the capture was too dark to judge relief):
  * which actors are really in the lab level, and how many directional lights compete
    (the engine drew the "multiple directional lights" warning into the capture);
  * the light types/intensities and mobility actually set;
  * whether auto exposure (which needs temporal history the offscreen capture does not have)
    is what darkens the image.

The fix stays inside the lab level: one directional light, a sky light, and a manual-exposure
post-process volume. Nothing here touches game lighting.

Output: Saved/SurfaceWork/lab_lighting.json
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

RESULT = {"before": {}, "actions": [], "after": {}, "errors": []}
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def classify(actor):
    cls = actor.get_class().get_name()
    entry = {"label": actor.get_actor_label(), "class": cls, "name": actor.get_name()}
    if "Light" in cls:
        try:
            component = actor.get_component_by_class(unreal.LightComponent)
            if component is not None:
                entry["intensity"] = round(float(component.get_editor_property("intensity")), 3)
                entry["mobility"] = str(actor.get_editor_property("mobility"))
                entry["castShadows"] = bool(component.get_editor_property("cast_shadows"))
        except Exception as exc:  # noqa: BLE001
            entry["lightError"] = str(exc)
    if cls == "PostProcessVolume":
        try:
            settings = actor.get_editor_property("settings")
            entry["autoExposure"] = str(settings.get_editor_property("auto_exposure_method"))
            entry["unbound"] = bool(actor.get_editor_property("unbound"))
        except Exception as exc:  # noqa: BLE001
            entry["ppError"] = str(exc)
    return entry


def snapshot():
    inventory = {}
    for actor in actors.get_all_level_actors():
        cls = actor.get_class().get_name()
        inventory[cls] = inventory.get(cls, 0) + 1
    lights = [classify(a) for a in actors.get_all_level_actors() if "Light" in a.get_class().get_name()]
    post = [classify(a) for a in actors.get_all_level_actors() if a.get_class().get_name() == "PostProcessVolume"]
    return {"inventory": inventory, "lights": lights, "postProcess": post}


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    RESULT["world"] = world.get_path_name()
    if "L_SurfaceLab" not in RESULT["world"]:
        raise RuntimeError(f"not the lab level: {RESULT['world']}")
    RESULT["before"] = snapshot()

    # 1. Keep exactly one directional light: the engine only uses one for direct shadowing and
    #    draws a warning while there are several.
    keep = "Lab_DirectionalLight"
    for actor in actors.get_all_level_actors():
        if actor.get_class().get_name() == "DirectionalLight" and actor.get_actor_label() != keep:
            RESULT["actions"].append(f"removed extra directional light {actor.get_actor_label()}")
            actors.destroy_actor(actor)

    # 2. Manual exposure: offscreen capture has no temporal history, so auto exposure cannot adapt.
    for actor in actors.get_all_level_actors():
        if actor.get_class().get_name() == "PostProcessVolume":
            settings = actor.get_editor_property("settings")
            settings.set_editor_property("override_auto_exposure_method", True)
            settings.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
            settings.set_editor_property("override_auto_exposure_bias", True)
            settings.set_editor_property("auto_exposure_bias", 11.0)
            actor.set_editor_property("settings", settings)
            actor.set_editor_property("unbound", True)
            RESULT["actions"].append("post-process volume set to manual exposure (unbound)")

    # 3. Give the sky light something to capture and make it real-time so it lights the scene now.
    for actor in actors.get_all_level_actors():
        if actor.get_class().get_name() == "SkyLight":
            component = actor.get_component_by_class(unreal.SkyLightComponent)
            if component is not None:
                try:
                    component.set_editor_property("real_time_capture", True)
                    component.set_editor_property("intensity", 2.0)
                    component.recapture_sky()
                    RESULT["actions"].append("sky light: real-time capture on, intensity 2.0, recaptured")
                except Exception as exc:  # noqa: BLE001
                    RESULT["errors"].append(f"sky light: {exc}")
        if actor.get_class().get_name() == "DirectionalLight":
            component = actor.get_component_by_class(unreal.DirectionalLightComponent)
            if component is not None:
                component.set_editor_property("intensity", 6.0)
                component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
                RESULT["actions"].append("directional light: intensity 6.0, movable")

    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    RESULT["after"] = snapshot()
    RESULT["file"] = sc.write_json("lab_lighting.json", RESULT)
    return RESULT


main()

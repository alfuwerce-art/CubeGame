"""§18 — second lighting step: one sky light and a manual-exposure post-process volume.

The lab level came from the engine's default template and already contained 2 directional and
2 sky lights; they competed with the lab lights and the engine drew a warning into the capture.
No post-process volume existed at all, so the previous manual-exposure change touched nothing.
Offscreen capture has no temporal history, so auto exposure cannot adapt and the image stayed dark.

Output: Saved/SurfaceWork/lab_lighting2.json
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

RESULT = {"actions": [], "errors": [], "final": {}}
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def ensure_post_process():
    for actor in actors.get_all_level_actors():
        if actor.get_class().get_name() == "PostProcessVolume":
            volume = actor
            RESULT["actions"].append(f"reused post-process volume {actor.get_actor_label()}")
            break
    else:
        volume = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        volume.set_actor_label("Lab_PostProcess")
        RESULT["actions"].append("spawned Lab_PostProcess")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    settings.set_editor_property("override_auto_exposure_method", True)
    settings.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    settings.set_editor_property("override_auto_exposure_bias", True)
    settings.set_editor_property("auto_exposure_bias", 12.0)
    volume.set_editor_property("settings", settings)
    check = volume.get_editor_property("settings")
    return {
        "unbound": bool(volume.get_editor_property("unbound")),
        "autoExposureMethod": str(check.get_editor_property("auto_exposure_method")),
        "bias": float(check.get_editor_property("auto_exposure_bias")),
    }


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    RESULT["world"] = world.get_path_name()
    if "L_SurfaceLab" not in RESULT["world"]:
        raise RuntimeError(f"not the lab level: {RESULT['world']}")

    # One sky light only.
    for actor in actors.get_all_level_actors():
        if actor.get_class().get_name() == "SkyLight" and actor.get_actor_label() != "Lab_SkyLight":
            RESULT["actions"].append(f"removed extra sky light {actor.get_actor_label()}")
            actors.destroy_actor(actor)

    try:
        RESULT["postProcess"] = ensure_post_process()
    except Exception as exc:  # noqa: BLE001
        RESULT["errors"].append(f"post process: {type(exc).__name__}: {exc}")

    for actor in actors.get_all_level_actors():
        if actor.get_class().get_name() == "SkyLight":
            component = actor.get_component_by_class(unreal.SkyLightComponent)
            if component is not None:
                try:
                    component.recapture_sky()
                    RESULT["actions"].append("sky light recaptured")
                except Exception as exc:  # noqa: BLE001
                    RESULT["errors"].append(f"recapture: {exc}")

    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    summary = {}
    for actor in actors.get_all_level_actors():
        cls = actor.get_class().get_name()
        summary[cls] = summary.get(cls, 0) + 1
    RESULT["final"]["inventory"] = summary
    RESULT["final"]["lights"] = sorted(a.get_actor_label() for a in actors.get_all_level_actors()
                                       if "Light" in a.get_class().get_name())
    RESULT["file"] = sc.write_json("lab_lighting2.json", RESULT)
    return RESULT


main()

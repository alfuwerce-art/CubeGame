"""В§18 вЂ” visual evidence AвЂ“D and diagnostic captures, rendered from the lab level.

Why this path: the SceneCaptureToolset offscreen `Capture` returned an all-black image twice
(identical hash for two different modes), and the lab's inherited lighting made Lit captures
unusable. A SceneCapture2D with explicit manual exposure and a render target keeps every knob
here, but its readback needs the frame to flush, so this module exposes `async def run()` and the
caller awaits it (the tool allows top-level await; a synchronous export produced black files).

Captured per view state:
  final   вЂ” SCS_FINAL_COLOR_LDR (states A/B/C/C2/D)
  basecol вЂ” SCS_BASE_COLOR      (Base Color diagnostic)
  normal  вЂ” SCS_NORMAL          (World Normal diagnostic)
Wireframe / Unlit show-flag variants are NOT captured: `unreal.ShowFlagsSetting` is not exposed in
this build (verified AttributeError), and that limitation is reported instead of faked.

Output: Saved/SurfaceWork/renders/<state>_<variant>.png + renders2.json
"""
import asyncio
import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

RENDER_DIR = os.path.join(sc.SURFACE_DIR, "renders2")
RESULT = {"renders": [], "errors": []}
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WIDTH, HEIGHT = 800, 600


def load_cameras():
    with open(os.path.join(sc.SURFACE_DIR, "cameras.json"), "r", encoding="utf-8") as handle:
        data = json.load(handle)
    cameras = {}
    for entry in data["cameras"]:
        cameras.setdefault(entry["label"], entry)
    return cameras


def make_capture(world, label):
    capture_actor = actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    capture_actor.set_actor_label(f"Lab_Capture_{label}")
    component = capture_actor.get_component_by_class(unreal.SceneCaptureComponent2D)
    target = unreal.RenderingLibrary.create_render_target2d(world, WIDTH, HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    component.set_editor_property("texture_target", target)
    component.set_editor_property("capture_every_frame", True)
    component.set_editor_property("fov_angle", 50.0)
    # No exposure override here: forcing AEM_MANUAL with a fixed bias turned every render black.
    # The lab level carries its own (now default) exposure; the comparison only needs it constant.
    return capture_actor, component


async def render(world, name, camera, source):
    capture_actor = None
    try:
        capture_actor, component = make_capture(world, name)
        location = camera["location"]
        rotation = camera["rotation"]
        capture_actor.set_actor_location(unreal.Vector(location["x"], location["y"], location["z"]), False, False)
        capture_actor.set_actor_rotation(unreal.Rotator(rotation["pitch"], rotation["yaw"], rotation["roll"]), False)
        component.set_editor_property("capture_source", source)
        component.capture_scene()
        await asyncio.sleep(0.35)          # let the renderer flush into the render target
        component.capture_scene()
        await asyncio.sleep(0.35)
        target = component.get_editor_property("texture_target")
        path = os.path.join(RENDER_DIR, f"{name}.png")
        if os.path.exists(path):
            os.remove(path)
        unreal.RenderingLibrary.export_render_target(world, target, RENDER_DIR, name)
        if os.path.exists(path):
            RESULT["renders"].append({"name": name, "path": path, "exists": True,
                                      "bytes": os.path.getsize(path), "captureSource": str(source)})
        else:
            produced = [f for f in os.listdir(RENDER_DIR) if f.startswith(name)]
            RESULT["renders"].append({"name": name, "exists": False, "produced": produced})
    except Exception as exc:  # noqa: BLE001
        RESULT["errors"].append(f"{name}: {type(exc).__name__}: {exc}")
    finally:
        if capture_actor is not None:
            actors.destroy_actor(capture_actor)


async def run():
    os.makedirs(RENDER_DIR, exist_ok=True)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    RESULT["world"] = world.get_path_name()
    if "L_SurfaceLab" not in RESULT["world"]:
        raise RuntimeError(f"not the lab level: {RESULT['world']}")
    cameras = load_cameras()
    states = ["Lab_StateA", "Lab_StateB", "Lab_StateC", "Lab_StateC2", "Lab_StateD"]
    for label in states:
        entry = cameras.get(label)
        if entry is None:
            RESULT["errors"].append(f"no camera for {label}")
            continue
        camera = entry["farCamera"] if label == "Lab_StateD" else entry["camera"]
        state = label.replace("Lab_State", "")
        await render(world, f"{state}_final", camera, unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        await render(world, f"{state}_basecol", camera, unreal.SceneCaptureSource.SCS_BASE_COLOR)
        await render(world, f"{state}_normal", camera, unreal.SceneCaptureSource.SCS_NORMAL)
    RESULT["file"] = sc.write_json("renders2.json", RESULT)
    return {"renders": len(RESULT["renders"]), "errors": RESULT["errors"]}

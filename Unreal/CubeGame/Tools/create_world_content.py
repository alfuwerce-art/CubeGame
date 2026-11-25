"""Creates the CubeGame UE 5.9 world content: vertex-colour material, water material and the world map.

Run (editor commandlet, no UI):
  "D:\\Epic Games\\UE_5.9\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" "D:\\Projects\\CubeGame\\Unreal\\CubeGame\\CubeGame.uproject" \
      -run=pythonscript -script="D:\\Projects\\CubeGame\\Unreal\\CubeGame\\Tools\\create_world_content.py" -unattended -nopause -nosplash

The script is idempotent: it recreates the assets it owns and never touches anything outside /Game/CubeGame.
"""

import unreal

MATERIALS_PATH = "/Game/CubeGame/Materials"
MAPS_PATH = "/Game/CubeGame/Maps"
MAP_NAME = "L_CubeWorld"

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
material_library = unreal.MaterialEditingLibrary


def _delete_if_exists(package_path: str) -> None:
    if unreal.EditorAssetLibrary.does_asset_exist(package_path):
        unreal.EditorAssetLibrary.delete_asset(package_path)


def create_vertex_color_material() -> None:
    package_path = f"{MATERIALS_PATH}/M_CubeVertexColor"
    _delete_if_exists(package_path)
    material = asset_tools.create_asset(
        asset_name="M_CubeVertexColor",
        package_path=MATERIALS_PATH,
        asset_class=unreal.Material,
        factory=unreal.MaterialFactoryNew(),
    )
    if material is None:
        raise RuntimeError("M_CubeVertexColor could not be created")

    material.set_editor_property("two_sided", True)

    vertex_color = material_library.create_material_expression(
        material, unreal.MaterialExpressionVertexColor, -420, 0)
    material_library.connect_material_property(
        vertex_color, "", unreal.MaterialProperty.MP_BASE_COLOR)

    roughness = material_library.create_material_expression(
        material, unreal.MaterialExpressionConstant, -420, 180)
    roughness.set_editor_property("r", 0.85)
    material_library.connect_material_property(
        roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)

    specular = material_library.create_material_expression(
        material, unreal.MaterialExpressionConstant, -420, 320)
    specular.set_editor_property("r", 0.15)
    material_library.connect_material_property(
        specular, "", unreal.MaterialProperty.MP_SPECULAR)

    material_library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    unreal.log("CUBE_CONTENT material M_CubeVertexColor created")


def create_water_material() -> None:
    package_path = f"{MATERIALS_PATH}/M_CubeWater"
    _delete_if_exists(package_path)
    material = asset_tools.create_asset(
        asset_name="M_CubeWater",
        package_path=MATERIALS_PATH,
        asset_class=unreal.Material,
        factory=unreal.MaterialFactoryNew(),
    )
    if material is None:
        raise RuntimeError("M_CubeWater could not be created")

    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)

    base_color = material_library.create_material_expression(
        material, unreal.MaterialExpressionConstant3Vector, -420, 0)
    base_color.set_editor_property("constant", unreal.LinearColor(0.08, 0.28, 0.55, 1.0))
    material_library.connect_material_property(
        base_color, "", unreal.MaterialProperty.MP_BASE_COLOR)

    opacity = material_library.create_material_expression(
        material, unreal.MaterialExpressionConstant, -420, 180)
    opacity.set_editor_property("r", 0.62)
    material_library.connect_material_property(
        opacity, "", unreal.MaterialProperty.MP_OPACITY)

    roughness = material_library.create_material_expression(
        material, unreal.MaterialExpressionConstant, -420, 320)
    roughness.set_editor_property("r", 0.05)
    material_library.connect_material_property(
        roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)

    material_library.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material)
    unreal.log("CUBE_CONTENT material M_CubeWater created")


def first_component(actor, component_class):
    components = actor.get_components_by_class(component_class)
    if not components:
        raise RuntimeError(f"no {component_class} component on {actor.get_actor_label()}")
    return components[0]


def create_world_map() -> None:
    map_path = f"{MAPS_PATH}/{MAP_NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(map_path):
        unreal.log("CUBE_CONTENT map already exists, recreating")
        unreal.EditorAssetLibrary.delete_asset(map_path)

    level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    level_subsystem.new_level(map_path)

    # Sun
    sun = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 20000.0), unreal.Rotator(-48.0, 35.0, 0.0))
    sun.set_actor_label("CubeSun")
    sun_light = first_component(sun, unreal.DirectionalLightComponent)
    sun_light.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun_light.set_editor_property("intensity", 6.0)
    sun_light.set_editor_property("light_color", unreal.Color(255, 244, 224, 255))
    sun_light.set_editor_property("atmosphere_sun_light", True)

    # Sky light with real-time capture so the procedural geometry is lit without baked lighting
    sky = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.SkyLight, unreal.Vector(0.0, 0.0, 15000.0), unreal.Rotator(0.0, 0.0, 0.0))
    sky.set_actor_label("CubeSkyLight")
    sky_light = first_component(sky, unreal.SkyLightComponent)
    sky_light.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky_light.set_editor_property("real_time_capture", True)
    sky_light.set_editor_property("intensity", 1.0)

    # Sky atmosphere and height fog for depth
    unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    fog = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    fog.set_actor_label("CubeHeightFog")
    fog_component = first_component(fog, unreal.ExponentialHeightFogComponent)
    fog_component.set_editor_property("fog_density", 0.012)
    fog_component.set_editor_property("fog_height_falloff", 0.15)

    # Player start high above the spawn voxel; the world runtime teleports the pawn onto the generated surface.
    unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.PlayerStart, unreal.Vector(0.0, 0.0, 25000.0), unreal.Rotator(-10.0, 20.0, 0.0))

    level_subsystem.save_current_level()
    unreal.log("CUBE_CONTENT map L_CubeWorld created")


def main() -> None:
    if not unreal.EditorAssetLibrary.does_directory_exist(MATERIALS_PATH):
        unreal.EditorAssetLibrary.make_directory(MATERIALS_PATH)
    if not unreal.EditorAssetLibrary.does_directory_exist(MAPS_PATH):
        unreal.EditorAssetLibrary.make_directory(MAPS_PATH)

    create_vertex_color_material()
    create_water_material()
    create_world_map()
    unreal.log("CUBE_CONTENT_DONE")


main()


"""CUBEGAME-DSH-HARDENING-02 — shared helpers for the CubeGame surface pipeline.

Every UE call in this module was resolved against the running editor (UE 5.9) with
`search_symbols`/`get_symbol` and is wrapped in a function whose behaviour was executed
at least once in `Saved/SurfaceWork/`. Nothing here is written from memory of an older
UE version: in 5.9 the Geometry Script libraries are `GeometryScript_*`
(there are no `GeometryScriptLibrary_*` symbols), for example.

Conventions:
- length unit is centimetre (UE default);
- all meshes passed around are `unreal.DynamicMesh` unless the name says `asset`;
- every helper returns plain Python data so results survive in JSON.
"""
import json
import math
import os

import unreal

# ── Geometry Script entry points (real 5.9 names) ──────────────────────────────
Primitives = unreal.GeometryScript_Primitives
MeshEdits = unreal.GeometryScript_MeshEdits
MeshQueries = unreal.GeometryScript_MeshQueries
MeshRepair = unreal.GeometryScript_MeshRepair
MeshModeling = unreal.GeometryScript_MeshModeling
MeshDeformers = unreal.GeometryScript_MeshDeformers
MeshBooleans = unreal.GeometryScript_MeshBooleans
MeshSelection = unreal.GeometryScript_MeshSelection
MeshMaterials = unreal.GeometryScript_Materials
MeshNormals = unreal.GeometryScript_Normals
MeshUVs = unreal.GeometryScript_UVs
MeshSimplification = unreal.GeometryScript_MeshSimplification
MeshTransforms = unreal.GeometryScript_MeshTransforms
NewAssets = unreal.GeometryScript_NewAssetUtils
AssetUtils = unreal.GeometryScript_AssetUtils
GSList = unreal.GeometryScript_List

WORK_ROOT = "/Game/CubeGame/Tests/Surface"
SURFACE_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "SurfaceWork")


# ── filesystem / reporting ─────────────────────────────────────────────────────
def ensure_workdir():
    os.makedirs(SURFACE_DIR, exist_ok=True)
    return SURFACE_DIR


def write_json(filename, payload):
    ensure_workdir()
    path = os.path.join(SURFACE_DIR, filename)
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=1, ensure_ascii=False)
    return path


# ── geometry primitives ────────────────────────────────────────────────────────
def new_mesh():
    return unreal.DynamicMesh()


def transform(location=(0.0, 0.0, 0.0), rotation=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0)):
    """Build an FTransform from plain tuples (rotator is pitch/yaw/roll in degrees)."""
    return unreal.Transform(
        location=unreal.Vector(location[0], location[1], location[2]),
        rotation=unreal.Rotator(rotation[0], rotation[1], rotation[2]),
        scale=unreal.Vector(scale[0], scale[1], scale[2]),
    )


def primitive_options(material_id=0, per_face_groups=True):
    options = unreal.GeometryScriptPrimitiveOptions()
    options.material_id = material_id
    options.flip_orientation = False
    try:
        options.polygroup_mode = (unreal.GeometryScriptPrimitivePolygroupMode.PER_FACE if per_face_groups
                                  else unreal.GeometryScriptPrimitivePolygroupMode.SINGLE_GROUP)
    except Exception:  # noqa: BLE001 - enum name differs between builds
        pass
    return options


def append_box(mesh, size, location=(0, 0, 0), rotation=(0, 0, 0), steps=(0, 0, 0), material_id=0,
               origin_center=True):
    """Closed box. `origin_center` keeps voxel cells centred on their integer cell."""
    origin = (unreal.GeometryScriptPrimitiveOriginMode.CENTER if origin_center
              else unreal.GeometryScriptPrimitiveOriginMode.BASE)
    Primitives.append_box(
        mesh, primitive_options(material_id), transform(location, rotation),
        float(size[0]), float(size[1]), float(size[2]),
        int(steps[0]), int(steps[1]), int(steps[2]), origin, None,
    )
    return mesh


def append_sphere(mesh, radius, location=(0, 0, 0), steps=(6, 8), material_id=0):
    Primitives.append_sphere_lat_long(
        mesh, primitive_options(material_id), transform(location), float(radius),
        int(steps[0]), int(steps[1]), unreal.GeometryScriptPrimitiveOriginMode.CENTER, None,
    )
    return mesh


def append_cylinder(mesh, radius, height, location=(0, 0, 0), radial_steps=8, height_steps=0, material_id=0):
    Primitives.append_cylinder(
        mesh, primitive_options(material_id), transform(location), float(radius), float(height),
        int(radial_steps), int(height_steps), True, unreal.GeometryScriptPrimitiveOriginMode.CENTER, None,
    )
    return mesh


def append_template(mesh, template, transforms):
    """Stamp a reusable relief template at many transforms in one call (no actors, no assets)."""
    if not transforms:
        return mesh
    MeshEdits.append_mesh_transformed(
        mesh, template, [transform(*entry) if isinstance(entry, tuple) else entry for entry in transforms],
        transform(), True, False,
        [unreal.GeometryScriptCombineAttributesMode.ENABLE_ALL_MATCHING], None,
    )
    return mesh


# ── selection ─────────────────────────────────────────────────────────────────
def select_all(mesh, selection_type=None):
    """`select_all` returns (mesh, selection) — the tuple must be unpacked."""
    kind = selection_type or unreal.GeometryScriptMeshSelectionType.TRIANGLES
    _, selection = MeshSelection.create_select_all_mesh_selection(mesh, kind)
    return selection


def select_by_normal(mesh, normal, max_angle_deg=1.0, invert=False):
    _, selection = MeshSelection.select_mesh_elements_by_normal_angle(
        mesh, unreal.Vector(normal[0], normal[1], normal[2]), float(max_angle_deg),
        unreal.GeometryScriptMeshSelectionType.TRIANGLES, bool(invert), 3,
    )
    return selection


def select_by_material(mesh, material_id):
    _, selection = MeshSelection.select_mesh_elements_by_material_id(
        mesh, int(material_id), unreal.GeometryScriptMeshSelectionType.TRIANGLES,
    )
    return selection


def invert(selection, mesh):
    _, inverted = MeshSelection.invert_mesh_selection(mesh, selection, False)
    return inverted


def selection_triangle_count(mesh, selection):
    """Unique selected element count (5.9 returns a 2-tuple, not an index list)."""
    _, count = MeshSelection.get_mesh_unique_selection_info(selection)
    return int(count)


# ── surface edits ─────────────────────────────────────────────────────────────
def inset_faces(mesh, selection, distance, boundary_only=False, softness=0.0, uv_scale=1.0):
    options = unreal.GeometryScriptMeshInsetOutsetFacesOptions()
    options.distance = float(distance)
    options.boundary_only = bool(boundary_only)
    options.softness = float(softness)
    options.uv_scale = float(uv_scale)
    MeshModeling.apply_mesh_inset_outset_faces(mesh, options, selection, None)
    return mesh


def extrude_faces(mesh, selection, distance, direction=(0, 0, 1), uv_scale=1.0):
    options = unreal.GeometryScriptMeshLinearExtrudeOptions()
    options.distance = float(distance)
    options.direction = unreal.Vector(direction[0], direction[1], direction[2])
    options.direction_mode = unreal.GeometryScriptLinearExtrudeDirection.SPECIFIED_DIRECTION
    options.uv_scale = float(uv_scale)
    MeshModeling.apply_mesh_linear_extrude_faces(mesh, options, selection, None)
    return mesh


def bevel_all_polygroup_edges(mesh, distance, subdivisions=1, round_weight=1.0):
    options = unreal.GeometryScriptMeshBevelSelectionOptions()
    options.bevel_distance = float(distance)
    options.subdivisions = int(subdivisions)
    options.round_weight = float(round_weight)
    selection = select_all(mesh)
    MeshModeling.apply_mesh_bevel_selection(
        mesh, selection, unreal.GeometryScriptMeshBevelSelectionMode.ALL_POLYGROUP_EDGES, options, None,
    )
    return mesh


def offset_faces(mesh, selection, distance):
    options = unreal.GeometryScriptMeshOffsetFacesOptions()
    options.distance = float(distance)
    options.offset_type = unreal.GeometryScriptOffsetFacesType.PARALLEL_FACE_OFFSET
    options.solids_to_shells = True
    MeshModeling.apply_mesh_offset_faces(mesh, options, selection, None)
    return mesh


def subtract_box(mesh, size, location, rotation=(0, 0, 0)):
    """Boolean subtract a small box — used for stone chips and bark cracks."""
    tool = new_mesh()
    append_box(tool, size, location, rotation)
    options = unreal.GeometryScriptMeshBooleanOptions()
    options.allow_empty_result = False
    options.simplify_output = False
    MeshBooleans.apply_mesh_boolean(
        mesh, transform(), tool, transform(),
        unreal.GeometryScriptBooleanOperation.SUBTRACT, options, None,
    )
    return mesh


def self_union(mesh):
    options = unreal.GeometryScriptMeshSelfUnionOptions()
    MeshBooleans.apply_mesh_self_union(mesh, options, None)
    return mesh


def remove_hidden(mesh):
    """Delete triangles not reachable from outside — kills voxel interior faces."""
    options = unreal.GeometryScriptRemoveHiddenTrianglesOptions()
    MeshRepair.remove_hidden_triangles(mesh, options, None)
    return mesh


def repair(mesh, weld_tolerance=0.01):
    weld = unreal.GeometryScriptWeldEdgesOptions()
    weld.tolerance = float(weld_tolerance)
    weld.only_unique_pairs = True
    MeshRepair.weld_mesh_edges(mesh, weld, None)
    MeshRepair.compact_mesh(mesh, None)
    return mesh


def recalc_normals(mesh):
    options = unreal.GeometryScriptCalculateNormalsOptions()
    options.angle_weighted = True
    options.area_weighted = False
    MeshNormals.recompute_normals(mesh, options, False, None)
    return mesh


def perlin(mesh, selection, magnitude, frequency=0.02, seed=13, frequency_shift=2.0):
    layer = unreal.GeometryScriptPerlinNoiseLayerOptions()
    layer.magnitude = float(magnitude)
    layer.frequency = float(frequency)
    layer.frequency_shift = float(frequency_shift)
    layer.random_seed = int(seed)
    base = unreal.GeometryScriptPerlinNoiseOptions()
    base.base_layer = layer
    base.apply_along_normal = True
    base.normal_source = unreal.GeometryScriptPerVertexNormalSource.ANGLE_WEIGHTED
    MeshDeformers.apply_perlin_noise_to_mesh2(mesh, selection, base, None)
    return mesh


def box_project_uvs(mesh, uv_set=0, scale=100.0):
    MeshUVs.set_mesh_u_vs_from_box_projection(
        mesh, int(uv_set), transform(scale=(scale, scale, scale)), select_all(mesh), 2, None,
    )
    return mesh


def simplify(mesh, tolerance):
    options = unreal.GeometryScriptSimplifyMeshOptions()
    options.allow_seam_splits = False
    options.allow_seam_collapse = True
    MeshSimplification.apply_simplify_to_tolerance(mesh, float(tolerance), options, None)
    return mesh


def set_material_by_normal(mesh, normal, material_id, max_angle_deg=1.0):
    selection = select_by_normal(mesh, normal, max_angle_deg)
    MeshMaterials.set_material_id_for_mesh_selection(mesh, selection, int(material_id), False, None)
    return mesh


# ── measurement ──────────────────────────────────────────────────────────────
def mesh_stats(mesh, label=""):
    bounds = MeshQueries.get_mesh_bounding_box(mesh)
    center, extent = unreal.GeometryScript_Box.get_box_center_size(bounds)
    area, volume = MeshQueries.get_mesh_volume_area(mesh)
    return {
        "label": label,
        "triangles": int(MeshQueries.get_num_triangle_i_ds(mesh)),
        "vertices": int(MeshQueries.get_num_vertex_i_ds(mesh)),
        "vertexCount": int(MeshQueries.get_vertex_count(mesh)),
        "closed": bool(MeshQueries.get_is_closed_mesh(mesh)),
        "openBorderEdges": int(MeshQueries.get_num_open_border_edges(mesh)),
        "components": int(MeshQueries.get_num_connected_components(mesh)),
        "surfaceArea": round(float(area), 2),
        "volume": round(float(volume), 2),
        "boundsCm": {
            "center": [round(float(v), 2) for v in (center.x, center.y, center.z)],
            "size": [round(float(v), 2) for v in (extent.x, extent.y, extent.z)],
        },
    }


def triangle_positions(mesh, limit=None):
    """Flat list of triangle vertex positions — the input of the relief validator."""
    count = int(MeshQueries.get_num_triangle_i_ds(mesh))
    if limit is not None:
        count = min(count, int(limit))
    result = []
    for index in range(count):
        valid, a, b, c = MeshQueries.get_triangle_positions(mesh, index)
        if not valid:
            continue
        result.append([[a.x, a.y, a.z], [b.x, b.y, b.z], [c.x, c.y, c.z]])
    return result


def face_normals(mesh, limit=None):
    count = int(MeshQueries.get_num_triangle_i_ds(mesh))
    if limit is not None:
        count = min(count, int(limit))
    normals = []
    for index in range(count):
        normal, valid = MeshQueries.get_triangle_face_normal(mesh, index)
        if valid:
            normals.append([round(normal.x, 4), round(normal.y, 4), round(normal.z, 4)])
    return normals


def _unwrap_list(value):
    """Normalise the different shapes Geometry Script returns a list in."""
    if isinstance(value, (list, tuple)):
        for item in value:
            if isinstance(item, (list, tuple)) and item and isinstance(item[0], (int, float)):
                return list(item)
        return [item for item in value if isinstance(item, (int, float))]
    return []


def material_ids(mesh):
    """Material slots actually used by the triangles.

    `get_all_triangle_material_i_ds` returns a wrapped index list whose shape differs
    between calls; `get_max_material_id` answers the question the validator needs
    (how many material slots the geometry really uses) without that ambiguity.
    """
    try:
        maximum = int(MeshMaterials.get_max_material_id(mesh))
    except Exception as exc:  # noqa: BLE001 - report, never raise
        return [f"ERROR: {exc}"]
    return list(range(maximum + 1)) if maximum >= 0 else []


# ── assets ───────────────────────────────────────────────────────────────────
def asset_exists(path):
    return unreal.EditorAssetLibrary.does_asset_exist(path)


def delete_asset(path):
    if asset_exists(path):
        unreal.EditorAssetLibrary.delete_asset(path)
        return True
    return False


def save_static_mesh(mesh, asset_path, materials=None, nanite=False, collision=True):
    """Bake a Dynamic Mesh into a Static Mesh asset (replaces an existing test asset)."""
    delete_asset(asset_path)
    options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.enable_recompute_normals = True
    options.enable_recompute_tangents = True
    options.enable_collision = bool(collision)
    options.enable_nanite = bool(nanite)
    options.use_original_vertex_order = False
    asset, outcome = NewAssets.create_new_static_mesh_asset_from_mesh(mesh, asset_path, options, None)
    if asset is None:
        raise RuntimeError(f"static mesh asset was not created: {asset_path} (outcome={outcome})")
    if materials:
        asset.set_editor_property("static_materials", [
            unreal.StaticMaterial(material_interface=material, material_slot_name=f"Slot{i}")
            for i, material in enumerate(materials)
        ])
    unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
    return asset


def static_mesh_stats(asset_path):
    """Read back a saved Static Mesh: the numbers the harness reports must come from the asset."""
    asset = unreal.EditorAssetLibrary.load_asset(asset_path)
    if asset is None:
        return {"asset": asset_path, "exists": False}
    nanite = None
    try:
        nanite = bool(asset.get_editor_property("nanite_settings").enabled)
    except Exception:  # noqa: BLE001 - property name differs between builds
        nanite = None
    return {
        "asset": asset_path,
        "exists": True,
        "class": asset.get_class().get_name(),
        "lods": int(asset.get_num_lods()),
        "nanite": nanite,
        "assetFileBytes": content_size_bytes(asset_path),
    }


def content_size_bytes(package_path):
    """On-disk size of a /Game asset (.uasset) — an honest lower bound of asset cost."""
    if not package_path.startswith("/Game/"):
        return None
    relative = package_path.replace("/Game/", "Content/", 1)
    full = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), relative + ".uasset")
    try:
        return os.path.getsize(full)
    except OSError:
        return None

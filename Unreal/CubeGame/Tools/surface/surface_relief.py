"""Surface Relief Module (CUBEGAME-DSH-HARDENING-02 §8).

A reusable tool for *detailing an existing voxel volume*, not a tree generator:

    1. the large form is given as voxel occupancy and stays untouched;
    2. only exposed outer faces are detailed (interior voxel faces are removed);
    3. relief is built from a small set of reusable stamp patterns;
    4. depth, scale and density are explicit parameters, not accident;
    5. the result is one merged Dynamic Mesh → one optimised Static Mesh.

Every UE call used here is a verified 5.9 Geometry Script symbol (see
`Saved/SurfaceWork/api_details.json` and `geometry_script_api.json`).

Measurements are separated from generation: `relief_report()` returns plain numbers the
Harness validators can check without trusting the generator's own opinion.
"""
import math
import random

import surface_common as sc

# ── presets (scale in centimetres; CubeGame block = 100 cm) ───────────────────
PRESETS = {
    "foliage": {
        "cell": 100.0,
        "group_size": 34.0,        # one leaf group ≈ 1/3 of a block face
        "group_thickness": 7.0,
        "relief_depth": 16.0,      # how far a group stands out of the block face
        "groups_per_face": 6.0,    # density per m² of exposed face
        "layer_ratio": 0.35,       # share of groups that get a second, crossed pad
        "jitter_deg": 22.0,
        "recess_ratio": 0.15,      # share of groups that sink into the block
        "recess_depth": 6.0,
    },
    "bark": {
        "cell": 100.0,
        "ridge_width": 16.0,
        "ridge_depth": 5.0,
        "ridges_per_face_axis": 2.5,
        "crack_width": 3.0,
        "crack_depth": 2.5,
        "crack_ratio": 0.45,
        "bevel": 2.0,
    },
    "stone": {
        "cell": 100.0,
        "bevel": 6.0,
        "chips": 4,
        "chip_size": (18.0, 26.0, 14.0),
        "chip_depth": 9.0,
    },
    "moss": {
        "cell": 100.0,
        "pad_radius": 16.0,
        "pad_height": 5.0,
        "pads_per_face": 5.0,
        "overlap": 0.35,           # share of pads that cross the stone/wood border
        "edge_soft": 2.0,
        "sphere_steps": (6, 8),
    },
}

AXES = {
    "+X": (1, 0, 0),
    "-X": (-1, 0, 0),
    "+Y": (0, 1, 0),
    "-Y": (0, -1, 0),
    "+Z": (0, 0, 1),
    "-Z": (0, 0, -1),
}


# ── 1. large form ────────────────────────────────────────────────────────────
def voxel_shell(cells, cell=100.0, material_id=0):
    """Closed shell of a voxel volume with interior faces removed.

    Self-union first (it resolves touching cells), then hidden-triangle removal, which is
    what keeps the detail pass off invisible internal surfaces.
    """
    mesh = sc.new_mesh()
    for (i, j, k) in cells:
        sc.append_box(mesh, (cell, cell, cell), (i * cell, j * cell, k * cell), material_id=material_id)
    sc.self_union(mesh)
    sc.remove_hidden(mesh)
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    return mesh


def exposed_faces(cells, cell=100.0):
    """Analytic outer faces of a voxel volume: a face exists only where the neighbour is empty.

    This is the explicit "do not detail invisible geometry" rule for voxel structures, and it
    costs nothing compared with a per-face ray query.
    """
    occupied = set(cells)
    faces = []
    for (i, j, k) in cells:
        for axis, normal in AXES.items():
            neighbour = (i + normal[0], j + normal[1], k + normal[2])
            if neighbour in occupied:
                continue
            center = (
                (i + normal[0] * 0.5) * cell,
                (j + normal[1] * 0.5) * cell,
                (k + normal[2] * 0.5) * cell,
            )
            faces.append({"cell": (i, j, k), "axis": axis, "normal": normal, "center": center, "cellSize": cell})
    return faces


def base_bbox(cells, cell=100.0):
    xs = [c[0] for c in cells]
    ys = [c[1] for c in cells]
    zs = [c[2] for c in cells]
    half = cell * 0.5
    return {
        "min": [min(xs) * cell - half, min(ys) * cell - half, min(zs) * cell - half],
        "max": [max(xs) * cell + half, max(ys) * cell + half, max(zs) * cell + half],
    }


# ── 2. reusable stamp patterns ───────────────────────────────────────────────
def face_basis(normal):
    """Two in-plane axes for a face with this normal."""
    n = normal
    if n[2] != 0:
        return (1, 0, 0), (0, 1, 0)
    if n[0] != 0:
        return (0, 1, 0), (0, 0, 1)
    return (1, 0, 0), (0, 0, 1)


def stamp_into_face(mesh, face, local_u, local_v, size_u, size_v, thickness, lift, yaw_deg=0.0, material_id=0,
                    normal_offset=0.0, cut=False):
    """Place one rectangular relief element on an exposed face.

    `lift` is measured along the face normal from the face plane: positive protrudes,
    negative sinks. With `cut=True` a negative lift becomes a real boolean recess instead of
    an overlapping floating box — a groove, not a hidden pad.
    """
    normal = face["normal"]
    centre = face["center"]
    u_axis, v_axis = face_basis(normal)
    px = centre[0] + u_axis[0] * local_u + v_axis[0] * local_v + normal[0] * (normal_offset + lift)
    py = centre[1] + u_axis[1] * local_u + v_axis[1] * local_v + normal[1] * (normal_offset + lift)
    pz = centre[2] + u_axis[2] * local_u + v_axis[2] * local_v + normal[2] * (normal_offset + lift)
    # Rotation: the box is built in world axes so that `thickness` always runs along the
    # face normal; `yaw_deg` only spins it inside the face plane.
    if normal[2] != 0:
        dims = (size_u, size_v, thickness)          # u along X, v along Y, thickness along Z
        spin = (0.0, 0.0, yaw_deg)                  # spin about Z
    elif normal[1] != 0:
        dims = (size_u, thickness, size_v)          # u along X, thickness along Y, v along Z
        spin = (0.0, yaw_deg, 0.0)                  # spin about Y
    else:
        dims = (thickness, size_u, size_v)          # thickness along X, u along Y, v along Z
        spin = (yaw_deg, 0.0, 0.0)                  # spin about X
    if cut:
        sc.subtract_box(mesh, dims, (px, py, pz), spin)
    else:
        sc.append_box(mesh, dims, (px, py, pz), spin, material_id=material_id)
    return mesh


def leaf_groups(mesh, faces, params, seed=7, material_id=0):
    """Foliage relief: readable leaf groups on block faces, built from the block geometry."""
    rnd = random.Random(seed)
    cell = params["cell"]
    groups = 0
    half = cell * 0.5
    for face in faces:
        area_m2 = (cell / 100.0) ** 2
        count = max(1, int(round(params["groups_per_face"] * area_m2)))
        for _ in range(count):
            u = rnd.uniform(-half + params["group_size"] * 0.4, half - params["group_size"] * 0.4)
            v = rnd.uniform(-half + params["group_size"] * 0.4, half - params["group_size"] * 0.4)
            depth = params["relief_depth"] * rnd.uniform(0.55, 1.0)
            recessed = rnd.random() < params["recess_ratio"]
            lift = -(params["recess_depth"] if recessed else depth) * 0.5
            size = params["group_size"] * rnd.uniform(0.75, 1.15)
            yaw = rnd.uniform(-params["jitter_deg"], params["jitter_deg"])
            stamp_into_face(mesh, face, u, v, size, size * rnd.uniform(0.6, 1.0),
                            params["group_thickness"], lift, yaw, material_id, cut=recessed)
            groups += 1
            if rnd.random() < params["layer_ratio"]:
                # Second, smaller pad crossed under the first: overlapping leaves, not a bump.
                lift2 = depth * 0.35
                stamp_into_face(mesh, face, u + rnd.uniform(-6, 6), v + rnd.uniform(-6, 6),
                                size * 0.7, size * 0.45, params["group_thickness"] * 0.8,
                                lift2, yaw + 68.0, material_id)
                groups += 1
    return groups


def bark_ridges(mesh, faces, params, seed=11, material_id=0):
    """Bark relief: shallow angular ridges and thin cracks along the grain."""
    rnd = random.Random(seed)
    cell = params["cell"]
    half = cell * 0.5
    pieces = 0
    for face in faces:
        # Grain runs along Z (up) for every non-horizontal face.
        if face["axis"] in ("+Z", "-Z"):
            continue
        count = max(2, int(round(params["ridges_per_face_axis"] * 2)))
        for index in range(count):
            u = -half + cell * (index + 0.5) / count + rnd.uniform(-4.0, 4.0)
            height = cell * rnd.uniform(0.55, 0.92)
            v = rnd.uniform(-(half - height * 0.5), half - height * 0.5)
            width = params["ridge_width"] * rnd.uniform(0.7, 1.2)
            lift = params["ridge_depth"] * rnd.uniform(0.5, 1.0) * 0.5
            stamp_into_face(mesh, face, u, v, width, height, params["ridge_depth"], lift, 0.0, material_id)
            pieces += 1
            if rnd.random() < params["crack_ratio"]:
                stamp_into_face(mesh, face, u + rnd.uniform(-9.0, 9.0), v + rnd.uniform(-height * 0.3, height * 0.3),
                                params["crack_width"], height * rnd.uniform(0.25, 0.6),
                                params["crack_depth"], -params["crack_depth"] * 0.5, 0.0, material_id)
                pieces += 1
    return pieces


def stone_chips(mesh, bbox, params, seed=5):
    """Stone chips: real boolean cuts on corners and edges, not painted cracks."""
    rnd = random.Random(seed)
    size = params["chip_size"]
    lo = bbox["min"]
    hi = bbox["max"]
    centre = [(lo[i] + hi[i]) * 0.5 for i in range(3)]
    cuts = 0
    corners = [
        (lo[0], lo[1], hi[2]), (hi[0], lo[1], hi[2]), (lo[0], hi[1], hi[2]), (hi[0], hi[1], hi[2]),
        (lo[0], lo[1], lo[2]), (hi[0], hi[1], hi[2]),
    ]
    rnd.shuffle(corners)
    for corner in corners[: max(1, params["chips"])]:
        sign = [1 if corner[i] > centre[i] else -1 for i in range(3)]
        location = tuple(corner[i] - sign[i] * size[i] * 0.32 for i in range(3))
        rotation = (rnd.uniform(-18.0, 18.0), rnd.uniform(-18.0, 18.0), rnd.uniform(-25.0, 25.0))
        sc.subtract_box(mesh, size, location, rotation)
        cuts += 1
    sc.remove_hidden(mesh)
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    return cuts


def moss_pads(mesh, faces, params, seed=3, material_id=1):
    """Moss layer: low volumetric pads on upward faces, crossing the stone/wood border."""
    rnd = random.Random(seed)
    cell = params["cell"]
    half = cell * 0.5
    pads = 0
    for face in faces:
        if face["axis"] != "+Z":
            continue
        count = max(2, int(round(params["pads_per_face"] * 1.0)))
        steps = params.get("sphere_steps", (6, 8))
        for _ in range(count):
            u = rnd.uniform(-half * 0.85, half * 0.85)
            v = rnd.uniform(-half * 0.85, half * 0.85)
            # Pads sit slightly above the surface so the moss reads as its own layer.
            squash = rnd.uniform(0.35, 0.55)
            radius = params["pad_radius"] * rnd.uniform(0.7, 1.25)
            centre = (
                face["center"][0] + u,
                face["center"][1] + v,
                face["center"][2] + params["pad_height"] * squash * 0.5,
            )
            sc.Primitives.append_sphere_lat_long(
                mesh, sc.primitive_options(material_id), sc.transform(centre, scale=(1.0, 1.0, squash)),
                radius, int(steps[0]), int(steps[1]), sc.unreal.GeometryScriptPrimitiveOriginMode.CENTER, None,
            )
            pads += 1
            if rnd.random() < params["overlap"]:
                # A pad hanging over the block edge: the material border is geometric, not painted.
                over = (
                    face["center"][0] + u + rnd.choice([-1, 1]) * half * 1.05,
                    face["center"][1] + v + rnd.choice([-1, 1]) * half * 1.05,
                    face["center"][2] - params["pad_height"] * 2.2,
                )
                sc.Primitives.append_sphere_lat_long(
                    mesh, sc.primitive_options(material_id), sc.transform(over, scale=(1.0, 1.0, 1.6)),
                    radius * 0.8, int(steps[0]), int(steps[1]),
                    sc.unreal.GeometryScriptPrimitiveOriginMode.CENTER, None,
                )
                pads += 1
    return pads


# ── 3. finishing ─────────────────────────────────────────────────────────────
def finalize(mesh, uv_scale=100.0, simplify_tolerance=0.0, nanite=False, materials=None, asset_path=None,
             drop_hidden=True):
    """Normals, UVs, optional simplification, then bake into one Static Mesh asset."""
    if drop_hidden:
        # Pads overlap the block: their buried triangles can never be seen, so they go.
        sc.remove_hidden(mesh)
    sc.repair(mesh)
    sc.recalc_normals(mesh)
    sc.box_project_uvs(mesh, 0, uv_scale)
    if simplify_tolerance and simplify_tolerance > 0:
        sc.simplify(mesh, simplify_tolerance)
        sc.repair(mesh)
    stats = sc.mesh_stats(mesh, "finalize")
    asset = None
    if asset_path:
        asset = sc.save_static_mesh(mesh, asset_path, materials=materials, nanite=nanite)
        stats["asset"] = sc.static_mesh_stats(asset_path)
    return asset, stats


# ── 4. measurement (feeds the Geometry Detail Validator) ──────────────────────
def silhouette_area(triangles, axis, grid=96):
    """Approximate silhouette area projected on a plane (axis 0/1/2 = drop X/Y/Z).

    Rasterises every triangle into a grid and counts covered cells. Used to prove the
    detail pass did not destroy the large form and that it really changed the outline.
    """
    if not triangles:
        return 0.0
    keep = [i for i in range(3) if i != axis]
    lo = [min(min(p[k] for p in tri) for tri in triangles) for k in keep]
    hi = [max(max(p[k] for p in tri) for tri in triangles) for k in keep]
    span = [max(1e-6, hi[i] - lo[i]) for i in range(2)]
    covered = set()
    for tri in triangles:
        pts = [(tri[0][keep[0]], tri[0][keep[1]]), (tri[1][keep[0]], tri[1][keep[1]]),
               (tri[2][keep[0]], tri[2][keep[1]])]
        min_u = max(0, int((min(p[0] for p in pts) - lo[0]) / span[0] * (grid - 1)))
        max_u = min(grid - 1, int((max(p[0] for p in pts) - lo[0]) / span[0] * (grid - 1)) + 1)
        min_v = max(0, int((min(p[1] for p in pts) - lo[1]) / span[1] * (grid - 1)))
        max_v = min(grid - 1, int((max(p[1] for p in pts) - lo[1]) / span[1] * (grid - 1)) + 1)
        for u in range(min_u, max_u + 1):
            cu = lo[0] + (u + 0.5) / grid * span[0]
            for v in range(min_v, max_v + 1):
                cv = lo[1] + (v + 0.5) / grid * span[1]
                if _point_in_triangle(cu, cv, pts):
                    covered.add((u, v))
    return round(len(covered) / float(grid * grid) * span[0] * span[1], 2)


def _point_in_triangle(px, py, pts):
    def sign(ax, ay, bx, by):
        return (ax - px) * (by - py) - (bx - px) * (ay - py)

    d1 = sign(pts[0][0], pts[0][1], pts[1][0], pts[1][1])
    d2 = sign(pts[1][0], pts[1][1], pts[2][0], pts[2][1])
    d3 = sign(pts[2][0], pts[2][1], pts[0][0], pts[0][1])
    has_neg = (d1 < 0) or (d2 < 0) or (d3 < 0)
    has_pos = (d1 > 0) or (d2 > 0) or (d3 > 0)
    return not (has_neg and has_pos)


def relief_report(triangles, bbox, tolerance=0.5):
    """How far the real geometry stands out of the original volume, and how much of it.

    protrusionMax / protrusionMean — centimetres beyond the original voxel bounding box.
    protrusionFraction — share of vertices that actually stand out (a painted texture
    cannot produce this number; only geometry can).
    """
    if not triangles:
        return {"vertices": 0, "protrusionMax": 0.0, "protrusionMean": 0.0, "protrusionFraction": 0.0}
    lo = bbox["min"]
    hi = bbox["max"]
    protrusions = []
    for tri in triangles:
        for vertex in tri:
            best = 0.0
            for axis in range(3):
                best = max(best, vertex[axis] - hi[axis], lo[axis] - vertex[axis])
            if best > 0:
                protrusions.append(best)
    total_vertices = len(triangles) * 3
    protrusions.sort()
    return {
        "vertices": total_vertices,
        "protrusionMax": round(protrusions[-1], 3) if protrusions else 0.0,
        "protrusionMean": round(sum(protrusions) / len(protrusions), 3) if protrusions else 0.0,
        "protrusionFraction": round(len([p for p in protrusions if p > tolerance]) / float(total_vertices), 4),
    }


def analyse(mesh, bbox, label):
    triangles = sc.triangle_positions(mesh)
    normals = sc.face_normals(mesh)
    distinct = sorted({tuple(round(v, 3) for v in normal) for normal in normals})
    report = {
        "label": label,
        "stats": sc.mesh_stats(mesh, label),
        "relief": relief_report(triangles, bbox),
        "surface": {
            "distinctFaceNormals": len(distinct),
            "materialIds": sc.material_ids(mesh),
            "uvSets": int(sc.MeshQueries.get_num_uv_sets(mesh)),
            "hasTriangleNormals": bool(sc.MeshQueries.get_has_triangle_normals(mesh)),
        },
        "silhouette": {
            "front": silhouette_area(triangles, 1),
            "side": silhouette_area(triangles, 0),
            "top": silhouette_area(triangles, 2),
        },
        "triangles": triangles[:6000],
        "triangleSampleComplete": len(triangles) <= 6000,
    }
    return report

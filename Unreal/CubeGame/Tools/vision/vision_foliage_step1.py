"""CUBEGAME-DSH-VISION-01 §20 — first correction iteration on an isolated sample.

Diagnosed cause of the rejected look (from REF-FOLIAGE-01 vs V4 / HARDENING-02 state B):
  R1 randomly rotated stamps destroy the axis-aligned voxel language;
  R2 one plate per group instead of several stepped lobes → no cavities, no self-shadow;
  R3 element size too large relative to the crown;
  R4 colour structure carried by the map instead of by stepped faces and light.

This builder changes exactly one strategy: clusters of small, axis-aligned, stepped lobes.
It does not touch the existing tree; it writes a new isolated asset under
/Game/CubeGame/Tests/Vision/Samples/.

Output: Saved/VisionWork/vision_foliage_step1.json
"""
import json
import os
import random
import sys

import unreal

SURFACE = r"D:\Projects\CubeGame\Unreal\CubeGame\Tools\surface"
if SURFACE not in sys.path:
    sys.path.insert(0, SURFACE)

import surface_common as sc  # noqa: E402
import surface_relief as sr  # noqa: E402

CELLS = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0), (0, 0, 1)]
CELL = 100.0
CELL_SIZE = CELL
ASSET = sc.WORK_ROOT.replace("/Surface", "/Vision") + "/Samples/SM_VisionFoliage_Step1"
RESULT = {"asset": ASSET, "errors": []}
RND = random.Random(20261125)

# Cluster pattern in face-local coordinates (u, v, lift, size, thickness, secondary lobe).
LOBE_OFFSETS = [
    (0.0, 0.0, 0.0, 17.0, 9.0),
    (11.0, 4.0, 4.0, 12.0, 8.0),
    (-9.0, 7.0, 5.0, 11.0, 7.0),
    (3.0, -10.0, 6.0, 10.0, 7.0),
    (-6.0, -6.0, 9.0, 8.0, 6.0),
]


def stepped_cluster(mesh, face, centre_u, centre_v, scale, material_id=0):
    """One leaf cluster: several axis-aligned cubes, stepped outward, no rotation."""
    placed = 0
    for (du, dv, lift, size, thickness) in LOBE_OFFSETS:
        if RND.random() < 0.35 and lift > 0:
            continue  # vary the cluster a little, but never rotate it
        sr.stamp_into_face(
            mesh, face,
            centre_u + du * scale, centre_v + dv * scale,
            size * scale, size * scale * RND.uniform(0.8, 1.15),
            thickness, lift, 0.0, material_id,
        )
        placed += 1
    return placed


def main():
    bbox = sr.base_bbox(CELLS, CELL)
    mesh = sr.voxel_shell(CELLS, CELL)
    faces = sr.exposed_faces(CELLS, CELL)
    clusters = 0
    lobes = 0
    half = CELL * 0.5
    for face in faces:
        # 3 clusters per exposed face at a leaf scale of ~1/6 of the block face
        for _ in range(3):
            u = RND.uniform(-half + 26.0, half - 26.0)
            v = RND.uniform(-half + 26.0, half - 26.0)
            scale = RND.uniform(0.85, 1.15)
            lobes += stepped_cluster(mesh, face, u, v, scale)
            clusters += 1
    asset, stats = sr.finalize(
        mesh, asset_path=ASSET, drop_hidden=False,
        materials=[unreal.EditorAssetLibrary.load_asset(
            "/Game/CubeGame/Tests/Surface/Materials/M_SurfaceGray")],
    )
    report = sr.analyse(mesh, bbox, "vision foliage step1")
    RESULT.update({
        "exposedFaces": len(faces),
        "clusters": clusters,
        "lobesPerCluster": round(lobes / max(1, clusters), 2),
        "triangles": report["stats"]["triangles"],
        "closed": report["stats"]["closed"],
        "components": report["stats"]["components"],
        "relief": report["relief"],
        "silhouette": report["silhouette"],
        "assetInfo": sc.static_mesh_stats(ASSET),
        "strategy": "axis-aligned stepped leaf clusters, 3 per face, 5 lobes per cluster",
        "changedFromRejected": [
            "no random rotation of stamps",
            "5 stepped lobes per cluster instead of 1 plate",
            "lobe size 8-17 cm instead of 34 cm",
            "material: single tone grey for judging geometry",
        ],
    })
    os.makedirs(sc.SURFACE_DIR.replace("SurfaceWork", "VisionWork"), exist_ok=True)
    path = os.path.join(sc.SURFACE_DIR.replace("SurfaceWork", "VisionWork"), "vision_foliage_step1.json")
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(RESULT, handle, indent=1, ensure_ascii=False)
    RESULT["file"] = path
    return json.dumps({key: RESULT[key] for key in ["asset", "clusters", "lobesPerCluster", "triangles",
                                                     "relief", "silhouette", "file"]}, indent=1)


main()

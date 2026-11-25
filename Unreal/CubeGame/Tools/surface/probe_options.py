"""CUBEGAME-DSH-HARDENING-02 / T01 — option-struct inventory for the surface pipeline.

The Geometry Script calls are configured by USTRUCTs; their field names are part of the
real API and must not be guessed. This dumps the writable fields of every option struct
the pipeline uses, plus the signatures of the modelling calls, into
Saved/SurfaceWork/api_details.json.

Read-only: inspects `unreal` classes, creates nothing.
"""
import inspect
import json
import os

import unreal

OUT_FILE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                        "SurfaceWork", "api_details.json")

OPTION_STRUCTS = [
    "GeometryScriptPrimitiveOptions",
    "GeometryScriptMeshExtrudeOptions",
    "GeometryScriptMeshLinearExtrudeOptions",
    "GeometryScriptMeshInsetOutsetFacesOptions",
    "GeometryScriptMeshBevelSelectionOptions",
    "GeometryScriptMeshOffsetOptions",
    "GeometryScriptMeshOffsetFacesOptions",
    "GeometryScriptMeshBooleanOptions",
    "GeometryScriptSimplifyMeshOptions",
    "GeometryScriptPerlinNoiseOptions",
    "GeometryScriptPerlinNoiseLayerOptions",
    "GeometryScriptDisplaceFromTextureOptions",
    "GeometryScriptAdaptiveTessellationOptions",
    "GeometryScriptCopyMeshToAssetOptions",
    "GeometryScriptCreateNewStaticMeshAssetOptions",
    "GeometryScriptBakeTextureOptions",
    "GeometryScriptBakeTypeOptions",
    "GeometryScriptBakeTargetMeshOptions",
    "GeometryScriptBakeSourceMeshOptions",
    "GeometryScriptBakeOutputType",
    "GeometryScriptBakeResolution",
    "GeometryScriptBakeSamplesPerPixel",
    "GeometryScriptBakeBitDepth",
    "GeometryScriptCalculateNormalsOptions",
    "GeometryScriptSetSimpleCollisionOptions",
    "GeometryScriptXAtlasOptions",
    "GeometryScriptRecomputeUVsOptions",
    "GeometryScriptNaniteOptions",
    "GeometryScriptWeldEdgesOptions",
    "GeometryScriptIterativeMeshSmoothingOptions",
    "GeometryScriptUniformRemeshOptions",
    "GeometryScriptSolidifyOptions",
    "GeometryScriptMeshSelectionType",
    "GeometryScriptMeshBevelSelectionMode",
    "GeometryScriptBooleanOperation",
    "GeometryScriptBakeOutputMode",
    "GeometryScriptBakeNormalSpace",
    "GeometryScriptBakeCurvatureTypeMode",
    "GeometryScriptMeshEditPolygroupOptions",
]

# Methods whose exact parameter list the pipeline depends on.
SIGNATURES = [
    ("GeometryScript_MeshModeling", ["apply_mesh_extrude", "apply_mesh_inset_outset_faces",
                                     "apply_mesh_bevel_selection", "apply_mesh_linear_extrude_faces",
                                     "apply_mesh_offset_faces"]),
    ("GeometryScript_MeshDeformers", ["apply_perlin_noise_to_mesh", "apply_displace_from_texture_map",
                                      "apply_iterative_smoothing_to_mesh"]),
    ("GeometryScript_MeshSimplification", ["apply_simplify_to_tolerance"]),
    ("GeometryScript_AssetUtils", ["copy_mesh_to_static_mesh"]),
    ("GeometryScript_Primitives", ["append_box", "append_rectangle", "append_simple_extrude_polygon"]),
    ("GeometryScript_MeshRepair", ["compact_mesh", "weld_mesh_edges", "fill_holes"]),
    ("GeometryScript_Normals", ["recompute_normals"]),
]


def struct_fields(name):
    cls = getattr(unreal, name, None)
    if cls is None:
        return None
    if not isinstance(cls, type):
        return None
    fields = []
    for attr in dir(cls):
        if attr.startswith("_"):
            continue
        value = getattr(cls, attr, None)
        if inspect.isroutine(value):
            continue
        fields.append(attr)
    return sorted(fields)


def main():
    os.makedirs(os.path.dirname(OUT_FILE), exist_ok=True)
    out = {"structs": {}, "signatures": {}, "enums": {}}
    for name in OPTION_STRUCTS:
        fields = struct_fields(name)
        if fields is None:
            out["structs"][name] = {"present": False}
            continue
        # Enum-typed helpers come back as classes with named constants; record them.
        members = [m for m in dir(getattr(unreal, name)) if m.isupper()]
        if members:
            out["enums"][name] = sorted(members)
        out["structs"][name] = {"present": True, "fields": fields}

    for class_name, methods in SIGNATURES:
        cls = getattr(unreal, class_name, None)
        entry = {}
        for method in methods:
            fn = getattr(cls, method, None) if cls is not None else None
            entry[method] = None if fn is None else str(getattr(fn, "__doc__", "") or "")
        out["signatures"][class_name] = entry

    with open(OUT_FILE, "w", encoding="utf-8") as handle:
        json.dump(out, handle, indent=1, ensure_ascii=False)
    return json.dumps({
        "file": OUT_FILE,
        "structsPresent": [k for k, v in out["structs"].items() if v.get("present")],
        "structsMissing": [k for k, v in out["structs"].items() if not v.get("present")],
    }, indent=1)


main()

"""T14-support / В§14 вЂ” procedural surface maps for the CubeGame voxel-pixel style.

Renders height, normal, base colour and roughness maps from *procedural structure*
(leaf silhouettes, bark grain, stone plates, moss blobs) вЂ” never from a brightened
photograph, and never by exporting a reference image.

Import path sets texture colour space, compression, filter and mip generation explicitly,
and records what actually applied, so the Material Validator can check the real asset
instead of the intent.

Output: /Game/CubeGame/Tests/Surface/Textures/T_Surface<Name>_{H,N,BC,R}
        Saved/SurfaceWork/textures.json
"""
import json
import math
import os
import random
import struct
import zlib

import unreal

sys_names = ("surface_common",)
import sys  # noqa: E402

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import surface_common as sc  # noqa: E402

TEX_DIR = "/Game/CubeGame/Tests/Surface/Textures"
PNG_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                       "SurfaceWork", "textures_png")
SIZE = 256
RESULT = {"imported": [], "errors": []}


# в”Ђв”Ђ tiny PNG writer (no external dependency inside the editor) в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def write_png(path, width, height, rows, channels=1):
    raw = bytearray()
    for row in rows:
        raw.append(0)
        for value in row:
            raw.append(max(0, min(255, int(round(value)))))
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    header = struct.pack(">IIBBBBB", width, height, 8, 0 if channels == 1 else 2, 0, 0, 0)
    payload = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as handle:
        handle.write(payload)


# в”Ђв”Ђ procedural structure в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def value_noise(seed, size=SIZE, cells=8):
    rnd = random.Random(seed)
    grid = [[rnd.random() for _ in range(cells + 1)] for _ in range(cells + 1)]
    out = [[0.0] * size for _ in range(size)]
    for y in range(size):
        fy = y / size * cells
        iy = int(fy)
        ty = fy - iy
        ty = ty * ty * (3 - 2 * ty)
        for x in range(size):
            fx = x / size * cells
            ix = int(fx)
            tx = fx - ix
            tx = tx * tx * (3 - 2 * tx)
            a = grid[iy][ix] * (1 - tx) + grid[iy][ix + 1] * tx
            b = grid[iy + 1][ix] * (1 - tx) + grid[iy + 1][ix + 1] * tx
            out[y][x] = a * (1 - ty) + b * ty
    return out


def blur(source, radius=1, size=SIZE):
    out = [[0.0] * size for _ in range(size)]
    for y in range(size):
        for x in range(size):
            total = 0.0
            count = 0
            for dy in range(-radius, radius + 1):
                for dx in range(-radius, radius + 1):
                    yy = min(size - 1, max(0, y + dy))
                    xx = min(size - 1, max(0, x + dx))
                    total += source[yy][xx]
                    count += 1
            out[y][x] = total / count
    return out


def height_leaf(seed):
    """Leaf-cluster height: overlapping angular pads with a soft centre and hard rim."""
    rnd = random.Random(seed)
    height = [[0.0] * SIZE for _ in range(SIZE)]
    leaf_count = 9
    for _ in range(leaf_count):
        cx = rnd.uniform(0.15, 0.85) * SIZE
        cy = rnd.uniform(0.15, 0.85) * SIZE
        rx = rnd.uniform(0.10, 0.19) * SIZE
        ry = rx * rnd.uniform(0.5, 0.75)
        angle = rnd.uniform(0.0, math.pi)
        peak = rnd.uniform(0.6, 1.0)
        ca, sa = math.cos(angle), math.sin(angle)
        for y in range(SIZE):
            for x in range(SIZE):
                dx = x - cx
                dy = y - cy
                u = (dx * ca + dy * sa) / rx
                v = (-dx * sa + dy * ca) / ry
                # jagged rim: the leaf edge is not an ellipse
                radius = math.hypot(u, v) * (1.0 + 0.13 * math.sin(math.atan2(v, u) * 7.0))
                if radius >= 1.0:
                    continue
                dome = (1.0 - radius * radius) ** 0.5
                value = peak * (0.72 + 0.28 * dome)
                if abs(v) < 0.06:  # mid vein
                    value *= 0.82
                if value > height[y][x]:
                    height[y][x] = value
    return height


def height_bark(seed):
    """Bark height: vertical grooves with broken, angular edges вЂ” not a vertical stripe pattern."""
    noise = value_noise(seed, cells=6)
    fine = value_noise(seed + 1, cells=24)
    height = [[0.0] * SIZE for _ in range(SIZE)]
    for y in range(SIZE):
        for x in range(SIZE):
            groove = 0.5 + 0.5 * math.sin((x / SIZE) * math.pi * 14.0 + noise[y][x] * 6.0)
            ridge = 1.0 - abs(groove - 0.5) * 2.0
            crack = 1.0 if fine[y][x] > 0.72 else 0.0
            height[y][x] = max(0.0, min(1.0, ridge * (0.82 + 0.18 * noise[y][x]) - crack * 0.35))
    return blur(height, 1)


def height_stone(seed):
    """Stone height: angular plates with bevel-like edges and local pits."""
    rnd = random.Random(seed)
    seeds = [(rnd.uniform(0, SIZE), rnd.uniform(0, SIZE), rnd.uniform(0.5, 1.0)) for _ in range(14)]
    noise = value_noise(seed + 3, cells=10)
    height = [[0.0] * SIZE for _ in range(SIZE)]
    for y in range(SIZE):
        for x in range(SIZE):
            d1, d2 = 1e9, 1e9
            for (sx, sy, weight) in seeds:
                # angular distance metric -> plate-like cells
                d = (abs(x - sx) ** 1.35 + abs(y - sy) ** 1.35) ** (1 / 1.35) / SIZE * weight
                if d < d1:
                    d2, d1 = d1, d
                elif d < d2:
                    d2 = d
            edge = min(1.0, (d2 - d1) * 6.0)          # 0 on a border, 1 inside a plate
            height[y][x] = 0.35 + 0.45 * edge + 0.2 * noise[y][x]
    return blur(height, 1)


def height_moss(seed):
    """Moss height: low, uneven pads with a soft rim (a layer, not a flat green fill)."""
    rnd = random.Random(seed)
    bumps = [(rnd.uniform(0, SIZE), rnd.uniform(0, SIZE), rnd.uniform(0.06, 0.16) * SIZE) for _ in range(26)]
    noise = value_noise(seed + 5, cells=16)
    height = [[0.0] * SIZE for _ in range(SIZE)]
    for y in range(SIZE):
        for x in range(SIZE):
            value = 0.0
            for (bx, by, radius) in bumps:
                d = math.hypot(x - bx, y - by) / radius
                if d < 1.0:
                    value = max(value, (1.0 - d * d) ** 0.6)
            height[y][x] = min(1.0, value * (0.8 + 0.2 * noise[y][x]))
    return blur(height, 1)


PATTERNS = {
    "Foliage": (height_leaf, (0.24, 0.34, 0.14), (0.42, 0.56, 0.24), 0.82),
    "Bark": (height_bark, (0.20, 0.15, 0.11), (0.34, 0.26, 0.19), 0.88),
    "Stone": (height_stone, (0.30, 0.30, 0.29), (0.46, 0.46, 0.44), 0.90),
    "Moss": (height_moss, (0.20, 0.30, 0.12), (0.34, 0.45, 0.18), 0.86),
}


def normal_from_height(height, strength=2.2):
    rows = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            left = height[y][(x - 1) % SIZE]
            right = height[y][(x + 1) % SIZE]
            down = height[(y - 1) % SIZE][x]
            up = height[(y + 1) % SIZE][x]
            dx = (right - left) * strength
            dy = (up - down) * strength
            nx, ny, nz = -dx, -dy, 1.0
            length = math.sqrt(nx * nx + ny * ny + nz * nz)
            row.extend([(nx / length * 0.5 + 0.5) * 255.0, (ny / length * 0.5 + 0.5) * 255.0,
                        (nz / length * 0.5 + 0.5) * 255.0])
        rows.append(row)
    return rows


def colorised(height, dark, light):
    rows = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            value = 0.35 + 0.65 * height[y][x]   # stylised ramp, moderate contrast
            for channel in range(3):
                base = dark[channel] + (light[channel] - dark[channel]) * value
                row.append(base * 255.0)
        rows.append(row)
    return rows


def roughness_map(height, base):
    rows = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            # crevices are rougher than the exposed surface
            row.append((base + (1.0 - height[y][x]) * 0.12) * 255.0)
        rows.append(row)
    return rows


# в”Ђв”Ђ import with explicit texture settings в”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђв”Ђ
def import_texture(png_path, asset_name, compression, srgb, filter_name, lod_group=None):
    task = unreal.AssetImportTask()
    task.filename = png_path
    task.destination_path = TEX_DIR
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset_path = f"{TEX_DIR}/{asset_name}"
    texture = unreal.EditorAssetLibrary.load_asset(asset_path)
    applied = {}
    if texture is None:
        RESULT["errors"].append(f"import failed: {asset_name}")
        return None
    settings = [
        ("srgb", srgb),
        ("compression_settings", getattr(unreal.TextureCompressionSettings, compression, None)),
        ("filter", getattr(unreal.TextureFilter, filter_name, None)),
        ("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE),
    ]
    if lod_group is not None:
        settings.append(("lod_group", getattr(unreal.TextureLODGroup, lod_group, None) if hasattr(unreal, "TextureLODGroup") else None))
    for prop, value in settings:
        if value is None:
            applied[prop] = "UNAVAILABLE"
            continue
        try:
            texture.set_editor_property(prop, value)
            applied[prop] = str(value)
        except Exception as exc:  # noqa: BLE001
            applied[prop] = f"ERROR: {exc}"
    unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False)

    def readback(prop, default=None):
        try:
            return str(texture.get_editor_property(prop))
        except Exception:  # noqa: BLE001 - optional readback
            return default

    RESULT["imported"].append({
        "asset": asset_path,
        "applied": applied,
        "srgbNow": readback("srgb"),
        "compressionNow": readback("compression_settings"),
        "filterNow": readback("filter"),
        "mipGenNow": readback("mip_gen_settings"),
        "sourceSize": [SIZE, SIZE],
        "bytes": sc.content_size_bytes(asset_path),
    })
    return asset_path


def main():
    os.makedirs(PNG_DIR, exist_ok=True)
    for name, (generator, dark, light, roughness) in PATTERNS.items():
        height = generator(hash(name) % 1000)
        height_rows = [[value * 255.0 for value in row] for row in height]
        write_png(os.path.join(PNG_DIR, f"{name}_H.png"), SIZE, SIZE, height_rows, 1)
        write_png(os.path.join(PNG_DIR, f"{name}_N.png"), SIZE, SIZE, normal_from_height(height), 3)
        write_png(os.path.join(PNG_DIR, f"{name}_BC.png"), SIZE, SIZE, colorised(height, dark, light), 3)
        write_png(os.path.join(PNG_DIR, f"{name}_R.png"), SIZE, SIZE, roughness_map(height, roughness), 1)

        import_texture(os.path.join(PNG_DIR, f"{name}_H.png"), f"T_Surface{name}_H", "TC_GRAYSCALE", False,
                       "TF_BILINEAR")
        import_texture(os.path.join(PNG_DIR, f"{name}_N.png"), f"T_Surface{name}_N", "TC_NORMALMAP", False,
                       "TF_BILINEAR")
        import_texture(os.path.join(PNG_DIR, f"{name}_BC.png"), f"T_Surface{name}_BC", "TC_DEFAULT", True,
                       "TF_BILINEAR")
        import_texture(os.path.join(PNG_DIR, f"{name}_R.png"), f"T_Surface{name}_R", "TC_GRAYSCALE", False,
                       "TF_BILINEAR")
    RESULT["file"] = sc.write_json("textures.json", RESULT)
    return {"imported": len(RESULT["imported"]), "errors": RESULT["errors"], "file": RESULT["file"]}


main()

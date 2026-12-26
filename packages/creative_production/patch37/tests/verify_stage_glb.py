"""Decode the C++ fixture using only the Python standard library."""
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def decode(blob, width, depth, expected_markers):
    magic, version, length, json_size, tag = struct.unpack_from("<4sIII4s", blob)
    require((magic, version, length, tag) == (b"glTF", 2, len(blob), b"JSON"), "header")
    require(json_size % 4 == 0, "JSON alignment")
    doc = json.loads(blob[20:20 + json_size])
    size, tag = struct.unpack_from("<I4s", blob, 20 + json_size)
    binary = memoryview(blob)[28 + json_size:]
    require(tag == b"BIN\x00" and len(binary) == size == doc["buffers"][0]["byteLength"], "BIN")
    require(doc["asset"]["version"] == "2.0", "asset version")
    scene = doc["scenes"][doc["scene"]]
    node = doc["nodes"][scene["nodes"][0]]
    primitive = doc["meshes"][node["mesh"]]["primitives"][0]
    require(primitive.get("mode", 4) == 4, "expected triangle list")

    def read(index, kind, component, fmt):
        acc = doc["accessors"][index]
        require((acc["type"], acc["componentType"]) == (kind, component), "accessor type")
        view = doc["bufferViews"][acc["bufferView"]]
        offset = view.get("byteOffset", 0)
        start = offset + acc.get("byteOffset", 0)
        item = struct.Struct(fmt)
        step = view.get("byteStride", item.size)
        count = acc["count"]
        require(view["buffer"] == 0 and count > 0 and step >= item.size, "view")
        require(0 <= offset <= start and start % 4 == 0 and step % 4 == 0, "alignment")
        end = start + (count - 1) * step + item.size
        require(end <= offset + view["byteLength"] <= len(binary), "view bounds")
        return [item.unpack_from(binary, start + i * step) for i in range(count)]

    attrs = primitive["attributes"]
    points = read(attrs["POSITION"], "VEC3", 5126, "<3f")
    normals = read(attrs["NORMAL"], "VEC3", 5126, "<3f")
    uvs = read(attrs["TEXCOORD_0"], "VEC2", 5126, "<2f")
    indices = [i for i, in read(primitive["indices"], "SCALAR", 5125, "<I")]
    require(len(points) == len(normals) == len(uvs) == width * depth, "vertex counts")
    require(len(indices) == (width-1) * (depth-1) * 6 and max(indices) < len(points), "index bounds")
    bounds = doc["accessors"][attrs["POSITION"]]
    for k, axis in enumerate(zip(*points)):
        require(all(math.isfinite(v) for v in axis), "nonfinite coordinate")
        for field, expected in (("min", min(axis)), ("max", max(axis))):
            require(struct.pack("<f", bounds[field][k]) == struct.pack("<f", expected), field)
    for normal, uv in zip(normals, uvs):
        require(normal[1] > 0 and abs(sum(t * t for t in normal) - 1) < 1e-6, "normal")
        require(all(0 <= t <= 1 for t in uv), "UV")

    markers = node["extras"]["mtbxPlacements"]
    ids = [m["id"] for m in markers]
    require(len(set(ids)) == len(ids) == expected_markers, "marker identity")
    require(all(isinstance(s, str) and s.isdecimal() and int(s) < 2**64 for s in ids), "ID precision")
    if width == 43:
        # Unpack the independent, fixed-width lossless recipe including
        # negative zero and seeds too large for JSON binary64 numbers.
        recipe = doc["asset"]["extras"]["mtbxRecipeV1"]
        expected = struct.pack(">QQdddddQdQQdddddQ",
                               43, 29, 101.5, 93.25, -0.0, 17.5, 0.1723, 7, 0.625,
                               2**64-1, 101, 1.25, 98.5, 2.75, 91.0, 0.375, 0xfedcba9876543210)
        require(recipe == expected.hex(), "lossless terrain recipe")
    else:
        require("mtbxRecipeV1" not in doc["asset"].get("extras", {}), "unexpected recipe")
    # Barycentric test uses only the exported float data and actual indices.
    heights = [False] * len(markers)
    for i in range(0, len(indices), 3):
        a, b, c = (points[j] for j in indices[i:i + 3])
        bx, bz, cx, cz = b[0]-a[0], b[2]-a[2], c[0]-a[0], c[2]-a[2]
        det = bx*cz - bz*cx
        require(det < 0, "triangle winding or collapse")
        for j, marker in enumerate(markers):
            x, y, z = marker["position"]
            u = ((x-a[0])*cz - (z-a[2])*cx) / det
            v = (bx*(z-a[2]) - bz*(x-a[0])) / det
            if min(u, v, 1-u-v) >= -1e-6:
                actual = (1-u-v)*a[1] + u*b[1] + v*c[1]
                heights[j] |= abs(y-actual) <= 2e-6
    require(all(heights), "marker off exported surface")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as root:
        output = Path(root) / "stage.glb"
        dense = Path(root) / "fine.glb"
        subprocess.run([sys.argv[1], str(output), str(dense)], check=True)
        decode(output.read_bytes(), 23, 11, 20)
        decode(dense.read_bytes(), 4097, 2, 64)
        editable = Path(root) / "editable.glb"
        subprocess.run([sys.argv[2], str(editable)], check=True)
        decode(editable.read_bytes(), 43, 29, 101)
        print("Verified GLB geometry, bounds, normals, UVs, winding, recipe and 185 placements")

"""Optional software EGL regression for the actual CPU-staged GLBs."""
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import moderngl as gl

from verify_stage_glb import require


def draw(ctx, program, target, path, packet=None):
    data = path.read_bytes()
    size, = struct.unpack_from("<I", data, 12)
    doc = json.loads(data[20:20 + size])
    vertices, indices = doc["bufferViews"]
    require(vertices["byteStride"] == 32, "unexpected packed vertex layout")
    width, _, depth = doc["accessors"][0]["max"]
    program["extent"].value = (width, depth)

    def stream(view):
        start = 28 + size + view.get("byteOffset", 0)
        return memoryview(data)[start:start + view["byteLength"]]

    vertex_data, index_data = stream(vertices), stream(indices)
    if packet:
        raw_vertices, raw_indices, raw_markers = packet
        # Use the actual draw packet after the C++ terrain owner was dropped.
        require(raw_vertices == vertex_data and raw_indices == index_data, "draw stream mismatch")
        vertex_data, index_data = raw_vertices, raw_indices
        markers = doc["nodes"][0]["extras"]["mtbxPlacements"]
        require(len(raw_markers) == len(markers) == 64, "marker count")
        for line, marker in zip(raw_markers, markers):
            identity, *coords = line.split()
            require(identity == marker["id"] and list(map(float, coords)) == marker["position"],
                    "draw marker differs from saved GLB")
    vbo, ibo = ctx.buffer(vertex_data), ctx.buffer(index_data)
    mesh = ctx.vertex_array(program, [(vbo, "3f 3f 2f", "pos", "normal", "uv")],
                            ibo, index_element_size=4)
    target.clear(-1, -1, -1, -1)
    mesh.render(gl.TRIANGLES)
    pixels = target.read(components=4, dtype="f4")
    require(ctx.error == "GL_NO_ERROR", "OpenGL draw failed")
    mesh.release()
    vbo.release()
    ibo.release()
    w, h = target.size
    require(len(pixels) == w * h * 16, "incomplete readback")
    error, low, high = 0.0, math.inf, -math.inf
    for index, pixel in enumerate(struct.iter_unpack("=4f", pixels)):
        require(all(map(math.isfinite, pixel)), "nonfinite fragment")
        u, v, facing, elevation = pixel
        require(facing > 0, "culled triangle, hole or inverted normal")
        y, x = divmod(index, w)
        error = max(error, abs(u - (x + 0.5) / w), abs(v - (1 - (y + 0.5) / h)))
        low, high = min(low, elevation), max(high, elevation)
    require(error < 1e-5 and high - low > 0.001, "UV mismatch or lost elevation")
    print(f"{path.name} covered {w*h} samples, maximum UV error {error:.3g}")


if __name__ == "__main__":
    # Build real fixtures before creating the context. No window or display.
    with tempfile.TemporaryDirectory() as root:
        paths = [Path(root) / name for name in ("stage.glb", "fine.glb", "editable.glb")]
        subprocess.run([sys.argv[1], *paths[:2]], check=True)
        subprocess.run([sys.argv[2], paths[2]], check=True)
        packet = [Path(root) / name for name in ("draw.glb", "vertices.bin", "indices.bin", "markers.txt")]
        subprocess.run([sys.argv[3], *packet], check=True)
        ctx = gl.create_standalone_context(require=330, backend="egl")
        print(ctx.info["GL_VERSION"], ctx.info["GL_RENDERER"])
        program = ctx.program(vertex_shader="""#version 330
            uniform vec2 extent;
            in vec3 pos;
            in vec3 normal;
            in vec2 uv;
            out vec4 attributes;
            void main() {
                gl_Position = vec4((pos.xz / extent * 2.0 - 1.0) * vec2(1, -1), 0, 1);
                attributes = vec4(uv, normal.y, pos.y);
            }
        """, fragment_shader="""#version 330
            in vec4 attributes;
            out vec4 result;
            void main() { result = attributes; }
        """)
        target = ctx.simple_framebuffer((257, 193), components=4, dtype="f4")
        target.use()
        ctx.enable(gl.CULL_FACE)
        for path in paths:
            draw(ctx, program, target, path)
        draw(ctx, program, target, packet[0], (packet[1].read_bytes(), packet[2].read_bytes(),
                                              packet[3].read_text().splitlines()))
        saved = [Path(root) / name for name in ("saved.glb", "v.bin", "i.bin", "points.txt")]
        subprocess.run([sys.argv[3], *saved, "stored"], check=True)
        draw(ctx, program, target, saved[0], (saved[1].read_bytes(), saved[2].read_bytes(),
                                             saved[3].read_text().splitlines()))

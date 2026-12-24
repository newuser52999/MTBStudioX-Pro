"""blender -b -t 2 -P shot.py -- path/to/output, then render the saved shot.blend."""

import csv
import json
import math
import random
import sys
from pathlib import Path

import bpy
from mathutils import Vector

folder = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
course = json.loads((folder / "episode.json").read_text())
with (folder / "trace.csv").open() as f:
    rows = list(csv.DictReader(f))
assert len(rows) == course["length"] + 1 and int(rows[-1]["status"]) == 1
assert all(int(r["tick"]) == i for i, r in enumerate(rows))
bpy.ops.wm.read_factory_settings(use_empty=True)
s = bpy.context.scene
s.render.engine = "CYCLES"
s.cycles.samples = 4
s.cycles.use_denoising = False
s.cycles.max_bounces = 0
s.render.resolution_x = 960
s.render.resolution_y = 540
s.render.resolution_percentage = 100
s.render.fps = 24
s.render.filepath = "//frames/shot_"
s.render.image_settings.file_format = "PNG"
s.render.image_settings.color_mode = "RGB"
s.render.image_settings.compression = 12
s.view_settings.view_transform = "Standard"
s.render.use_persistent_data = True
s.frame_start = 1
s.frame_end = (len(rows) + 4) // 5
s.world = bpy.data.worlds.new("Apricot sky")
s.world.color = (1, 0.57, 0.31)
rng = random.Random(52)
materials = {}


def mat(color, flat=False):
    key = (color, flat)
    if key in materials:
        return materials[key]
    m = bpy.data.materials.new(color)
    m.use_nodes = True
    nodes = m.node_tree.nodes
    nodes.clear()
    link = m.node_tree.links.new
    out = nodes.new("ShaderNodeOutputMaterial")
    lit = nodes.new("ShaderNodeEmission")
    link(lit.outputs[0], out.inputs[0])
    lit.inputs[0].default_value = tuple(
        (int(color[i : i + 2], 16) / 255.0) ** 2.2 for i in (0, 2, 4)
    ) + (1,)
    if not flat:
        geo = nodes.new("ShaderNodeNewGeometry")
        dot = nodes.new("ShaderNodeVectorMath")
        dot.operation = "DOT_PRODUCT"
        dot.inputs[1].default_value = (0.58, -0.33, 0.72)
        link(geo.outputs["Normal"], dot.inputs[0])
        f = nodes.new("ShaderNodeMath")
        f.operation = "MULTIPLY_ADD"
        f.inputs[1].default_value = 0.49
        f.inputs[2].default_value = 0.57
        link(dot.outputs["Value"], f.inputs[0])
        link(f.outputs[0], lit.inputs[1])
    materials[key] = m
    return m


def finish(pos, size, color, bevel=0, flat=False):
    obj = bpy.context.object
    obj.location = pos
    obj.scale = tuple(i * 0.5 for i in size)
    obj.data.materials.append(mat(color, flat))
    if bevel:
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        mod = obj.modifiers.new("Soft edge", "BEVEL")
        mod.width = bevel
        mod.segments = 2
    return obj


def box(pos, size, color, bevel=0, flat=False):
    bpy.ops.mesh.primitive_cube_add(size=2)
    return finish(pos, size, color, bevel, flat)


def ball(pos, size, color, flat=False):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=12)
    return finish(pos, size, color, flat=flat)


def rod(a, b, r, color):
    a, b = Vector(a), Vector(b)
    obj = box((a + b) * 0.5, (r, r, (a - b).length), color, min(0.03, r * 0.25))
    obj.rotation_euler = (b - a).to_track_quat("Z", "Y").to_euler()
    return obj


# A fully modeled rail course with a layered skyline, side fins and signal beacons.
steel = "203047"
mid = "365169"
mint = "72F6E3"
orange = "FF6733"
ivory = "FFF1CF"
box((24, 0, -0.50), (76, 3, 0.86), steel, 0.08)
box((24, 0, -0.06), (76, 2.94, 0.12), "7194A0", 0.025)
for side in [-1, 1]:
    box((24, side * 1.34, 0.012), (76, 0.042, 0.025), mint, flat=True)
    box((24, side * 1.505, -0.14), (76, 0.025, 0.044), mint, flat=True)
for i in range(-6, 33):
    x = i * 2
    box((x, 0, 0.004), (0.022, 2.6, 0.01), mid)
    box((x, -1.51, -0.47), (1.83, 0.06, 0.39), mid, 0.035)
    box((x, -1.55, -0.45), (0.55, 0.025, 0.06), orange, flat=True)
    if i % 3 == 0:
        box((x, 0, -2.5), (0.62, 2, 3.45), steel)
for number, (x, w, h) in enumerate(course["obstacles"], 1):
    center = x + w / 2
    box((center, 0, h / 2), (w, 2.32, h), orange, 0.055)
    box((center, -1.165, h / 2), (w * 0.79, 0.025, h * 0.7), steel, 0.018)
    for i in range(number):
        box(
            (center + (i - (number - 1) * 0.5) * 0.09, -1.185, h / 2),
            (0.047, 0.018, h * 0.34),
            ivory,
            flat=True,
        )
    box((center, 0, h - 0.055), (w * 0.9, 2.34, 0.042), ivory, flat=True)
    box((center, 1.33, 1.2), (0.11, 0.12, 2.4), steel)
    ball((center, 1.33, 2.44), (0.18, 0.18, 0.18), mint, True)
for layer, (y, color, high) in enumerate(
    [(48, "DC9179", 4.0), (28, "AC7170", 3.0), (13, "62546A", 2.0)]
):
    for j in range(23):
        x = -40 + j * 6 + rng.uniform(-1, 1)
        h = rng.uniform(-0.5, high) - y * 0.134
        bpy.ops.mesh.primitive_cone_add(
            vertices=6,
            radius1=rng.uniform(5, 10),
            radius2=rng.uniform(0.1, 2),
            depth=h + 13,
            location=(x, y, (h - 13) / 2),
        )
        bpy.context.object.data.materials.append(mat(color, True))
for j in range(16):
    x = j * 5 - 10
    h = rng.uniform(-1, 1.7)
    box((x, 8, h - 5), (0.9, 1, 10), "47506A")
    box((x, 8, h + 0.4), (0.048, 0.05, 0.84), mid)
    ball((x, 8, h + 0.85), (0.09, 0.09, 0.09), ivory, True)
    box((x, 7.48, h - 0.4), (0.53, 0.03, 0.09), mint, flat=True)
sun = ball((0, 60, 11), (3.7, 1, 3.7), "FFF3BC", True)
# Original two-legged courier drone. A planted foot remains stationary during stance.
root = bpy.data.objects.new("Courier", None)
s.collection.objects.link(root)


def attach(obj):
    obj.parent = root
    return obj


attach(box((0, 0, 0.92), (0.65, 0.55, 0.46), orange, 0.105))
attach(box((0.13, 0, 1.26), (0.67, 0.62, 0.43), ivory, 0.12))
attach(box((0.265, -0.025, 1.265), (0.48, 0.63, 0.236), steel, 0.07))
attach(box((0.34, -0.35, 1.28), (0.14, 0.024, 0.066), mint, 0.01, True))
attach(box((-0.386, 0, 0.96), (0.22, 0.47, 0.31), steel, 0.036))
attach(box((-0.504, 0, 0.96), (0.028, 0.38, 0.135), mint, 0.01, True))
attach(rod((-0.1, 0, 1.4), (-0.22, 0, 1.68), 0.032, steel))
attach(ball((-0.22, 0, 1.68), (0.1, 0.1, 0.1), orange))
shadow = ball((0, 0, 0.016), (0.98, 0.63, 0.012), "385568", True)
legs = []
for side in [-1, 1]:
    legs.append(
        [
            box((0, 0, 0), (0.137, 0.135, 0.44), ivory, 0.035),
            box((0, 0, 0), (0.114, 0.119, 0.44), steel, 0.024),
            ball((0, 0, 0), (0.205, 0.21, 0.205), orange),
            box((0, 0, 0), (0.31, 0.21, 0.14), steel, 0.035),
        ]
    )
bpy.ops.object.camera_add()
cam = bpy.context.object
s.camera = cam
cam.data.type = "ORTHO"
cam.data.ortho_scale = 10.8
cam.data.clip_end = 200


def pose(obj, pos):
    obj.location = pos
    obj.keyframe_insert(data_path="location")


def aim(obj, direction):
    obj.rotation_euler = Vector(direction).to_track_quat("-Z", "Y").to_euler()
    obj.keyframe_insert(data_path="rotation_euler")


manifest = []
for frame in range(1, s.frame_end + 1):
    s.frame_set(frame)
    tick = (frame - 1) * 5
    row = rows[tick]
    x, z = float(row["x"]), float(row["height"])
    ratio = min(1, z / 0.45)
    bob = 0.038 * math.cos(2 * math.pi * x / 1.08) * (1 - ratio)
    pose(root, (x, 0, z + bob))
    pose(shadow, (x, 0, 0.016))
    shadow.scale = (0.49 - 0.13 * ratio, 0.315 - 0.07 * ratio, 0.006)
    shadow.keyframe_insert(data_path="scale")
    for side, (upper, lower, joint, shoe) in zip([-1, 1], legs):
        phase = (x / 2.16 + (0.5 if side == 1 else 0)) % 1
        # 0.4 stride of stance, then a lifted return stroke.
        u = max(0, (phase - 0.4) / 0.6)
        offset = (0.2 - phase) * 2.16 if not u else -0.432 + 0.864 * (3 * u * u - 2 * u * u * u)
        foot = Vector(
            (
                x + offset * (1 - ratio) + side * 0.31 * ratio,
                side * 0.196,
                z + 0.084 + 0.21 * math.sin(math.pi * u) * (1 - ratio) + (0.18 + 0.075 * side) * ratio,
            )
        )
        hip = Vector((x - 0.035, side * 0.196, z + 0.80 + bob))
        vec = foot - hip
        knee = (foot + hip) * 0.5 + Vector((-vec.z, 0, vec.x)).normalized() * math.sqrt(
            max(0, 0.46**2 - vec.length_squared / 4)
        )
        for part, a, b in [(upper, hip, knee), (lower, knee, foot)]:
            pose(part, (a + b) * 0.5)
            part.rotation_euler = (b - a).to_track_quat("Z", "Y").to_euler()
            part.keyframe_insert(data_path="rotation_euler")
        pose(joint, knee)
        pose(shoe, foot + Vector((0.05, 0, 0)))
    target = Vector((x + 1.32, 0, 1.64 + 0.14 * z))
    camera = target + Vector((2.55, -16, 2.15))
    pose(cam, camera)
    aim(cam, target - camera)
    pose(sun, (x - 5.0, 60, -4.65))
    manifest.append(
        {
            "frame": frame,
            "tick": tick,
            "seconds": tick / 120,
            "camera": list(camera),
            "target": list(target),
            "root": list(root.location),
            "clear": int(row["cleared"]),
        }
    )
# Fixed camera depth range in world units, near white. Avoid per-frame normalization.
s.use_nodes = True
tree = s.node_tree
tree.nodes.clear()
layers = tree.nodes.new("CompositorNodeRLayers")
s.view_layers[0].use_pass_z = True
composite = tree.nodes.new("CompositorNodeComposite")
tree.links.new(layers.outputs["Image"], composite.inputs["Image"])
depth = tree.nodes.new("CompositorNodeMapRange")
for i, v in enumerate((14, 50, 1, 0), 1):
    depth.inputs[i].default_value = v
depth.use_clamp = True
tree.links.new(layers.outputs["Depth"], depth.inputs[0])
output = tree.nodes.new("CompositorNodeOutputFile")
output.base_path = "//depth/"
output.format.file_format = "PNG"
output.format.color_mode = "BW"
output.format.color_depth = "16"
output.file_slots[0].path = "depth_"
output.file_slots[0].save_as_render = False
tree.links.new(depth.outputs[0], output.inputs[0])
(folder / "camera.json").write_text(json.dumps(manifest))
s.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(folder / "shot.blend"))

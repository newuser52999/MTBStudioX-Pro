"""Regenerate Trail, the original weighted GLB used in the editor smoke test."""
import json
from math import cos, sin, pi
from pathlib import Path
import struct
import zlib

out = Path(__file__).resolve().parents[1] / "Source/Editor/resources/Trail.glb"
nodes, pivots, primitives, views, accessors = [], [], [], [], []
binary = bytearray()
colors = ["1c2942", "f8ad37", "ecf5ff", "29708c", "38eddc", "f5603f", "ffffff", "e34929"]
parts = [([], []) for _ in colors]


def joint(name, parent, x, y, z=0):
    point = x, y, z
    node = {"name": name}
    if parent is not None:
        nodes[parent].setdefault("children", []).append(len(nodes))
        node["translation"] = [u-v for u, v in zip(point, pivots[parent])]
    nodes.append(node)
    pivots.append(point)


joint("root", None, 0, 0)
joint("pelvis", 0, 0, .92)
joint("spine", 1, 0, 1.14)
joint("chest", 2, 0, 1.404)
joint("neck", 3, 0, 1.51)
joint("head", 4, 0, 1.66)
for side, sign in [("left_", -1), ("right_", 1)]:
    for name, x in zip(("shoulder", "elbow", "wrist", "hand"), (.22, .54, .77, .88)):
        joint(side+name, 3 if name == "shoulder" else len(nodes)-1, sign*x, 1.404)
for side, sign in [("left_", -1), ("right_", 1)]:
    for name, y in zip(("hip", "knee", "ankle", "foot"), (.92, .48, .074, 0)):
        joint(side+name, 1 if name == "hip" else len(nodes)-1, sign*.16, y)


def shell(color, bone, rings, z=0, arm=0, blend=None):
    # Each ring specifies axial position and two radii. Cap centres double
    # as exact floor and hand landmarks for the contact tests.
    vertices, indices = parts[color]
    n = 12
    base = len(vertices)

    def vertex(t, x, depth):
        p = list(pivots[bone])
        if arm:
            p[0], p[1] = arm*t, p[1]-arm*x
        else:
            p[0], p[1] = p[0]+x, t
        p[2] += z+depth
        w = 0 if not blend else round(255*max(0, min(1, (t-blend[1])/blend[2])))
        vertices.append((*p, bone, blend[0] if blend else 0, 0, 0, 255-w, w, 0, 0))

    for r, (t, width, depth) in enumerate(rings):
        for k in range(n):
            angle = 2*pi*k/n
            vertex(t, width*cos(angle), depth*sin(angle))
            if r:
                a = base+(r-1)*n+k
                b = base+(r-1)*n+(k+1)%n
                indices.extend((a, a+n, b, b, a+n, b+n))
    for r in (0, len(rings)-1):
        mid = len(vertices)
        vertex(rings[r][0], 0, 0)
        for k in range(n):
            a, b = base+r*n+k, base+r*n+(k+1)%n
            indices.extend((mid, b, a) if r else (mid, a, b))


# Helmet, tinted visor, seal, flight suit, belt, chest panel and pack.
shell(2, 5, [(1.51,.09,.10),(1.56,.14,.14),(1.70,.155,.155),(1.77,.115,.12),(1.8,.055,.055)])
shell(0, 5, [(1.57,.105,.06),(1.61,.143,.106),(1.70,.143,.106),(1.73,.115,.085)], .079)
shell(4, 5, [(1.64,.108,.046),(1.656,.108,.046)], .144)
shell(0, 4, [(1.422,.09,.088),(1.528,.102,.10)])
shell(0, 1, [(.846,.16,.112),(.95,.215,.13),(1.16,.16,.105),(1.25,.18,.115)], blend=(2,.97,.21))
shell(1, 2, [(1.08,.162,.113),(1.2,.18,.133),(1.36,.24,.14),(1.44,.20,.115),(1.475,.116,.085)], blend=(3,1.16,.24))
shell(3, 1, [(.978,.21,.136),(1.042,.198,.135)])
shell(2, 3, [(1.245,.065,.032),(1.37,.075,.035)], .13)
shell(4, 3, [(1.295,.051,.02),(1.32,.051,.021)], .151)
shell(3, 3, [(1.13,.128,.072),(1.36,.166,.083),(1.42,.148,.068)], -.121)
for i, sign in [(0,-1), (4,1)]:
    shell(1,6+i,[(.16,.081,.081),(.235,.115,.116),(.45,.078,.077),(.555,.063,.061)],arm=sign,blend=(7+i,.48,.1))
    shell(0,7+i,[(.475,.078,.079),(.56,.089,.088),(.725,.066,.066)],arm=sign)
    shell(2,7+i,[(.58,.092,.09),(.72,.074,.074),(.775,.067,.065)],arm=sign,blend=(8+i,.68,.1))
    shell(5,8+i,[(.74,.075,.073),(.79,.073,.071)],arm=sign)
    shell(0,9+i,[(.785,.062,.063),(.88,.074,.064),(.954,.043,.041)],arm=sign)
    shell(3,14+i,[(.468,.087,.09),(.81,.113,.12),(.953,.103,.092)],blend=(15+i,.565,-.12))
    shell(0,15+i,[(.364,.085,.085),(.47,.10,.101),(.54,.082,.086)])
    shell(5,15+i,[(.417,.061,.04),(.504,.064,.04)], .076)
    shell(2,15+i,[(.136,.068,.067),(.34,.091,.097),(.409,.081,.084)])
    shell(1,15+i,[(.179,.079,.082),(.22,.081,.085)])
    shell(0,17+i,[(0,.086,.149),(.052,.095,.159),(.091,.09,.14),(.264,.073,.079)], .049)
    shell(4,17+i,[(.015,.091,.156),(.032,.094,.16)], .049)


# Layered ponytail cards anchored to the helmet and moving with the head.
hair_uv = []
hair, triangles = parts[6]
for layer in range(7):
    root = len(hair)
    angle = layer*pi/7
    for row in range(11):
        t = row/10
        radius = .039+.04*sin(pi*t)
        for u in (0, 1):
            w = (2*u-1)*radius
            x = .041*sin(layer*2.4)*t + w*cos(angle)
            y = 1.705+.051*sin(pi*t)-(.43+.055*cos(layer))*t*t+w*sin(angle)*(1-t)
            z = -.113-.33*t+.035*sin(6*t+layer)*t+w*sin(angle)*t
            hair.append((x, y, z, 5, 0, 0, 0, 255, 0, 0, 0))
            hair_uv.extend((u, t))
        if row:
            a = root+2*row
            triangles.extend((a-2, a-1, a, a-1, a+1, a))


# Shoulder cape with a fixed upper seam and flared hem.
cape, faces = parts[7]
for row in range(13):
    t = row/12
    for col in range(13):
        u = (col-6)/6
        cape.append((u*(.185+.105*t), 1.423-.64*t-.04*t*(1-u*u),
                     -.139-.18*t-.08*sin(pi*t)+.015*cos(3*pi*u),
                     3, 0, 0, 0, 255, 0, 0, 0))
        if col and row:
            k = row*13+col
            faces.extend((k-14, k-13, k, k-14, k, k-1))


def view(data, **extra):
    binary.extend(bytes(-len(binary) % 4))
    views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(data), **extra))
    binary.extend(data)
    return len(views)-1


def accessor(v, count, kind, component, offset=0, **extra):
    accessors.append(dict(bufferView=v, byteOffset=offset, count=count, type=kind,
                          componentType=component, **extra))
    return len(accessors)-1


def floats(values, kind, vertex=False, **extra):
    width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[kind]
    data = struct.pack(f"<{len(values)}f", *values)
    stream = view(data, target=34962) if vertex else view(data)
    return accessor(stream, len(values)//width, kind, 5126, **extra)


# A small embedded RGB atlas. The jacket and sleeves use contrasting
# chevrons, reflective piping and a central zip.
def jacket(u, v):
    y = v-abs(u-64)*.44
    if abs(u-64) < 2:
        return (27, 44, 70)
    if y < 7 or 55 < y < 74 or y > 101:
        return (22, 55, 82)
    if 7 <= y <= 11 or 51 <= y <= 55 or 74 <= y <= 78:
        return (62, 235, 216)
    if 14 < y < 19 or 84 < y < 90:
        return (255, 247, 209)
    return (255, 142 + (u//8 % 2)*14, 36)


def chunk(kind, data):
    return struct.pack(">I", len(data))+kind+data+struct.pack(">I", zlib.crc32(kind+data))


def strands(x, y):
    u = x+3*sin(.05*y)+1.4*sin(.04*x+.08*y)
    sheen = .5+.26*sin(1.46*u)+.24*sin(.38*u+.4)
    opacity = min(1, (64-abs(u-64))/17, (102+25*sheen-y)/22)
    alpha = round(max(0, opacity)*(.22+.76*sheen)*255)
    return round(139+104*sheen), round(37+102*sheen), round(22+41*sheen), alpha


def fabric(x, y):
    # Occlusion, roughness and metallic share RGB.
    return (228+20*(x % 2), 88, 213) if jacket(x, y)[1] > 200 else (225, 195, 12)


def atlas(pixel):
    raw = b"".join(b"\0"+bytes(k for x in range(128) for k in pixel(x, y)) for y in range(128))
    header = struct.pack(">IIBBBBB", 128, 128, 8, 6 if pixel == strands else 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR", header)
            +chunk(b"IDAT", zlib.compress(raw))+chunk(b"IEND", b""))


def morph(verts, target):
    offsets = []
    for x, y, z, bone, *_ in verts:
        dx = dy = dz = 0.
        if target == 0 and bone == 3 and z < -.045:
            dx, dz = x*.36, z*.84
        if target == 1 and bone == 5:
            dx, dz = x*.45, z*.38
        offsets.append((dx, dy, dz))
    columns = list(zip(*offsets))
    changed = [i for i, delta in enumerate(offsets) if any(delta)]
    if target == 1 and changed:
        indices = view(struct.pack(f"<{len(changed)}H", *changed))
        data = view(b"".join(struct.pack("<3f", *offsets[i]) for i in changed))
        sparse = dict(count=len(changed), indices=dict(componentType=5123, bufferView=indices),
                      values=dict(bufferView=data))
        accessors.append(dict(componentType=5126, type="VEC3", count=len(verts), sparse=sparse,
                              min=list(map(min, columns)), max=list(map(max, columns))))
        return dict(POSITION=len(accessors)-1)
    return dict(POSITION=floats([v for offset in offsets for v in offset], "VEC3", vertex=True,
                                min=list(map(min, columns)), max=list(map(max, columns))))


def rotation(degrees, axis):
    q = [0., 0., 0., cos(degrees*pi/360)]
    q[axis] = sin(degrees*pi/360)
    return q


def animation(name, tracks):
    times = [0., .5, 1., 1.5, 2., 2.5, 3.]
    time = floats(times, "SCALAR", min=[0], max=[3])
    channels, samplers = [], []
    for node, path, mode, keys in tracks:
        kind = {"rotation": "VEC4", "weights": "SCALAR", "translation": "VEC3", "scale": "VEC3"}[path]
        if mode == "CUBICSPLINE":
            keys = [[0.]*len(k) + list(k) + [0.]*len(k) for k in keys]
        output = floats([v for k in keys for v in k], kind)
        channels.append(dict(sampler=len(samplers), target=dict(node=node, path=path)))
        samplers.append(dict(input=time, output=output, interpolation=mode))
    return dict(name=name, samplers=samplers, channels=channels)


def clips():
    return [
        animation("Wave", [
            (6, "rotation", "LINEAR", [rotation(a, 2) for a in [0, -52, -62, -55, -62, -52, 0]]),
            (7, "rotation", "LINEAR", [rotation(a, 2) for a in [0, -88, -124, -85, -124, -88, 0]]),
            (5, "rotation", "CUBICSPLINE", [rotation(a, 1) for a in [0, -25, -40, -20, -40, -25, 0]]),
            (count, "weights", "LINEAR", [(0, 0), (.5, 0), (1, .4), (1, .8), (1, .4), (.5, 0), (0, 0)])
        ]),
        animation("Scan", [
            (5, "rotation", "LINEAR", [rotation(a, 1) for a in [0, 45, 60, 0, -60, -45, 0]]),
            (5, "scale", "LINEAR", [(s, 1, s) for s in [1, 1.05, 1.1, 1, 1.1, 1.05, 1]]),
            (5, "translation", "LINEAR", [[0, .15+d, 0] for d in [0, .02, .03, 0, .03, .02, 0]]),
            (count, "weights", "STEP", [(0, 0), (.5, .4), (1, 1), (1, .5), (.5, 1), (0, .5), (0, 0)])
        ])
    ]


# Exercise a reordered skin palette with interleaved normalized byte weights.
count = len(nodes)
matrices = b"".join(struct.pack("<16f", 1,0,0,0, 0,1,0,0, 0,0,1,0, -x,-y,-z,1)
                    for x,y,z in reversed(pivots))
ibm = accessor(view(matrices), count, "MAT4", 5126)
for material, (verts, idx) in enumerate(parts):
    data = b"".join(struct.pack("<3f8B", *v[:3], count-1-v[3] if v[7] else 0,
                                count-1-v[4] if v[8] else 0, *v[5:]) for v in verts)
    stream = view(data, byteStride=20, target=34962)
    columns = list(zip(*verts))[:3]
    position = accessor(stream, len(verts), "VEC3", 5126, min=list(map(min, columns)), max=list(map(max, columns)))
    joints = accessor(stream, len(verts), "VEC4", 5121, 12)
    weights = accessor(stream, len(verts), "VEC4", 5121, 16, normalized=True)
    indices = accessor(view(struct.pack(f"<{len(idx)}H", *idx), target=34963), len(idx), "SCALAR", 5123)
    attributes = dict(POSITION=position, JOINTS_0=joints, WEIGHTS_0=weights)
    if material == 1:
        uv = []
        for x, y, z, bone, *_ in verts:
            if bone in (6, 10):
                uv.extend((.5+z*3, (abs(x)-.15)*2.45))
            else:
                uv.extend((.5+x*2, (1.48-y)*2.5))
        attributes["TEXCOORD_0"] = floats(uv, "VEC2", vertex=True)
    if material == 6:
        attributes["TEXCOORD_0"] = floats(hair_uv, "VEC2", vertex=True)
    primitives.append(dict(attributes=attributes, indices=indices, material=material,
                           targets=[morph(verts, 0), morph(verts, 1)]))
nodes.append(dict(name="Trail", mesh=0, skin=0))
materials = [dict(pbrMetallicRoughness=dict(baseColorFactor=[(x/255)**2.2 for x in bytes.fromhex(c)]+[1],
                                             metallicFactor=0)) for c in colors]
materials[1]["pbrMetallicRoughness"].update(baseColorFactor=[1, 1, 1, 1], baseColorTexture=dict(index=0))
materials[1]["pbrMetallicRoughness"].update(metallicFactor=1, metallicRoughnessTexture=dict(index=1))
materials[1]["occlusionTexture"] = dict(index=1, strength=.7)
materials[2]["pbrMetallicRoughness"].update(metallicFactor=.48, roughnessFactor=.28)
materials[3]["pbrMetallicRoughness"].update(metallicFactor=.32, roughnessFactor=.46)
materials[4]["emissiveFactor"] = [.02, .51, .38]
materials[7].update(name="Trail cape", doubleSided=True, extras=dict(mtbMotion="cloth"))
materials[6].update(name="Copper hair", extras=dict(mtbMotion="hair"), alphaMode="BLEND", doubleSided=True)
materials[6]["pbrMetallicRoughness"].update(baseColorTexture=dict(index=2), roughnessFactor=.47)
images = [view(atlas(fn)) for fn in (jacket, fabric, strands)]
animations = clips()
model = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[count,0])],
             nodes=nodes, meshes=[dict(primitives=primitives, weights=[0, 0],
                                       extras=dict(targetNames=["Backpack", "Helmet"]))],
             materials=materials, images=[dict(bufferView=image, mimeType="image/png") for image in images],
             textures=[dict(source=i, sampler=0) for i in range(len(images))], samplers=[dict(wrapS=33071, wrapT=33071, magFilter=9729)],
             animations=animations,
             skins=[dict(joints=list(reversed(range(count))), skeleton=0, inverseBindMatrices=ibm)],
             buffers=[dict(byteLength=len(binary))], bufferViews=views, accessors=accessors)
text = json.dumps(model, separators=(",", ":")).encode()
text += b" "*(-len(text) % 4)
binary.extend(bytes(-len(binary) % 4))
out.write_bytes(struct.pack("<4sIII4s", b"glTF", 2, 28+len(text)+len(binary), len(text), b"JSON")
                +text+struct.pack("<I4s", len(binary), b"BIN\0")+binary)

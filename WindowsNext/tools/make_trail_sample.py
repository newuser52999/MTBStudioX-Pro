"""Regenerate Trail, the original weighted GLB used in the editor smoke test."""
import json
from math import cos, sin, pi
from pathlib import Path
import struct

out = Path(__file__).resolve().parents[1] / "Source/Editor/resources/Trail.glb"
nodes, pivots, primitives, views, accessors = [], [], [], [], []
binary = bytearray()
colors = ["1c2942", "f8ad37", "ecf5ff", "29708c", "38eddc", "f5603f"]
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


def view(data, **extra):
    binary.extend(bytes(-len(binary) % 4))
    views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(data), **extra))
    binary.extend(data)
    return len(views)-1


def accessor(v, count, kind, component, offset=0, **extra):
    accessors.append(dict(bufferView=v, byteOffset=offset, count=count, type=kind,
                          componentType=component, **extra))
    return len(accessors)-1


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
    primitives.append(dict(attributes=dict(POSITION=position, JOINTS_0=joints, WEIGHTS_0=weights),
                           indices=indices, material=material))
nodes.append(dict(name="Trail", mesh=0, skin=0))
materials = [dict(pbrMetallicRoughness=dict(baseColorFactor=[(x/255)**2.2 for x in bytes.fromhex(c)]+[1],
                                             metallicFactor=0)) for c in colors]
model = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[count,0])],
             nodes=nodes, meshes=[dict(primitives=primitives)], materials=materials,
             skins=[dict(joints=list(reversed(range(count))), skeleton=0, inverseBindMatrices=ibm)],
             buffers=[dict(byteLength=len(binary))], bufferViews=views, accessors=accessors)
text = json.dumps(model, separators=(",", ":")).encode()
text += b" "*(-len(text) % 4)
binary.extend(bytes(-len(binary) % 4))
out.write_bytes(struct.pack("<4sIII4s", b"glTF", 2, 28+len(text)+len(binary), len(text), b"JSON")
                +text+struct.pack("<I4s", len(binary), b"BIN\0")+binary)

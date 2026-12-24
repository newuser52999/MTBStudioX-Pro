"""Self-contained glTF 2.0 export from the same skin and keys as the film."""
import json
import struct
import numpy as np
from explorer import rotations


def local_keys(rig, pose):
    # Recover parent-relative transforms, including IK corrections. Using
    # world rotations as local glTF channels would rotate children twice.
    q = pose[:, :, 3:]
    parents = [joint[1] for joint in rig[1:]]
    inv = q[:, parents]*[-1, -1, -1, 1]
    keys = pose.copy()
    delta = pose[:, 1:, :3]-pose[:, parents, :3]
    keys[:, 1:, :3] = (rotations(inv) @ delta[..., None])[..., 0]
    a, b = inv[..., :3], q[:, 1:, :3]
    s, t = inv[..., 3:], q[:, 1:, 3:]
    keys[:, 1:, 3:6] = a*t+b*s+np.cross(a, b)
    keys[:, 1:, 6:] = s*t-np.sum(a*b, axis=-1, keepdims=True)
    # Keep rotations in consecutive hemispheres for shortest-path playback.
    local = keys[:, :, 3:]
    dots = np.sum(local[1:]*local[:-1], axis=-1)
    local[1:] *= np.cumprod(np.where(dots < 0, -1, 1), axis=0)[..., None]
    return keys


def encode(rig, pose, mesh, name, fps):
    vertices, indices = mesh
    data = bytearray()
    views, accessors = [], []

    def accessor(values, kind, component=5126, bounds=False, target=None):
        dtype = {5126: '<f4', 5125: '<u4', 5123: '<u2'}[component]
        array = np.asarray(values, dtype=dtype)
        view = dict(buffer=0, byteOffset=len(data), byteLength=array.nbytes)
        if target:
            view["target"] = target
        item = dict(bufferView=len(views), componentType=component, count=len(array), type=kind)
        if bounds:
            item.update(min=array.min(axis=0).tolist(), max=array.max(axis=0).tolist())
        data.extend(array.tobytes())
        data.extend(bytes(-len(data) % 4))
        views.append(view)
        accessors.append(item)
        return len(accessors)-1

    joints = np.zeros((len(vertices), 4), dtype=np.uint16)
    joints[:, 0] = vertices[:, 9]
    weights = np.zeros(joints.shape)
    weights[:, 0] = 1
    attrs = dict(POSITION=accessor(vertices[:, :3], "VEC3", bounds=True, target=34962),
                 NORMAL=accessor(vertices[:, 3:6], "VEC3", target=34962),
                 COLOR_0=accessor(vertices[:, 6:9], "VEC3", target=34962),
                 JOINTS_0=accessor(joints, "VEC4", 5123, target=34962),
                 WEIGHTS_0=accessor(weights, "VEC4", target=34962))
    primitive = dict(attributes=attrs, indices=accessor(indices.ravel(), "SCALAR", 5125, target=34963),
                     material=0)
    bind = np.array([joint[2:] for joint in rig])
    matrices = np.tile(np.eye(4), (len(rig), 1, 1))
    matrices[:, 3, :3] = -bind  # serialized column-major
    skin = dict(joints=list(range(len(rig))), skeleton=0,
                inverseBindMatrices=accessor(matrices, "MAT4"))
    nodes, samplers, channels = [], [], []
    times = accessor(np.arange(len(pose))[:, None]/fps, "SCALAR", bounds=True)
    keys = local_keys(rig, pose)
    for i, (joint, parent, *_) in enumerate(rig):
        offset = bind[i].copy()
        if parent >= 0:
            offset -= bind[parent]
            nodes[parent].setdefault("children", []).append(i)
        nodes.append(dict(name=joint, translation=offset.tolist()))
        for path, default, values, kind in (
                ("translation", offset, keys[:, i, :3], "VEC3"),
                ("rotation", [0, 0, 0, 1], keys[:, i, 3:], "VEC4")):
            if np.max(abs(values-default)) < 1e-7:
                continue
            channels.append(dict(sampler=len(samplers), target=dict(node=i, path=path)))
            samplers.append(dict(input=times, output=accessor(values, kind), interpolation="LINEAR"))
    nodes.append(dict(name=name, mesh=0, skin=0))
    doc = dict(asset=dict(version="2.0", generator="MTBStudioX Pro"),
               buffers=[dict(byteLength=len(data))], bufferViews=views, accessors=accessors,
               nodes=nodes, skins=[skin], meshes=[dict(primitives=[primitive])],
               materials=[dict(pbrMetallicRoughness=dict(metallicFactor=.15, roughnessFactor=.45))],
               animations=[dict(name=name, samplers=samplers, channels=channels)],
               scene=0, scenes=[dict(nodes=[0, len(rig)])])
    header = json.dumps(doc, separators=(',', ':'), allow_nan=False).encode()
    header += b' ' * (-len(header) % 4)
    return (struct.pack('<4sIII4s', b'glTF', 2, 28+len(header)+len(data), len(header), b'JSON')
            + header + struct.pack('<I4s', len(data), b'BIN\0') + data)

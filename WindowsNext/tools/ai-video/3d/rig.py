# Skeleton and skin weights for the generated warrior (JAX), and posing.
# rig.py <mesh.glb> <front_rgba.png> <out_rig.npz> <check.png>
# Mesh axes (TripoSR): x = depth (+x toward the viewer of the front art),
# y = lateral (+y = image right = the character's left), z = up.
import sys
import numpy as np, trimesh, cv2
import jax, jax.numpy as jnp

# Joint marks on the front art (pixels in the cut-out), character's right = image left.
MARKS = {
 'pelvis': (395, 610), 'spine': (395, 470), 'chest': (395, 360), 'neck': (390, 255), 'head': (385, 170), 'head_top': (385, 80),
 'r_shoulder': (262, 335), 'r_elbow': (195, 480), 'r_wrist': (155, 355), 'r_hand': (150, 305),
 'l_shoulder': (530, 345), 'l_elbow': (580, 500), 'l_wrist': (585, 640), 'l_hand': (560, 720),
 'r_hip': (322, 650), 'r_knee': (300, 950), 'r_ankle': (280, 1170), 'r_toe': (205, 1235),
 'l_hip': (468, 650), 'l_knee': (490, 950), 'l_ankle': (522, 1180), 'l_toe': (548, 1245),
}
# Bones: (name, parent joint, child joint, parent bone)
BONES = [
 ('pelvis', 'pelvis', 'spine', None), ('spine', 'spine', 'chest', 'pelvis'), ('chest', 'chest', 'neck', 'spine'),
 ('neck', 'neck', 'head', 'chest'), ('head', 'head', 'head_top', 'neck'),
 ('r_upper_arm', 'r_shoulder', 'r_elbow', 'chest'), ('r_forearm', 'r_elbow', 'r_wrist', 'r_upper_arm'), ('r_hand', 'r_wrist', 'r_hand', 'r_forearm'),
 ('l_upper_arm', 'l_shoulder', 'l_elbow', 'chest'), ('l_forearm', 'l_elbow', 'l_wrist', 'l_upper_arm'), ('l_hand', 'l_wrist', 'l_hand', 'l_forearm'),
 ('r_thigh', 'r_hip', 'r_knee', 'pelvis'), ('r_shin', 'r_knee', 'r_ankle', 'r_thigh'), ('r_foot', 'r_ankle', 'r_toe', 'r_shin'),
 ('l_thigh', 'l_hip', 'l_knee', 'pelvis'), ('l_shin', 'l_knee', 'l_ankle', 'l_thigh'), ('l_foot', 'l_ankle', 'l_toe', 'l_shin'),
]
NAMES = [b[0] for b in BONES]

def build(mesh_p, front_p):
    mesh = trimesh.load(mesh_p, force='mesh')
    V = np.asarray(mesh.vertices, np.float64)
    im = cv2.imread(front_p, cv2.IMREAD_UNCHANGED); mask = im[:, :, 3] > 127
    ys, xs = np.nonzero(mask)
    # Front view: image x <- y, image y <- -z. Scale by height, centre by box.
    s = (ys.max() - ys.min()) / (V[:, 2].max() - V[:, 2].min())
    tx = (xs.min() + xs.max()) / 2 - s * (V[:, 1].min() + V[:, 1].max()) / 2
    ty = (ys.min() + ys.max()) / 2 - s * (-(V[:, 2].min() + V[:, 2].max()) / 2)
    J = {}
    for k, (px, py) in MARKS.items():
        y = (px - tx) / s; z = -(py - ty) / s
        near = np.hypot(V[:, 1] - y, V[:, 2] - z) < 0.025
        if near.sum() < 5: near = np.argsort(np.hypot(V[:, 1] - y, V[:, 2] - z))[:40]
        d = V[near, 0]
        x = d.max() - 0.15 * (d.max() - d.min()) if k.endswith('toe') else (d.min() + d.max()) / 2
        J[k] = np.array([x, y, z])
    return mesh, V, J

def weights(V, J):
    Vj = jnp.asarray(V)
    segs = [(J[a], J[b]) for _, a, b, _ in BONES]
    A = jnp.asarray(np.array([s[0] for s in segs])); B = jnp.asarray(np.array([s[1] for s in segs]))
    ab = B - A
    t = jnp.clip(jnp.einsum('vbk,bk->vb', Vj[:, None, :] - A[None], ab) / jnp.sum(ab * ab, 1), 0, 1)
    closest = A[None] + t[..., None] * ab[None]
    d = jnp.linalg.norm(Vj[:, None, :] - closest, axis=-1)
    # Keep the sides apart: below the crotch a vertex may only use its own leg;
    # arms only take vertices on their own side of the chest.
    crotch = min(J['r_hip'][2], J['l_hip'][2]) - 0.02
    mid = J['pelvis'][1]
    side = jnp.where(Vj[:, 1] > mid, 1.0, -1.0)   # +1: character's left
    allow = np.ones((len(V), len(BONES)), bool)
    low = np.asarray(Vj[:, 2] < crotch); sd = np.asarray(side)
    for b, name in enumerate(NAMES):
        if name.startswith('l_') and ('thigh' in name or 'shin' in name or 'foot' in name): allow[low & (sd < 0), b] = False
        if name.startswith('r_') and ('thigh' in name or 'shin' in name or 'foot' in name): allow[low & (sd > 0), b] = False
        if name.startswith('l_') and ('arm' in name or 'hand' in name): allow[sd < 0, b] = False
        if name.startswith('r_') and ('arm' in name or 'hand' in name): allow[sd > 0, b] = False
    # Bones are capsules (thickness in mesh units, height 1.0): distance is
    # measured from the capsule surface, so the wide kilt and torso belong to
    # the body bones rather than the thin leg bones beside them.
    radius = {'pelvis': .16, 'spine': .15, 'chest': .15, 'neck': .06, 'head': .07,
              'upper_arm': .05, 'forearm': .045, 'hand': .04, 'thigh': .055, 'shin': .05, 'foot': .05}
    r = jnp.asarray([next(v for k, v in radius.items() if n.endswith(k)) for n in NAMES])
    tau = 0.012
    logits = jnp.where(jnp.asarray(allow), -jnp.maximum(d - r[None, :], 0.0) / tau - d / 0.2, -1e9)
    W = jax.nn.softmax(logits, axis=1)
    # Keep the two strongest bones per vertex (cleaner joints), renormalise.
    top = jnp.argsort(-W, axis=1)[:, :2]
    keep = jnp.zeros_like(W).at[jnp.arange(W.shape[0])[:, None], top].set(1.0)
    W = W * keep; W = W / W.sum(1, keepdims=True)
    return np.asarray(W), np.asarray(d.min(1))

def axis_angle(axis, deg):
    axis = jnp.asarray(axis, jnp.float32); axis = axis / jnp.linalg.norm(axis); a = jnp.radians(deg)
    K = jnp.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
    return jnp.eye(3) + jnp.sin(a) * K + (1 - jnp.cos(a)) * K @ K

def pose(V, J, W, rots, root_offset=(0, 0, 0)):
    """rots: {bone: 3x3 rotation about the bone's parent joint, in the parent's posed frame}.
    Returns posed vertices and posed joints (linear blend skinning)."""
    G = {}; P = {}
    for name, a, b, parent in BONES:
        R = rots.get(name, jnp.eye(3))
        if parent is None:
            Rg = R; head = jnp.asarray(J[a]) + jnp.asarray(root_offset)
        else:
            Rp, hp = G[parent]; pa = [x for x in BONES if x[0] == parent][0][1]
            head = hp + Rp @ (jnp.asarray(J[a]) - jnp.asarray(J[pa]))
            Rg = Rp @ R
        G[name] = (Rg, head); P[a] = head
        P[b] = head + Rg @ (jnp.asarray(J[b]) - jnp.asarray(J[a]))
    Vj = jnp.asarray(V); out = jnp.zeros_like(Vj)
    for i, (name, a, _, _) in enumerate(BONES):
        Rg, head = G[name]
        out = out + W[:, i:i + 1] * ((Vj - jnp.asarray(J[a])) @ Rg.T + head)
    return np.asarray(out), {k: np.asarray(v) for k, v in P.items()}

if __name__ == '__main__':
    mesh_p, front_p, out_p, check_p = sys.argv[1:5]
    mesh, V, J = build(mesh_p, front_p)
    W, dmin = weights(V, J)
    np.savez(out_p, V=V, F=np.asarray(mesh.faces), C=np.asarray(mesh.visual.vertex_colors), W=W,
             J=np.array([J[k] for k in MARKS]), J_names=np.array(list(MARKS)))
    # Check image: front art with the joints, and the mesh coloured by strongest bone.
    im = cv2.imread(front_p);
    for k, (px, py) in MARKS.items(): cv2.circle(im, (px, py), 7, (0, 255, 255), -1)
    for _, a, b, _ in BONES: cv2.line(im, MARKS[a], MARKS[b], (0, 255, 0), 3)
    cv2.imwrite(check_p, cv2.resize(im, None, fx=.5, fy=.5))
    print('joints', len(J), 'bones', len(BONES), 'vertices', len(V), 'max weight', float(W.max()), 'far vertices (>6 cm from any bone)', int((dmin > 0.06 * 1).sum()))

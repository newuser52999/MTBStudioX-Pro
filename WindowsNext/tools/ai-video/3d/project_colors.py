# Re-colour a TripoSR mesh from the artist's front and back views (JAX).
# Usage: project_colors.py <in.glb> <front_rgba.png> <back_rgba.png> <back_nodata.png> <out.glb> <report.txt>
#
# 1. Fit: orthographic view of the mesh (front = looking along -x from +x;
#    image right = +y; back = from -x, image right = -y). Scale and offset per
#    view are fitted with gradient descent so the projected vertices cover the
#    artist's silhouette (two-sided chamfer on outline points).
# 2. Visibility: per image cell, the nearest depth among vertices (segment_max);
#    a vertex is seen when it is within a small band of that depth and faces
#    the camera.
# 3. Colour: bilinear sample, blended by facing weight with the generator's own
#    colour as a floor (sides keep the generated colour).
import sys
import numpy as np, trimesh, cv2
import jax, jax.numpy as jnp
from jax.scipy.ndimage import map_coordinates

src, front_p, back_p, nodata_p, out_p, rep_p = sys.argv[1:7]
mesh = trimesh.load(src, force='mesh')
V = jnp.asarray(mesh.vertices, jnp.float32)
N = jnp.asarray(mesh.vertex_normals, jnp.float32)
C0 = jnp.asarray(np.asarray(mesh.visual.vertex_colors)[:, :3], jnp.float32) / 255.0
report = []

def load(p):
    im = cv2.imread(p, cv2.IMREAD_UNCHANGED)
    rgb = cv2.cvtColor(im[:, :, :3], cv2.COLOR_BGR2RGB).astype(np.float32) / 255.0
    return rgb, (im[:, :, 3] > 127)

def outline(mask, n=1500):
    cs, _ = cv2.findContours(mask.astype(np.uint8), cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)
    pts = np.concatenate([c[:, 0, :] for c in cs]).astype(np.float32)  # (x, y) pixels
    return pts[np.linspace(0, len(pts) - 1, min(n, len(pts))).astype(int)]

def mesh_outline(uv, res=200):
    # Silhouette of projected vertices on a grid, then its outline points (in uv units).
    lo, hi = uv.min(0), uv.max(0)
    g = ((uv - lo) / (hi - lo).max() * (res - 1)).astype(int)
    img = np.zeros((res, res), np.uint8); img[g[:, 1], g[:, 0]] = 1
    img = cv2.morphologyEx(img, cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
    cs, _ = cv2.findContours(img, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)
    pts = np.concatenate([c[:, 0, :] for c in cs]).astype(np.float32)
    pts = pts[np.linspace(0, len(pts) - 1, min(1500, len(pts))).astype(int)]
    return pts / (res - 1) * (hi - lo).max() + lo

def uv_of(view):
    # Screen coordinates in mesh units: right, down.
    if view == 'front':
        return jnp.stack([V[:, 1], -V[:, 2]], 1), V[:, 0], N[:, 0]
    return jnp.stack([-V[:, 1], -V[:, 2]], 1), -V[:, 0], -N[:, 0]

def fit(view, mask):
    uv, _, _ = uv_of(view)
    muv = jnp.asarray(mesh_outline(np.asarray(uv)))
    target = jnp.asarray(outline(mask))
    ys, xs = np.nonzero(mask)
    # Start from the bounding boxes (height match, centre match).
    s0 = (ys.max() - ys.min()) / float(uv[:, 1].max() - uv[:, 1].min())
    c_img = np.array([(xs.min() + xs.max()) / 2, (ys.min() + ys.max()) / 2], np.float32)
    c_uv = np.array([(uv[:, 0].max() + uv[:, 0].min()) / 2, (uv[:, 1].max() + uv[:, 1].min()) / 2])
    params = {'log_s': jnp.log(jnp.float32(s0)), 'sx': jnp.float32(1.0), 't': jnp.asarray(c_img - s0 * c_uv, jnp.float32)}

    def loss(p):
        s = jnp.exp(p['log_s'])
        q = jnp.stack([muv[:, 0] * s * p['sx'], muv[:, 1] * s], 1) + p['t']
        d = jnp.sum((q[:, None, :] - target[None, :, :]) ** 2, -1)
        return jnp.mean(jnp.sqrt(d.min(1) + 1e-6)) + jnp.mean(jnp.sqrt(d.min(0) + 1e-6))

    g = jax.jit(jax.value_and_grad(loss))
    first, _ = g(params)
    lr = {'log_s': 1e-3, 'sx': 1e-3, 't': 0.5}
    for _ in range(300):
        v, gr = g(params)
        params = {k: params[k] - lr[k] * gr[k] for k in params}
    v, _ = g(params)
    report.append(f'{view}: outline distance {float(first):.1f} px -> {float(v):.1f} px after fitting')
    return params

def shade(view, rgb, mask, nodata, params):
    uv, depth, facing = uv_of(view)
    s = jnp.exp(params['log_s'])
    px = jnp.stack([uv[:, 0] * s * params['sx'], uv[:, 1] * s], 1) + params['t']
    h, w = mask.shape
    # Visibility by depth per 6-px cell.
    cell = 6
    cx = jnp.clip((px[:, 0] / cell).astype(jnp.int32), 0, w // cell)
    cy = jnp.clip((px[:, 1] / cell).astype(jnp.int32), 0, h // cell)
    key = cy * (w // cell + 1) + cx
    front = jax.ops.segment_max(depth, key, num_segments=int((h // cell + 1) * (w // cell + 1)))
    extent = float(V[:, 0].max() - V[:, 0].min())
    seen = (depth >= front[key] - 0.03 * extent) & (facing > 0.05)
    inside = (px[:, 0] >= 0) & (px[:, 0] < w - 1) & (px[:, 1] >= 0) & (px[:, 1] < h - 1)
    ok = jnp.asarray(mask & ~nodata, jnp.float32)
    valid = map_coordinates(ok, [px[:, 1], px[:, 0]], order=1, mode='constant') > 0.99
    col = jnp.stack([map_coordinates(jnp.asarray(rgb[:, :, k]), [px[:, 1], px[:, 0]], order=1, mode='nearest') for k in range(3)], 1)
    weight = jnp.where(seen & inside & valid, jnp.clip(facing, 0, 1) ** 0.7, 0.0)
    report.append(f'{view}: {int((weight > 0).sum())} of {V.shape[0]} vertices coloured from the art')
    return col, weight

f_rgb, f_mask = load(front_p)
b_rgb, b_mask = load(back_p)
nod = cv2.imread(nodata_p, cv2.IMREAD_GRAYSCALE) > 127
pf = fit('front', f_mask)
pb = fit('back', b_mask)
cf, wf = shade('front', f_rgb, f_mask, np.zeros_like(f_mask), pf)
cb, wb = shade('back', b_rgb, b_mask, nod, pb)
w0 = 0.15
col = (cf * wf[:, None] + cb * wb[:, None] + C0 * w0) / (wf + wb + w0)[:, None]
rgba = np.concatenate([np.asarray(col) * 255, np.full((len(col), 1), 255)], 1).clip(0, 255).astype(np.uint8)
mesh.visual.vertex_colors = rgba
mesh.export(out_p)
untouched = int(((wf + wb) == 0).sum())
report.append(f'sides and hidden parts kept the generated colour: {untouched} vertices')
open(rep_p, 'w').write('\n'.join(report) + '\n')
print('\n'.join(report))

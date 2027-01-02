# Textured orthographic preview of a GLB scene: preview_textured.py <in.glb> <out.png> [up_axis]
# Three views: face on, edge on, three-quarter. Simple z-buffer rasteriser (NumPy).
import sys
import numpy as np, trimesh
from PIL import Image

scene = trimesh.load(sys.argv[1], force='scene')
parts = []
for name, geom in scene.geometry.items():
    g = geom.copy(); g.apply_transform(scene.graph.get(name)[0] if name in scene.graph.nodes else np.eye(4))
    tex = np.asarray(g.visual.material.baseColorTexture.convert('RGBA')) if hasattr(g.visual, 'material') and g.visual.material.baseColorTexture is not None else None
    parts.append((g, tex))
lo = np.min([g.bounds[0] for g, _ in parts], 0); hi = np.max([g.bounds[1] for g, _ in parts], 0)
centre = (lo + hi) / 2; size = (hi - lo).max()
S = 600
tiles = []
for yaw in (0, 90, 35):
    a = np.radians(yaw); R = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
    img = np.full((S, S, 3), 70, np.uint8); zb = np.full((S, S), -np.inf)
    for g, tex in parts:
        p = (g.vertices - centre) @ R.T
        sx = (p[:, 0] / size * 0.9 + 0.5) * S; sy = (0.5 - p[:, 1] / size * 0.9) * S; z = p[:, 2]
        uv = g.visual.uv if tex is not None else None
        n = np.cross(p[g.faces[:, 1]] - p[g.faces[:, 0]], p[g.faces[:, 2]] - p[g.faces[:, 0]])
        shade = 0.45 + 0.55 * np.abs(n[:, 2]) / (np.linalg.norm(n, axis=1) + 1e-12)
        for fi, f in enumerate(g.faces):
            xs, ys = sx[f], sy[f]
            x0, x1 = int(max(0, np.floor(xs.min()))), int(min(S - 1, np.ceil(xs.max())))
            y0, y1 = int(max(0, np.floor(ys.min()))), int(min(S - 1, np.ceil(ys.max())))
            if x1 < x0 or y1 < y0: continue
            X, Y = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
            d = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
            if abs(d) < 1e-9: continue
            w0 = ((ys[1] - ys[2]) * (X - xs[2]) + (xs[2] - xs[1]) * (Y - ys[2])) / d
            w1 = ((ys[2] - ys[0]) * (X - xs[2]) + (xs[0] - xs[2]) * (Y - ys[2])) / d
            w2 = 1 - w0 - w1
            inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
            if not inside.any(): continue
            zz = w0 * z[f[0]] + w1 * z[f[1]] + w2 * z[f[2]]
            iy, ix = (Y[inside] - .5).astype(int), (X[inside] - .5).astype(int)
            front = zz[inside] > zb[iy, ix]
            if tex is not None:
                u = w0 * uv[f[0], 0] + w1 * uv[f[1], 0] + w2 * uv[f[2], 0]
                v = w0 * uv[f[0], 1] + w1 * uv[f[1], 1] + w2 * uv[f[2], 1]
                tu = (np.mod(u[inside], 1.0) * (tex.shape[1] - 1)).astype(int); tv = ((1 - np.mod(v[inside], 1.0)) * (tex.shape[0] - 1)).astype(int)
                c = tex[tv, tu]; keep = front & (c[:, 3] > 127); col = c[:, :3]
            else:
                keep = front; col = np.full((inside.sum(), 3), 180)
            img[iy[keep], ix[keep]] = (col[keep] * shade[fi]).astype(np.uint8)
            zb[iy[keep], ix[keep]] = zz[inside][keep]
    tiles.append(img)
Image.fromarray(np.concatenate(tiles, 1)).save(sys.argv[2])

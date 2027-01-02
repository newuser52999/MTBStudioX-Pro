# Flat-shaded vertex-colour previews of a mesh: preview.py <in.glb> <out.png>
# Views: front (+x toward camera), side, back. Up axis = +z (TripoSR output).
import sys
import numpy as np, trimesh
from PIL import Image, ImageDraw

mesh = trimesh.load(sys.argv[1], force='mesh')
v = np.asarray(mesh.vertices); f = np.asarray(mesh.faces)
col = np.asarray(mesh.visual.vertex_colors)[:, :3].astype(float) if mesh.visual.kind == 'vertex' else np.full((len(v), 3), 180.0)
S = 700
tiles = []
for name, rot in (('front', 0), ('side', 90), ('back', 180)):
    a = np.radians(rot)
    # Camera looks along -x (from +x); rotate the model about z.
    R = np.array([[np.cos(a), -np.sin(a), 0], [np.sin(a), np.cos(a), 0], [0, 0, 1]])
    p = v @ R.T
    depth = p[:, 0]
    sx = (p[:, 1] * 0.9 + 0.5) * S
    sy = (0.5 - p[:, 2] * 0.9) * S
    tri = f
    n = np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]])
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    light = np.clip(0.35 + 0.65 * np.abs(n @ np.array([0.8, 0.3, 0.5]) / np.linalg.norm([0.8, 0.3, 0.5])), 0, 1)
    order = np.argsort(depth[tri].mean(1))
    img = Image.new('RGB', (S, S), (60, 60, 66)); d = ImageDraw.Draw(img)
    for i in order:
        c = col[tri[i]].mean(0) * light[i]
        d.polygon([(sx[j], sy[j]) for j in tri[i]], fill=tuple(int(x) for x in c))
    d.text((10, 10), name, fill=(255, 255, 255))
    tiles.append(img)
out = Image.new('RGB', (S * 3, S))
for k, t in enumerate(tiles): out.paste(t, (k * S, 0))
out.save(sys.argv[2])

# pose_test.py <rig.npz> <out.png>: rest pose and a test pose, coloured and by strongest bone.
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw
import rig
from rig import axis_angle, pose, NAMES

d = np.load(sys.argv[1])
V, F, C, W = d['V'], d['F'], d['C'][:, :3].astype(float), d['W']
J = {k: v for k, v in zip(d['J_names'], d['J'])}

def render(Vp, colours, yaw, S=560):
    a = np.radians(yaw); R = np.array([[np.cos(a), -np.sin(a), 0], [np.sin(a), np.cos(a), 0], [0, 0, 1]])
    p = Vp @ R.T
    c0 = np.array([0, 0, (V[:, 2].max() + V[:, 2].min()) / 2])
    sx = ((p[:, 1] - c0[1]) * 0.85 + 0.5) * S; sy = (0.5 - (p[:, 2] - c0[2]) * 0.85) * S
    n = np.cross(p[F[:, 1]] - p[F[:, 0]], p[F[:, 2]] - p[F[:, 0]]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    L = np.array([0.8, 0.3, 0.5]); L /= np.linalg.norm(L)
    light = np.clip(0.35 + 0.65 * np.abs(n @ L), 0, 1)
    img = Image.new('RGB', (S, S), (60, 60, 66)); dr = ImageDraw.Draw(img)
    for i in np.argsort(p[F, 0].mean(1)):
        col = colours[F[i]].mean(0) * light[i]
        dr.polygon([(sx[j], sy[j]) for j in F[i]], fill=tuple(int(x) for x in col))
    return img

rng = np.random.default_rng(3)
palette = rng.integers(60, 255, (len(NAMES), 3)).astype(float)
bone_col = palette[np.argmax(W, 1)]
test = {
 'r_upper_arm': axis_angle((1, 0, 0), 20),     # upper arm to vertical
 'r_forearm': axis_angle((1, 0, 0), 142),      # forearm swung outward and down
 'r_thigh': axis_angle((0, 1, 0), -25), 'r_shin': axis_angle((0, 1, 0), 45),
 'l_thigh': axis_angle((0, 1, 0), -25), 'l_shin': axis_angle((0, 1, 0), 45),
}
Vt, Pt = pose(V, J, W, test); Vt = np.array(Vt)
feet = np.argmax(W, 1); foot = np.isin(feet, [NAMES.index('r_foot'), NAMES.index('l_foot')])
drop = V[foot, 2].min() - Vt[foot, 2].min()
Vt[:, 2] += drop  # keep the feet on the floor
tiles = [render(V, C, 0), render(V, bone_col, 0), render(Vt, C, 0), render(Vt, C, 90), render(Vt, bone_col, 90)]
out = Image.new('RGB', (560 * len(tiles), 560))
for k, t in enumerate(tiles): out.paste(t, (560 * k, 0))
out.save(sys.argv[2])
print('test pose lowest point', round(float(Vt[:, 2].min()), 4), 'rest lowest', round(float(V[:, 2].min()), 4))

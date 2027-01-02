# Test clip for video_to_sprites.py: Brannoch (vertex colours) posing over magenta.
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw
from rig import axis_angle, pose, NAMES
d = np.load(os.environ.get('MTB_RIG', 'warrior-rig.npz')); V, F, C, W = d['V'], d['F'], d['C'][:, :3].astype(float), d['W']
J = {k: v for k, v in zip(d['J_names'], d['J'])}
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
foot = np.isin(np.argmax(W, 1), [NAMES.index('r_foot'), NAMES.index('l_foot')])
S = 720
for k in range(24):
    t = 0.5 - 0.5 * np.cos(np.pi * k / 23)
    rots = {'r_upper_arm': axis_angle((1, 0, 0), 20 * t), 'r_forearm': axis_angle((1, 0, 0), 142 * t),
            'r_thigh': axis_angle((0, 1, 0), -25 * t), 'r_shin': axis_angle((0, 1, 0), 45 * t),
            'l_thigh': axis_angle((0, 1, 0), -25 * t), 'l_shin': axis_angle((0, 1, 0), 45 * t)}
    Vt = np.array(pose(V, J, W, rots)[0]); Vt[:, 2] += V[foot, 2].min() - Vt[foot, 2].min()
    sx = (Vt[:, 1] * 0.8 + 0.5) * S; sy = (0.5 - Vt[:, 2] * 0.8) * S
    n = np.cross(Vt[F[:, 1]] - Vt[F[:, 0]], Vt[F[:, 2]] - Vt[F[:, 0]]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    light = np.clip(0.35 + 0.65 * np.abs(n @ np.array([0.8, 0.3, 0.5]) / np.linalg.norm([0.8, 0.3, 0.5])), 0, 1)
    img = Image.new('RGB', (S, S), (255, 0, 255)); dr = ImageDraw.Draw(img)
    for i in np.argsort(Vt[F, 0].mean(1)):
        dr.polygon([(sx[j], sy[j]) for j in F[i]], fill=tuple(int(x) for x in C[F[i]].mean(0) * light[i]))
    img.save(f'{out}/f{k:03d}.png')

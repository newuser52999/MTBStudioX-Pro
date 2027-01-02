# Axe prop from the artist's side view: usage build_axe.py <sheet.jpg> <out.glb> <report.txt> <check.png>
# The side view shows the whole axe. Steps:
#  1. Straighten: resample the crop with JAX so the haft runs along +x.
#  2. Blade: GrabCut silhouette of the head, extruded to a blade with the
#     painted blade on both faces (planar UVs from the straightened image).
#  3. Haft: a cylinder, its texture taken from the haft strip where the hand
#     does not cover it (butt end), repeated along the length.
# Units: metres; the haft points along +y (up) with the butt at y = 0, the
# blade's edge towards +x. Length is set from the warrior's height in the sheet.
import sys
import numpy as np, cv2, trimesh
import jax.numpy as jnp
from jax.scipy.ndimage import map_coordinates
from PIL import Image
from shapely.geometry import Polygon

sheet, out_glb, rep_p, check_p = sys.argv[1:5]
src = cv2.cvtColor(cv2.imread(sheet), cv2.COLOR_BGR2RGB).astype(np.float32) / 255.0
ox, oy = 990, 590                      # side-view crop origin in the sheet
butt = np.array([20.0, 35.0]) + (ox, oy)
neck = np.array([455.0, 295.0]) + (ox, oy)   # where the haft enters the head
tip = np.array([745.0, 445.0]) + (ox, oy)    # end of the blade sweep (for length)
d = (neck - butt) / np.linalg.norm(neck - butt); nrm = np.array([-d[1], d[0]])
# Straightened frame: u along the haft from the butt, v across (+v = blade side).
L = int(np.linalg.norm(tip - butt)) + 40; W = 420
u = np.arange(-20, L); v = np.arange(-W // 2, W // 2)
U, Vv = np.meshgrid(u, v)
X = butt[0] + U * d[0] + Vv * nrm[0]; Y = butt[1] + U * d[1] + Vv * nrm[1]
straight = np.stack([np.asarray(map_coordinates(jnp.asarray(src[:, :, k]), [jnp.asarray(Y), jnp.asarray(X)], order=1, mode='nearest')) for k in range(3)], -1)
img8 = (straight * 255).astype(np.uint8)
rows, cols = img8.shape[:2]
v0 = W // 2; u_neck = int(np.dot(neck - butt, d)) + 20

# Haft width and colour strip at the butt end (no hand there).
strip = img8[v0 - 30:v0 + 30, 40:180]
dark = (cv2.cvtColor(strip, cv2.COLOR_RGB2HSV)[:, :, 2] < 150).mean(1)
half = int(max(6, (dark > 0.5).sum() / 2))
haft_tex = img8[v0 - half:v0 + half, 60:220]

# Blade: outline traced by hand on the straightened image (GrabCut cannot
# tell the grey steel from the grey wall). Points are (u + 20, v + W/2).
traced = np.array([(600,196),(640,186),(650,178),(628,162),(607,148),(632,158),(655,170),(660,150),(660,112),
  (690,130),(700,150),(705,175),(712,192),(730,193),(740,188),(760,198),(790,210),(830,205),(853,190),
  (845,205),(830,225),(810,245),(780,262),(740,285),(700,298),(680,300),(675,292),(670,302),(640,305),
  (600,300),(560,290),(545,280),(570,275),(590,262),(625,258),(637,245),(625,235),(610,222),(598,215)],np.float32)
blade = np.zeros(img8.shape[:2], np.uint8); cv2.fillPoly(blade, [traced.astype(np.int32)], 255)
cnt = traced

# Scale: the warrior stands about 1290 px tall in the side view; make him 1.9 m.
m_per_px = 1.9 / 1290.0
poly = Polygon([((p[0] - 20) * m_per_px, (p[1] - v0) * m_per_px) for p in cnt]).buffer(0)
thick = 0.012
bl = trimesh.creation.extrude_polygon(poly, thick)
bl.apply_translation((0, 0, -thick / 2))
# Planar UVs from the straightened image (both faces show the painted side).
pu = bl.vertices[:, 0] / m_per_px + 20; pv = bl.vertices[:, 1] / m_per_px + v0
uv = np.stack([pu / cols, 1 - pv / rows], 1)
rgba = np.dstack([img8, np.where(blade > 0, 255, 0).astype(np.uint8)])
bl.visual = trimesh.visual.TextureVisuals(uv=uv, image=Image.fromarray(rgba))

# Haft: cylinder along +x (the straightened u axis) from the butt cap into the
# blade socket. Texture: the haft's own strip end to end (butt cap, wrap,
# riveted collar); the stretch under the bracer and hand (cols 235-375) is
# filled with wrap from cols 95-235.
u_end = 640                                    # inside the blade socket
strip_full = img8[v0 - half:v0 + half, 20:u_end].copy()
c0, c1 = 235 - 20, 375 - 20
fill = img8[v0 - half:v0 + half, 95:235]
strip_full[:, c0:c1] = np.tile(fill, (1, (c1 - c0) // fill.shape[1] + 1, 1))[:, :c1 - c0]
r = half * m_per_px
length = (u_end - 20) * m_per_px
hf = trimesh.creation.cylinder(radius=r, height=length, sections=24)
hf.apply_transform(trimesh.transformations.rotation_matrix(np.pi / 2, (0, 1, 0)))
hf.apply_translation((length / 2, 0, 0))
ang = np.arctan2(hf.vertices[:, 2], hf.vertices[:, 1])
huv = np.stack([hf.vertices[:, 0] / length, (ang + np.pi) / (2 * np.pi)], 1)
hf.visual = trimesh.visual.TextureVisuals(uv=huv, image=Image.fromarray(np.ascontiguousarray(strip_full)))

# Orientation for the game: haft up (+y), butt at the origin, blade edge toward +x.
R = trimesh.transformations.rotation_matrix(np.pi / 2, (0, 0, 1))
for part in (bl, hf): part.apply_transform(R); part.apply_transform(trimesh.transformations.scale_matrix(1, (0, 0, 0)))
scene = trimesh.Scene(); scene.add_geometry(hf, node_name='haft'); scene.add_geometry(bl, node_name='blade')
scene.export(out_glb)
ext = scene.bounds
lines = [f'haft radius {r*1000:.1f} mm, length {length:.3f} m; blade {len(cnt)} outline points, {thick*1000:.0f} mm thick',
         f'overall bounds (m): {np.round(ext,3).tolist()}',
         f'blade faces {len(bl.faces)}, haft faces {len(hf.faces)}; watertight blade {bl.is_watertight}']
open(rep_p, 'w').write('\n'.join(lines) + '\n'); print('\n'.join(lines))
chk = img8.copy(); cv2.drawContours(chk, [cnt.astype(np.int32)], -1, (255, 0, 255), 2)
cv2.rectangle(chk, (40, v0 - half), (220, v0 + half), (0, 255, 255), 1)
Image.fromarray(chk).save(check_p)

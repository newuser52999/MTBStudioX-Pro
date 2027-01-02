# Single-image 3D with TripoSR (MIT) on CPU. Usage: run_tsr.py <rgba.png> <out.glb> [mc_resolution]
import sys, os, types, time
sys.modules['rembg'] = types.ModuleType('rembg')  # not used: inputs are already cut out
sys.path.insert(0, os.environ.get('TRIPOSR_REPO', 'TripoSR'))
import numpy as np, torch
from PIL import Image
from tsr.system import TSR
from tsr.utils import resize_foreground

src, out = sys.argv[1], sys.argv[2]
res = int(sys.argv[3]) if len(sys.argv) > 3 else 256
torch.set_num_threads(2)
t = time.time()
model = TSR.from_pretrained('stabilityai/TripoSR', config_name='config.yaml', weight_name='model.ckpt')
model.renderer.set_chunk_size(8192)
model.to('cpu')
print('loaded', round(time.time() - t, 1), 's', flush=True)
img = Image.open(src).convert('RGBA')
img = resize_foreground(img, 0.85)
a = np.array(img).astype(np.float32) / 255.0
rgb = a[:, :, :3] * a[:, :, 3:4] + (1 - a[:, :, 3:4]) * 0.5
img = Image.fromarray((rgb * 255).astype(np.uint8))
t = time.time()
with torch.no_grad():
    codes = model([img], device='cpu')
    meshes = model.extract_mesh(codes, True, resolution=res)
print('generated', round(time.time() - t, 1), 's', flush=True)
m = meshes[0]
m.export(out)
print('faces', len(m.faces), 'verts', len(m.vertices), 'bounds', m.bounds.tolist())

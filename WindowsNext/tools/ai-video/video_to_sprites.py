#!/usr/bin/env python3
"""Video -> fighter sprite sheet (MTBStudioX Pro, "MTB fight sheet 2").

Turns one move clip (for example a Wan2.2-Animate output) into a sprite sheet
the fight view can play, plus a JSON file describing every cell.

Usage:
  python3 video_to_sprites.py <clip.mp4> <out_dir> --move jab --frames 5
        [--cell 512] [--key 255,0,255] [--tolerance 60] [--start 0] [--end 0]
        [--facing right] [--loop]

Background removal (no model download):
  --key R,G,B   chroma key: pixels within --tolerance of that colour become
                transparent. Generate clips on a flat, saturated background
                (magenta 255,0,255 or green 0,255,0) that the character does
                not wear.
  --key auto    samples the colour from the four frame corners.

Frames: --frames N picks N frames evenly between --start and --end seconds
(end 0 = the whole clip). The game simulates at 100 steps per second; the
JSON gives each cell a duration in steps so the move's timing is exact.

Anchoring: every cell is placed so the character's lowest opaque row (the
feet) sits on the same baseline, and the horizontal centre of the feet is the
cell's anchor x, taken from the first frame. This keeps feet planted when the
cells play back (the "foot contact" check the engine runs).

Outputs: <out_dir>/<move>.png (sheet, columns x rows of cell px cells,
transparent) and <out_dir>/<move>.json.
Requires: ffmpeg on PATH, Python 3.9+, numpy, Pillow.
"""
import argparse, json, os, subprocess, sys, tempfile
import numpy as np
from PIL import Image

def probe_duration(path):
    path = os.path.abspath(path)  # never starts with '-', so ffprobe cannot read it as an option (security fix)
    out = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', path],
                         capture_output=True, text=True, check=True).stdout.strip()
    return float(out)

def grab(path, t, tmp):
    f = os.path.join(tmp, 'f.png'); path = os.path.abspath(path)  # not an ffmpeg option (security fix)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-ss', f'{t:.4f}', '-i', path, '-frames:v', '1', f], check=True)
    return np.asarray(Image.open(f).convert('RGB')).astype(np.int32)

def key_colour(frame, spec):
    if spec != 'auto':
        return np.array([int(v) for v in spec.split(',')])
    h, w, _ = frame.shape
    c = np.concatenate([frame[:8, :8].reshape(-1, 3), frame[:8, -8:].reshape(-1, 3),
                        frame[-8:, :8].reshape(-1, 3), frame[-8:, -8:].reshape(-1, 3)])
    return np.median(c, 0).astype(int)

def cut(frame, key, tol):
    d = np.sqrt(((frame - key) ** 2).sum(-1))
    alpha = np.clip((d - tol * 0.6) / (tol * 0.4), 0, 1)        # soft edge
    # Remove the key colour's spill from edge pixels.
    rgb = frame.astype(np.float32)
    spill = (1 - alpha)[..., None]
    rgb = np.clip((rgb - key * spill) / np.maximum(alpha[..., None], 1e-3), 0, 255)
    rgba = np.dstack([rgb, alpha * 255]).astype(np.uint8)
    # Keep only the largest opaque region (drops noise and stray specks).
    solid = alpha > 0.5
    if solid.any():
        from collections import deque
        lab = np.zeros(solid.shape, np.int32); best, best_n, n = 0, 0, 0
        ys, xs = np.nonzero(solid)
        for y0, x0 in zip(ys[::97], xs[::97]):                  # seeds; flood fill each unlabelled one
            if lab[y0, x0]: continue
            n += 1; q = deque([(y0, x0)]); lab[y0, x0] = n; cnt = 0
            while q:
                y, x = q.popleft(); cnt += 1
                for yy, xx in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                    if 0 <= yy < solid.shape[0] and 0 <= xx < solid.shape[1] and solid[yy, xx] and not lab[yy, xx]:
                        lab[yy, xx] = n; q.append((yy, xx))
            if cnt > best_n: best, best_n = n, cnt
        # Keep the soft edge around the kept region (review fix: edge pixels with alpha <= 0.5
        # have no label and were all cleared, which made the edge hard). Clear everything
        # outside the kept region grown by 3 px, and the other solid regions.
        keep = lab == best
        grown = keep.copy()
        for _ in range(3):
            g = grown.copy()
            g[1:] |= grown[:-1]; g[:-1] |= grown[1:]; g[:, 1:] |= grown[:, :-1]; g[:, :-1] |= grown[:, 1:]
            grown = g
        rgba[~grown] = 0
        rgba[(~keep) & solid] = 0
    return rgba

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('clip'); ap.add_argument('out_dir')
    ap.add_argument('--move', required=True); ap.add_argument('--frames', type=int, required=True)
    ap.add_argument('--cell', type=int, default=512); ap.add_argument('--key', default='auto')
    ap.add_argument('--tolerance', type=float, default=60); ap.add_argument('--start', type=float, default=0)
    ap.add_argument('--end', type=float, default=0); ap.add_argument('--facing', choices=['right', 'left'], default='right')
    ap.add_argument('--loop', action='store_true', help='the move loops (idle, walk)')
    ap.add_argument('--steps', type=int, default=0, help='total duration in 100 Hz steps (default: clip time)')
    a = ap.parse_args()
    if a.frames < 1 or a.frames > 64: sys.exit('frames must be 1..64')
    dur = probe_duration(a.clip); end = a.end if a.end > 0 else dur
    if not (0 <= a.start < end <= dur + 1e-6): sys.exit(f'bad time range {a.start}..{end} for a {dur:.2f} s clip')
    times = [a.start + (end - a.start) * (i + 0.5) / a.frames for i in range(a.frames)]
    os.makedirs(a.out_dir, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        frames = [grab(a.clip, t, tmp) for t in times]
    key = [int(v) for v in key_colour(frames[0], a.key)]
    key = np.array(key)
    cut_frames = [cut(f, key, a.tolerance) for f in frames]
    # Common scale: the tallest figure fills 92% of the cell height.
    boxes = []
    for i, r in enumerate(cut_frames):
        solid = r[:, :, 3] > 127
        ys, xs = np.nonzero(solid)
        if len(ys) == 0: sys.exit('a frame has no character left after keying (check --key/--tolerance)')
        h, w = solid.shape
        edges = int(xs.min() == 0) + int(ys.min() == 0) + int(xs.max() == w - 1) + int(ys.max() == h - 1)
        # The background was not removed: the "character" fills the frame or touches 3+ edges.
        if solid.mean() > 0.6 or edges >= 3:
            print(f'frame {i}: {solid.mean()*100:.0f}% opaque, touches {edges} edges -> background not removed (check --key)', file=sys.stderr)
            return 2
        boxes.append((xs.min(), ys.min(), xs.max(), ys.max()))
    tallest = max(b[3] - b[1] + 1 for b in boxes)
    scale = a.cell * 0.92 / tallest
    # Anchor: feet centre of the first frame (median x of the lowest 3% of rows).
    def feet_x(r, b):
        a_ = r[:, :, 3] > 127; y0 = int(b[3] - 0.03 * (b[3] - b[1]))
        return float(np.nonzero(a_[y0:b[3] + 1])[1].mean())
    ax0 = feet_x(cut_frames[0], boxes[0])
    cols = min(a.frames, 8); rows = (a.frames + cols - 1) // cols
    sheet = Image.new('RGBA', (cols * a.cell, rows * a.cell), (0, 0, 0, 0))
    base = int(a.cell * 0.97)
    total = a.steps if a.steps > 0 else max(a.frames, round((end - a.start) * 100))
    cells = []
    for i, (r, b) in enumerate(zip(cut_frames, boxes)):
        im = Image.fromarray(r)
        if a.facing == 'left': im = im.transpose(Image.FLIP_LEFT_RIGHT)
        w, h = im.size
        im = im.resize((max(1, round(w * scale)), max(1, round(h * scale))), Image.LANCZOS)
        fx = (ax0 if a.facing == 'right' else (w - 1 - ax0)) * scale
        feet = b[3] * scale
        ox = round(a.cell / 2 - fx); oy = round(base - feet)
        cx, cy = (i % cols) * a.cell, (i // cols) * a.cell
        tile = Image.new('RGBA', (a.cell, a.cell), (0, 0, 0, 0)); tile.alpha_composite(im, (ox, oy)) if (ox >= 0 and oy >= 0) else tile.paste(im, (ox, oy), im)
        sheet.paste(tile, (cx, cy))
        steps = total // a.frames + (1 if i < total % a.frames else 0)
        cells.append({'index': i, 'x': cx, 'y': cy, 'steps': steps, 'time_s': round(times[i], 4)})
    # Foot-contact check: the lowest opaque row of every cell must be on the baseline (+-2 px).
    arr = np.asarray(sheet); drift = []
    for c in cells:
        t = arr[c['y']:c['y'] + a.cell, c['x']:c['x'] + a.cell, 3]
        ys = np.nonzero(t.max(1) > 127)[0]; drift.append(int(abs(ys.max() - base)) if len(ys) else 999)
    meta = {'format': 'MTB fight sheet 2', 'move': a.move, 'cell': a.cell, 'columns': cols, 'rows': rows,
            'frames': a.frames, 'loop': a.loop, 'facing': 'right', 'baseline_y': base, 'anchor_x': a.cell // 2,
            'steps_total': total, 'cells': cells, 'source': os.path.basename(a.clip),
            'key_rgb': [int(v) for v in key], 'foot_drift_px': drift}
    sheet.save(os.path.join(a.out_dir, f'{a.move}.png'))
    json.dump(meta, open(os.path.join(a.out_dir, f'{a.move}.json'), 'w'), indent=1)
    ok = max(drift) <= 2
    print(f'{a.move}: {a.frames} cells of {a.cell} px, {total} steps, key {[int(v) for v in key]}, foot drift max {max(drift)} px -> {"PASS" if ok else "FAIL"}')
    return 0 if ok else 3

if __name__ == '__main__':
    sys.exit(main())

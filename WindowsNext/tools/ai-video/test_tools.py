"""Regression checks for the review fixes in video_to_sprites.py and wan_animate_jobs.py.
    python3 test_tools.py
"""
import json, os, shutil, subprocess, sys, tempfile
import numpy as np
H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, H)
import video_to_sprites as vts
fails = 0
def check(name, ok):
    global fails; fails += not ok; print('PASS' if ok else 'FAIL', name)

# 1. cut() keeps the soft (anti-aliased) edge of the kept figure and drops a stray speck.
key = np.array([255, 0, 255], np.float32)
h = w = 96; yy, xx = np.mgrid[0:h, 0:w]
r = np.sqrt((yy - 48) ** 2 + (xx - 48) ** 2)
cover = np.clip((30.5 - r) / 3, 0, 1)[..., None]               # disc, 3 px anti-aliased rim
frame = cover * np.array([200, 40, 30], np.float32) + (1 - cover) * key
frame[5:8, 5:8] = [200, 40, 30]                                # 3x3 speck, separate region
out = vts.cut(frame, key, 60)
a = out[..., 3].astype(int)
d = np.sqrt(((frame - key) ** 2).sum(-1)); soft = (d > 36) & (d < 48) & (r > 25)   # alpha 0..0.5 on the rim
check('soft edge kept: every low-alpha rim pixel survives', soft.sum() >= 20 and bool((a[soft] > 0).all()))
check('stray speck removed', int(a[4:9, 4:9].sum()) == 0)
check('figure interior opaque', int((a[r < 25] == 255).mean() * 100) == 100)

# 2. wan_animate_jobs: a failed move and a rerun never reuse or overwrite another move's clip.
t = tempfile.mkdtemp(); wan = os.path.join(t, 'wan'); os.makedirs(os.path.join(wan, 'wan/modules/animate/preprocess'))
open(os.path.join(wan, 'wan/modules/animate/preprocess/preprocess_data.py'), 'w').write('import sys\n')
open(os.path.join(wan, 'generate.py'), 'w').write(
    "import os, sys, time\nm = open(os.environ['FAKE_MOVE_FILE']).read().strip() if False else None\n"
    "root = sys.argv[sys.argv.index('--src_root_path') + 1]\nmove = os.path.basename(os.path.dirname(root))\n"
    "if os.environ.get('FAIL_AT') == move: sys.exit(1)\n"
    "if os.environ.get('SILENT_AT') == move: sys.exit(0)\n"
    "time.sleep(0.02); open(move + '.mp4', 'w').write(move)\n")
tools = os.path.join(t, 'tools'); os.makedirs(tools)
shutil.copy(os.path.join(H, 'wan_animate_jobs.py'), tools)
open(os.path.join(tools, 'video_to_sprites.py'), 'w').write(
    "import sys, os\nclip, out = sys.argv[1], sys.argv[2]; m = sys.argv[sys.argv.index('--move') + 1]\n"
    "os.makedirs(out, exist_ok=True); open(os.path.join(out, m + '.txt'), 'w').write(open(clip).read())\n")
moves = {'moves': [{'id': i, 'frames': 2, 'steps': 20, 'loop': False, 'reference': i} for i in ('idle', 'walk', 'jab')]}
json.dump(moves, open(os.path.join(t, 'moves.json'), 'w'))
vids = os.path.join(t, 'vids'); os.makedirs(vids)
for m in moves['moves']: open(os.path.join(vids, m['id'] + '.mp4'), 'w').write('ref')
open(os.path.join(t, 'img.png'), 'w').write('x')
subprocess.run([sys.executable, os.path.join(tools, 'wan_animate_jobs.py'), '--fighter', 'f', '--image', os.path.join(t, 'img.png'),
                '--videos', vids, '--wan', wan, '--ckpt', os.path.join(t, 'ck'), '--out', os.path.join(t, 'jobs.sh'),
                '--moves', os.path.join(t, 'moves.json'), '--sheets', os.path.join(t, 'sheets')], check=True, cwd=t, capture_output=True)
run = lambda **env: subprocess.run(['bash', os.path.join(t, 'jobs.sh')], cwd=t, env={**os.environ, **env}, capture_output=True, text=True)
first = run(FAIL_AT='jab')
sheet = lambda m: open(os.path.join(t, 'sheets', m + '.txt')).read() if os.path.exists(os.path.join(t, 'sheets', m + '.txt')) else None
check('first run stops at the failing move', first.returncode != 0 and sheet('idle') == 'idle' and sheet('walk') == 'walk' and sheet('jab') is None)
again = run()
check('rerun makes the failed move and leaves finished moves untouched',
      again.returncode == 0 and sheet('idle') == 'idle' and sheet('walk') == 'walk' and sheet('jab') == 'jab'
      and open(os.path.join(t, 'wan_out/f/idle.mp4')).read() == 'idle')
shutil.rmtree(os.path.join(t, 'wan_out/f/jab')); os.remove(os.path.join(t, 'sheets/jab.txt'))
silent = run(SILENT_AT='jab')
check('a move whose generate.py writes nothing fails instead of reusing an older clip',
      silent.returncode != 0 and 'no new clip' in silent.stderr and sheet('jab') is None)
# 3. Security fixes: move data from moves.json never reaches the shell script as code.
def jobs_with(moves_list):
    mj = os.path.join(t, 'bad.json'); json.dump({'moves': moves_list}, open(mj, 'w'))
    return subprocess.run([sys.executable, os.path.join(tools, 'wan_animate_jobs.py'), '--fighter', 'f', '--image', os.path.join(t, 'img.png'),
                           '--videos', vids, '--wan', wan, '--ckpt', os.path.join(t, 'ck'), '--out', os.path.join(t, 'bad.sh'),
                           '--moves', mj], cwd=t, capture_output=True, text=True)
shutil.copy(os.path.join(H, 'wan_animate_jobs.py'), tools)
ok = {'id': 'jab', 'frames': 2, 'steps': 20, 'loop': False, 'reference': 'punch'}
check('move id with shell code refused', jobs_with([{**ok, 'id': 'x$(touch PWNED)'}]).returncode != 0 and not os.path.exists(os.path.join(t, 'PWNED')))
check('reference with a line break refused (would start a command)', jobs_with([{**ok, 'reference': 'a\ntouch PWNED'}]).returncode != 0)
check('non-number frames refused', jobs_with([{**ok, 'frames': '2; rm -rf x'}]).returncode != 0)
r = jobs_with([ok]); check('plain moves still accepted; script is owner-only', r.returncode == 0 and (os.stat(os.path.join(t, 'bad.sh')).st_mode & 0o077) == 0)
d2 = tempfile.mkdtemp(); odd = os.path.join(d2, '-i'); open(odd, 'w').write('x')
import unittest.mock as um
calls = []
with um.patch('subprocess.run', side_effect=lambda cmd, **k: calls.append(cmd) or type('R', (), {'stdout': '1.0'})()):
    old = os.getcwd(); os.chdir(d2)
    try: vts.probe_duration('-i')
    finally: os.chdir(old)
check('a clip named like an option reaches ffprobe as an absolute path', calls and calls[0][-1] == odd)
print('RESULT', 'PASS' if not fails else f'FAIL ({fails})'); sys.exit(1 if fails else 0)

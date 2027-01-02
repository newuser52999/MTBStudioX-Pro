"""Regression checks for make_small.py.  python test_make_small.py"""
import json, os, shlex, subprocess, sys, tempfile, shutil
H = os.path.dirname(os.path.abspath(__file__)); MOVES = next(c for c in (os.path.join(H, '..', '..', 'moves.json'), os.path.join(H, '..', '..', 'tools', 'moves.json')) if os.path.exists(c))
def run(*a, cwd=H): return subprocess.run([sys.executable, os.path.join(cwd, 'make_small.py'), *a], capture_output=True, text=True)
fails = 0
def check(name, ok):
    global fails; fails += not ok; print('PASS' if ok else 'FAIL', name)
out = os.path.join(tempfile.mkdtemp(), 'p.json')
r = run('moves', MOVES, 'Brannoch', '--out', out); p = json.load(open(out))
ml = json.load(open(MOVES))
check('one item per move', r.returncode == 0 and len(p['items']) == len(ml['moves']))
check('frame counts are 4n+1', all((i['length_frames'] - 1) % 4 == 0 for i in p['items']))
check('enough frames for every sprite cell', all(i['length_frames'] >= m['frames'] for i, m in zip(p['items'], ml['moves'])))
check('cut command does not trim the clip (correction: --end cut the motion off)', all('--end' not in i['cut_command'] for i in p['items']))
check('cut command points at a real video_to_sprites.py', all(os.path.exists(shlex.split(i['cut_command'])[1]) for i in p['items']))
check('loop moves keep --loop', all(('--loop' in i['cut_command']) == bool(m.get('loop')) for i, m in zip(p['items'], ml['moves'])))
check('clip over max seconds refused', run('clip', 'cutscene-small', '6', 'x').returncode == 1)
d = tempfile.mkdtemp(); shutil.copy(os.path.join(H, 'make_small.py'), d)
P = json.load(open(os.path.join(H, 'profiles.json'))); P['usable_gb'] = 5; json.dump(P, open(os.path.join(d, 'profiles.json'), 'w'))
check('over-budget profile refused (exit 3)', run('clip', 'cutscene-14b-small', '4', 'x', cwd=d).returncode == 3)
check('unknown profile refused', run('moves', MOVES, 'B', '--profile', 'nope').returncode == 1)
r2 = run('moves', MOVES, 'Mr Axe', '--out', out); p2 = json.load(open(out))
check('fighter name with a space stays one argument (correction: join broke it)', r2.returncode == 0 and all(shlex.split(i['cut_command'])[1].endswith('video_to_sprites.py') and 'out/Mr Axe' in shlex.split(i['cut_command']) for i in p2['items']))
print('RESULT', 'PASS' if not fails else f'FAIL ({fails})'); sys.exit(1 if fails else 0)

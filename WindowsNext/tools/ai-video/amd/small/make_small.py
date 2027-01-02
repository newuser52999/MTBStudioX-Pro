"""Plan small AMD runs for the build's items.
    python make_small.py moves <moves.json> <fighter name> [--profile sprite-small] [--out plan.json]
    python make_small.py clip <profile> <seconds> <prompt> [--out plan.json]
    python make_small.py list
Writes a plan: which small model files to get (and where they go), and per item the size,
frame count (Wan needs 4n+1 frames), seconds and the video_to_sprites command that cuts it.
Refuses a profile whose weights loaded at once exceed usable_gb in profiles.json (exit 3).
Nothing is downloaded or run.
"""
import argparse, json, math, os, re, shlex, sys

MOVE_ID = re.compile(r'[a-z0-9][a-z0-9_-]{0,31}')
FIGHTER = re.compile(r'[A-Za-z0-9][A-Za-z0-9 _-]{0,47}')
HERE = os.path.dirname(os.path.abspath(__file__))

def sprite_tool():
    for c in (os.path.join(HERE, '..', '..', 'video_to_sprites.py'), os.path.join(HERE, '..', '..', 'tools', 'video_to_sprites.py')):
        if os.path.exists(c): return os.path.normpath(c)
    return 'video_to_sprites.py'

def load_profiles():
    with open(os.path.join(HERE, 'profiles.json')) as f:
        return json.load(f)

def wan_frames(seconds, fps):
    n = max(1, math.ceil(seconds * fps))
    return 4 * math.ceil((n - 1) / 4) + 1 if n > 1 else 5

def budget(prof, usable):
    names = set(prof.get('loaded_at_once') or [f['name'] for f in prof['files']])
    known = sum(f['gib'] for f in prof['files'] if f['name'] in names and f['gib'] is not None)
    unknown = [f['name'] for f in prof['files'] if f['name'] in names and f['gib'] is None]
    return known, unknown, known <= usable

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    m = sub.add_parser('moves'); m.add_argument('moves'); m.add_argument('fighter')
    m.add_argument('--profile', default='sprite-small'); m.add_argument('--out')
    c = sub.add_parser('clip'); c.add_argument('profile'); c.add_argument('seconds', type=float); c.add_argument('prompt')
    c.add_argument('--out')
    sub.add_parser('list')
    a = ap.parse_args()
    P = load_profiles(); usable = P['usable_gb']

    if a.cmd == 'list':
        for k, p in P['profiles'].items():
            gb, unk, ok = budget(p, usable)
            print(f"{k:20} {p['width']}x{p['height']} {p['model']:44} weights {gb:.2f} GiB{' + '+str(len(unk))+' unknown' if unk else ''}  {('fits' if not unk else 'fits (known sizes only)') if ok else 'TOO BIG'}  - {p['use_for']}")
        return 0

    name = a.profile
    if name not in P['profiles']:
        print(f"unknown profile '{name}'. Choose: {', '.join(P['profiles'])}"); return 1
    prof = P['profiles'][name]
    gb, unknown, ok = budget(prof, usable)
    if not ok:
        print(f"REFUSED {name}: {gb:.2f} GiB of weights loaded at once is over the {usable} GiB usable budget"); return 3
    plan = {'format': 'MTB small plan 1', 'profile': name, 'model': prof['model'], 'status': P['status'],
            'get_files': prof['files'], 'custom_nodes': prof['custom_nodes'], 'settings': prof['settings'],
            'weights_gib_known': round(gb, 2), 'weights_unknown': unknown, 'items': []}
    fps = prof['fps']
    if a.cmd == 'moves':
        # Ids and the fighter name end up in file names and commands: plain names only (security fix).
        if not FIGHTER.fullmatch(a.fighter):
            print(f"fighter name {a.fighter!r}: letters, digits, space, _ and - only"); return 1
        with open(a.moves) as f:
            ml = json.load(f)
        for mv in ml['moves']:
            if not isinstance(mv.get('id'), str) or not MOVE_ID.fullmatch(mv['id']):
                print(f"move id {mv.get('id')!r}: use a-z, 0-9, _ and - only"); return 1
            if any(not isinstance(mv.get(k), int) or isinstance(mv.get(k), bool) or mv[k] <= 0 for k in ('frames', 'steps')):
                print(f"move {mv['id']}: frames and steps must be positive whole numbers"); return 1
        rate = ml.get('sim_rate_hz', 100)
        for mv in ml['moves']:
            sec = mv['steps'] / rate
            gen_sec = max(sec, 0.7)                 # Wan's shortest clip is ~0.7 s; the sheet plays it over the move's steps (faster in game)
            fr = wan_frames(gen_sec, fps)
            if fr < mv['frames']:
                print(f"FAIL {mv['id']}: {fr} generated frames is fewer than the {mv['frames']} sprite cells"); return 1
            clip = f"{a.fighter}-{mv['id']}.mp4"
            cut = ['python', sprite_tool(), clip, f"out/{a.fighter}", '--move', mv['id'],
                   '--frames', str(mv['frames']), '--steps', str(mv['steps'])]
            # whole clip is cut into the cells; --steps sets the in-game duration (no --end: trimming would cut the motion off)
            if mv.get('loop'): cut.append('--loop')
            plan['items'].append({'id': mv['id'], 'width': prof['width'], 'height': prof['height'], 'fps': fps,
                                  'length_frames': fr, 'generated_seconds': round(fr / fps, 3), 'used_seconds': sec,
                                  'sampling_steps': prof['sampling_steps'],
                                  'prompt': f"{a.fighter}, {mv['reference']}. {ml['background_for_generation']}",
                                  'output': clip, 'cut_command': shlex.join(cut)})
    else:
        lim = prof.get('max_seconds')
        if lim and a.seconds > lim:
            print(f"FAIL {name} makes at most {lim} s per clip; split it into shorter clips"); return 1
        fr = wan_frames(a.seconds, fps)
        plan['items'].append({'id': 'clip', 'width': prof['width'], 'height': prof['height'], 'fps': fps,
                              'length_frames': fr, 'generated_seconds': round(fr / fps, 3),
                              'sampling_steps': prof['sampling_steps'], 'prompt': a.prompt})
    text = json.dumps(plan, indent=1)
    if a.out:
        with open(a.out, 'w') as f: f.write(text)
        print(f"wrote {a.out}: {len(plan['items'])} items, {name}, weights {gb:.2f} GiB known"
              + (f" + {len(unknown)} unknown size" if unknown else ''))
    else:
        print(text)
    return 0

if __name__ == '__main__':
    sys.exit(main())

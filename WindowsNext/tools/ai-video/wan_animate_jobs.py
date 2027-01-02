#!/usr/bin/env python3
"""Write the Wan2.2-Animate jobs for one fighter (animation mode).

For every move in moves.json it writes the two commands from the official
Wan2.2 README (preprocess, then generate), and one convert command for
video_to_sprites.py. It runs nothing itself: run the resulting script on a
machine with a suitable GPU.

Usage:
  python3 wan_animate_jobs.py --fighter brannoch --image brannoch_front.png \
      --videos ref_videos/ --wan ~/Wan2.2 --ckpt ~/Wan2.2/Wan2.2-Animate-14B \
      --out jobs_brannoch.sh [--moves moves.json] [--sheets sheets/brannoch]

  ref_videos/ must hold one clip per move named <move>.mp4 (idle.mp4,
  jab.mp4 ...): a person (you) performing the move, full body, still camera,
  side-on, on a plain background. The character image should be the fighter
  on a flat magenta (#FF00FF) background so the output keys cleanly.

Commands below are as given in the Wan2.2-Animate README:
  preprocess: wan/modules/animate/preprocess/preprocess_data.py
              --ckpt_path <ckpt>/process_checkpoint --video_path ...
              --refer_path ... --save_path ... --resolution_area 1280 720
              --retarget_flag --use_flux
  generate:   generate.py --task animate-14B --ckpt_dir <ckpt>
              --src_root_path <save_path> --refert_num 1
  single-GPU memory option from the README's efficiency note:
              --offload_model True --convert_model_dtype
Model download (README): huggingface-cli download Wan-AI/Wan2.2-Animate-14B
              --local-dir ./Wan2.2-Animate-14B
"""
import argparse, json, os, re, shlex, sys

MOVE_ID = re.compile(r'[a-z0-9][a-z0-9_-]{0,31}')

def check_moves(moves):
    """Moves go into a shell script: refuse anything that is not a plain id or
    number, and any reference text with control characters (a newline would end
    the comment line and start a command). Security review fix."""
    for m in moves:
        if not isinstance(m.get('id'), str) or not MOVE_ID.fullmatch(m['id']):
            sys.exit(f'move id {m.get("id")!r}: use a-z, 0-9, _ and - only')
        for k in ('frames', 'steps'):
            if not isinstance(m.get(k), int) or isinstance(m.get(k), bool) or not 0 < m[k] <= 100000:
                sys.exit(f'move {m["id"]}: {k} must be a positive whole number')
        if any(ord(c) < 32 for c in str(m.get('reference', ''))):
            sys.exit(f'move {m["id"]}: reference text has a line break or control character')
    return moves


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--fighter', required=True); ap.add_argument('--image', required=True)
    ap.add_argument('--videos', required=True); ap.add_argument('--wan', required=True)
    ap.add_argument('--ckpt', required=True); ap.add_argument('--out', required=True)
    ap.add_argument('--moves', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'moves.json'))
    ap.add_argument('--sheets', default='')
    ap.add_argument('--no-offload', action='store_true', help='drop --offload_model/--convert_model_dtype (80 GB GPUs)')
    a = ap.parse_args()
    if not a.fighter.replace('-', '').isalnum(): sys.exit('fighter id: letters, digits and - only')
    moves = check_moves(json.load(open(a.moves))['moves'])
    tools = os.path.dirname(os.path.abspath(__file__))
    sheets = a.sheets or os.path.join('sheets', a.fighter)
    q = shlex.quote
    lines = ['#!/usr/bin/env bash', f'# Wan2.2-Animate jobs for {a.fighter} (written by wan_animate_jobs.py)', 'set -euo pipefail',
             f'WAN={q(os.path.expanduser(a.wan))}', f'CKPT={q(os.path.expanduser(a.ckpt))}',
             f'IMG={q(os.path.abspath(a.image))}', f'OUT={q(os.path.abspath(os.path.join("wan_out", a.fighter)))}',
             f'SHEETS={q(os.path.abspath(sheets))}', 'mkdir -p "$OUT" "$SHEETS"', '']
    missing = []
    for m in moves:
        vid = os.path.abspath(os.path.join(a.videos, m['id'] + '.mp4'))
        if not os.path.exists(vid): missing.append(m['id'])
        save = f'"$OUT/{m["id"]}/process_results"'
        lines += [f'# --- {m["id"]}: {m["reference"]}',
                  f'if [ ! -f "$OUT/{m["id"]}/done" ]; then',
                  f'  mkdir -p "$OUT/{m["id"]}" && touch "$OUT/{m["id"]}/stamp"',
                  f'  (cd "$WAN" && python ./wan/modules/animate/preprocess/preprocess_data.py \\',
                  f'     --ckpt_path "$CKPT/process_checkpoint" --video_path {q(vid)} --refer_path "$IMG" \\',
                  f'     --save_path {save} --resolution_area 1280 720 --retarget_flag --use_flux)',
                  f'  (cd "$WAN" && python generate.py --task animate-14B --ckpt_dir "$CKPT" \\',
                  f'     --src_root_path {save} --refert_num 1' + ('' if a.no_offload else ' --offload_model True --convert_model_dtype') + ')',
                  f'  # UNVERIFIED: where generate.py writes its video. This takes the newest .mp4 in the Wan folder',
                  f'  # written after this move started (review fix: an older clip is never reused); check on the first run.',
                  f'  CLIP=$(find "$WAN" -maxdepth 1 -name "*.mp4" -newer "$OUT/{m["id"]}/stamp" -printf "%T@ %p\\n" 2>/dev/null | sort -n | tail -1 | cut -d" " -f2-)',
                  f'  if [ -z "$CLIP" ]; then echo "no new clip written for {m["id"]}" >&2; exit 1; fi',
                  f'  cp "$CLIP" "$OUT/{m["id"]}.mp4"',
                  f'  python3 {q(os.path.join(tools, "video_to_sprites.py"))} "$OUT/{m["id"]}.mp4" "$SHEETS" --move {m["id"]} --frames {m["frames"]} --steps {m["steps"]} --cell 512 --key auto' + (' --loop' if m['loop'] else ''),
                  f'  touch "$OUT/{m["id"]}/done"  # only after the clip is copied and cut', 'fi',
                  '']
    open(a.out, 'w').write('\n'.join(lines) + '\n'); os.chmod(a.out, 0o700)  # owner only
    print(f'wrote {a.out}: {len(moves)} moves' + (f'; missing reference videos: {", ".join(missing)}' if missing else ''))
    return 0

if __name__ == '__main__':
    sys.exit(main())

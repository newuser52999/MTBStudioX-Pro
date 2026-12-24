"""Create an animated explorer or direct a silent multi-shot film."""
import argparse
import json
from pathlib import Path
import sys
import tempfile
import uuid

# Also support the Python -I launcher.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from character_glb import encode
from explorer import motion, suit, PALETTES
from generate import publish

FPS = 24
SIZES = {"draft": (640, 360), "hd": (1280, 720), "full": (1920, 1080)}
GAITS = ("idle", "walk", "run", "journey")
DEFAULTS = dict(name="Ember", height=1.8, build=1., legs=.51, palette="ember",
                gait="journey", speed=.85, shots="wide:72,portrait:48,reveal:96", quality="hd")


def plan(options):
    from cinema import SHOTS
    if not isinstance(options, dict) or options.keys() != DEFAULTS.keys():
        raise ValueError("Expected an explorer project.")
    for key in ("name", "shots", "palette", "gait", "quality"):
        if not isinstance(options[key], str):
            raise ValueError(f"Invalid {key}.")
    name = options["name"]
    if not name.strip() or len(name) > 48 or not name.isprintable():
        raise ValueError("Use a character name of 1–48 printable characters.")
    for key, low, high in (("height", 1.4, 2.2), ("build", .85, 1.2),
                           ("legs", .46, .54), ("speed", .5, 1.5)):
        value = options[key]
        if type(value) not in (int, float) or not low <= value <= high:
            raise ValueError(f"Set {key} between {low} and {high}.")
    if (options["palette"] not in PALETTES or options["gait"] not in GAITS
            or options["quality"] not in SIZES):
        raise ValueError("Unknown palette, gait or resolution.")
    shots = []
    total = 0
    for token in options["shots"].split(","):
        move, _, count = token.strip().partition(":")
        if move not in SHOTS or not count.isascii() or not count.isdigit() or len(count) > 3 or int(count) < 2:
            raise ValueError("Use move:frames separated by commas, e.g. wide:72,track:48")
        shots.append(dict(move=move, start=total, frames=int(count)))
        total += int(count)
    if total > 720 or len(shots) > 32:
        raise ValueError("Choose up to 32 shots totaling at most 720 frames.")
    width, height = SIZES[options["quality"]]
    return dict(model="mtbx-explorer-v1", recipe=options.copy(), shots=shots, width=width,
                height=height, frames=total, fps=FPS)


def load_recipe(path):
    if path.stat().st_size > 65536:
        raise ValueError("Recipe file too large.")
    project = json.loads(path.read_text(encoding="utf8"))
    if not isinstance(project, dict) or project.get("model") != "mtbx-explorer-v1":
        raise ValueError("Select an explorer generation.json file.")
    return plan(project.get("recipe"))["recipe"]


def create(job):
    r = job["recipe"]
    rig, pose = motion(r["height"], r["build"], r["legs"], job["frames"], r["speed"], r["gait"])
    return rig, pose, suit(rig, r["palette"])


def render(job, rig, pose, mesh, progress=print, cancelled=None):
    from cinema import Renderer
    renderer = Renderer(rig, mesh, (job["width"], job["height"]))
    try:
        for shot in job["shots"]:
            for i in range(shot["frames"]):
                index = shot["start"]+i
                if i == 0 or index % 12 == 0:
                    progress(f'{shot["move"]} · frame {index+1} / {job["frames"]}')
                if cancelled and cancelled():
                    raise InterruptedError("Stopped.")
                yield renderer.frame(pose[index], shot["move"], i/(shot["frames"]-1))
    finally:
        renderer.close()


def export(folder, options, character_only=False, progress=print, cancelled=None):
    job = plan(options)
    rig, pose, mesh = create(job)
    character = encode(rig, pose, mesh, options["name"], FPS)
    if character_only:
        with tempfile.TemporaryDirectory(dir=folder) as temp:
            root = Path(temp) / "character"
            root.mkdir()
            (root / "character.glb").write_bytes(character)
            (root / "generation.json").write_text(json.dumps(job, indent=2), encoding="utf8")
            dest = folder / ("MTB-Character-" + uuid.uuid4().hex[:12])
            root.rename(dest)
            return dest / "character.glb"
    frames = render(job, rig, pose, mesh, progress, cancelled)
    try:
        return publish(folder, job, frames, character=character)
    finally:
        frames.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__, argument_default=argparse.SUPPRESS)
    parser.add_argument("--output", type=Path, default=Path.cwd())
    parser.add_argument("--project", type=Path, default=None)
    parser.add_argument("--character-only", action="store_true", default=False)
    parser.add_argument("--name")
    parser.add_argument("--palette", choices=PALETTES)
    parser.add_argument("--gait", choices=GAITS)
    parser.add_argument("--quality", choices=SIZES)
    parser.add_argument("--shots", help="Comma-separated wide, track, portrait or reveal moves with frame counts")
    for key in ("height", "build", "legs", "speed"):
        parser.add_argument("--"+key, type=float)
    args = vars(parser.parse_args())
    output, project, only = (args.pop(k) for k in ("output", "project", "character_only"))
    options = load_recipe(project) if project else DEFAULTS
    print("Saved", export(output, {**options, **args}, only))


if __name__ == "__main__":
    main()

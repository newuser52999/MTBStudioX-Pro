"""Reconstruct states from local game actions. Keep only successful human decisions."""

import math


def read_run(path, task, simulator):
    with path.open("rb") as stream:
        raw = stream.read(32769)
    if len(raw) > 32768:
        raise ValueError("oversized recording")
    lines = raw.decode("ascii").splitlines()
    if not 2 <= len(lines) <= 241:
        raise ValueError("invalid length")
    seed = int(path.stem)
    if not 1000000 <= seed <= 1999999 or lines[0] != f"MTBPLAY1 {task} {seed}":
        raise ValueError("scenario or seed mismatch")
    actions = []
    for line in lines[1:]:
        human, a, b, c = line.split()
        values = (float(a), float(b), float(c))
        if human not in ("0", "1") or not all(math.isfinite(v) and abs(v) <= 100 for v in values):
            raise ValueError("invalid action")
        if task == "jump" and values not in ((0, 0, 0), (1, 0, 0)):
            raise ValueError("invalid jump")
        if task == "combat" and human == "1" and sorted(values) != [0, 0, 1]:
            raise ValueError("invalid combat command")
        if task in ("racing", "npc") and human == "1":
            if values[2] or not set(values[:2]) <= {-1, 0, 1}:
                raise ValueError("invalid movement")
        actions.append((human == "1", values))

    pairs = []
    cursor = 0

    def replay(state):
        nonlocal cursor
        if cursor == len(actions):
            raise ValueError("short recording")
        human, values = actions[cursor]
        cursor += 1
        control = int(values[0]) if task == "jump" else values
        if human:
            pairs.append((state, control))
        return control

    result = simulator.episode(seed, replay)
    passed = result["passed"] if task == "jump" else result > 0
    if not passed or cursor != len(actions) or not pairs:
        raise ValueError("incomplete or unsuccessful demonstration")
    return seed, pairs


def load_examples(folder, task, simulator):
    if folder is None or not (folder / task).is_dir():
        return []
    paths = (p for p in (folder / task).glob("*.play") if p.is_file() and not p.is_symlink())
    results = []
    for path in sorted(paths, key=lambda p: p.stat().st_mtime_ns, reverse=True)[:32]:
        try:
            results.append(read_run(path, task, simulator))
        except (ValueError, OSError) as exc:
            print("Skipped a demonstration.", type(exc).__name__, flush=True)
    return results

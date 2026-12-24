"""Run a local editor job. Only a validated candidate may replace the selected task policy."""

import argparse
import json
import os
import shutil
import subprocess
import sys
import traceback
from pathlib import Path

from pipeline import BASE, ROOT


def job(mode, folder, build, task="jump"):
    if mode == "train":
        command = [BASE / "train.py", "--build", build, "--out", folder]
        label = "agent-training"
        if task != "jump":
            command = [BASE / "train_lab.py", "--task", task, "--build", build, "--out", folder]
            label = "lab-" + task
        command.extend(["--demos", folder.parent / "Demonstrations"])
    else:
        command = [BASE / "pipeline.py", "film", "--out", folder]
        label = "agent-film"
    args = [sys.executable, *command]
    recorder = ROOT / "build_memory.py"
    if recorder.is_file():
        args = [sys.executable, recorder, "run", label, *args]
    with (folder / "job.log").open("w", encoding="utf-8") as log:
        try:
            subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
            if mode == "train":
                report = json.loads((folder / "results.json").read_text())
                if report["editor_matches"] != 129 or report["heldout"]["successes"] < 115:
                    raise ValueError("Candidate failed validation")
                if report.get("task", "jump") != task:
                    raise ValueError("Candidate task mismatch")
                active = "active.mtb" if task == "jump" else f"active-{task}.mtb"
                staged = folder / "validated.tmp"
                shutil.copyfile(folder / f"{task}.mtb", staged)
                os.replace(staged, folder.parent / active)
        except Exception:
            traceback.print_exc(file=log)
            return 1
    return 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=["train", "movie"])
    parser.add_argument("folder", type=Path)
    parser.add_argument("--build", type=Path, default=BASE / "bin")
    parser.add_argument("--task", choices=["jump", "combat", "racing", "npc"], default="jump")
    options = parser.parse_args()
    if options.mode == "movie" and options.task != "jump":
        parser.error("Movie rendering requires a jump trace")
    sys.exit(job(options.mode, options.folder.resolve(), options.build.resolve(), options.task))

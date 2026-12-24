"""Train and test an obstacle-timing policy against the engine's fixed-step movement."""

import argparse
import csv
import ctypes as ct
import json
import subprocess
import sys
from pathlib import Path

import numpy as np
import onnx
import onnxruntime as ort
import torch
from torch import nn

from export_policy import write_policy
from demonstrations import load_examples

HERE = Path(__file__).resolve().parent
SEED = 417
HZ = 120
INTERVAL = 6
torch.set_num_threads(1)


class Simulator:
    def __init__(self, path):
        name = (
            "mtb_course.dll"
            if sys.platform == "win32"
            else ("libmtb_course.dylib" if sys.platform == "darwin" else "libmtb_course.so")
        )
        self.directory = path if (path / name).exists() else path / "Release"
        self.lib = ct.CDLL(str((self.directory / name).resolve()))
        fp = ct.POINTER(ct.c_float)
        dp = ct.POINTER(ct.c_double)
        handle = ct.c_void_p
        for name, types, ret in [
            ("evaluate_candidate", [ct.c_char_p, ct.c_uint32], ct.c_int),
            ("make_game", [ct.c_uint32], handle),
            ("free_game", [handle], None),
            ("observe", [handle, fp], None),
            ("advance", [handle, ct.c_int, dp], ct.c_int),
            ("read_course", [handle, dp], None),
        ]:
            fn = getattr(self.lib, name)
            fn.argtypes = types
            fn.restype = ret

    def episode(self, seed, policy):
        sim = self.lib
        g = sim.make_game(int(seed))
        if not g:
            raise MemoryError
        obs = (ct.c_float * 6)()
        layout = (ct.c_double * 15)()
        cost = ct.c_double()
        states, actions, rewards, ticks = [], [], [], []
        try:
            sim.read_course(g, layout)
            for tick in range(1440):
                action = 0
                if tick % INTERVAL == 0:
                    sim.observe(g, obs)
                    if obs[2] == 0 and obs[4] > 0:
                        state = list(obs)
                        action = int(policy(state))
                        if action not in (0, 1):
                            raise ValueError("Bad action")
                        states.append(state)
                        actions.append(action)
                        rewards.append(0.0)
                        ticks.append(tick)
                status = sim.advance(g, action, ct.byref(cost))
                rewards[-1] += cost.value
                if status:
                    return {
                        "seed": int(seed),
                        "states": states,
                        "actions": actions,
                        "rewards": rewards,
                        "ticks": ticks,
                        "passed": status == 1,
                        "length": tick + 1,
                        "obstacles": np.array(layout).reshape(5, 3).tolist(),
                    }
            raise RuntimeError("Episode did not terminate")
        finally:
            sim.free_game(g)


def teacher(s):
    # Aim for the horizontal midpoint of the hurdle near the jump apex.
    distance, speed, _, _, _, width = s
    return distance * 10 + 0.22 + width / 2 <= speed * 8 * (11 / 28 + 0.025)


def numpy_policy(model, rng=None):
    w, b, v, c = [p.detach().numpy().copy() for p in model.parameters()]

    def choose(s):
        logit = (v @ np.tanh(w @ np.asarray(s, dtype=np.float32) + b) + c).item()
        if rng is None:
            return logit >= 0
        return rng.random() < 1 / (1 + np.exp(-logit))

    return choose


def score(sim, seeds, policy):
    runs = [sim.episode(seed, policy) for seed in seeds]
    return {
        "attempts": len(runs),
        "successes": sum(r["passed"] for r in runs),
        "mean_reward": round(float(np.mean([sum(r["rewards"]) for r in runs])), 5),
    }


def batch(traces):
    x = torch.tensor([s for e in traces for s in e["states"]])
    a = torch.tensor([a for e in traces for a in e["actions"]], dtype=torch.float32)
    return x, a


def refine(model, sim, seeds, rng):
    # PPO with clipped probability ratios and a learned state baseline.
    critic = nn.Sequential(nn.Linear(6, 24), nn.Tanh(), nn.Linear(24, 1))
    opt = torch.optim.Adam(
        [{"params": model.parameters(), "lr": 0.0008}, {"params": critic.parameters(), "lr": 0.01}]
    )
    rounds = []
    for group in seeds.reshape(-1, 24):
        policy = numpy_policy(model, rng)
        runs = [sim.episode(seed, policy) for seed in group]
        states, actions = batch(runs)
        targets = []
        for e in runs:
            value = 0
            reverse = []
            for reward in reversed(e["rewards"]):
                value = reward + 0.99 * value
                reverse.append(value)
            targets.extend(reversed(reverse))
        returns = torch.tensor(targets)

        def distribution(states):
            return torch.distributions.Bernoulli(logits=model(states).flatten())

        with torch.no_grad():
            old = distribution(states).log_prob(actions)
            advantage = returns - critic(states).flatten()
            advantage = (advantage - advantage.mean()) / (advantage.std() + 1e-6)
        for _ in range(4):
            dist = distribution(states)
            ratio = (dist.log_prob(actions) - old).exp()
            clipped = torch.minimum(ratio * advantage, ratio.clamp(0.8, 1.2) * advantage)
            loss = (
                -clipped.mean()
                + 0.5 * (critic(states).flatten() - returns).square().mean()
                - 0.002 * dist.entropy().mean()
            )
            opt.zero_grad()
            loss.backward()
            nn.utils.clip_grad_norm_(model.parameters(), 0.5)
            opt.step()
        rounds.append(sum(e["passed"] for e in runs))
    return rounds


def train(sim, folder, recordings=None):
    folder.mkdir(parents=True, exist_ok=True)
    torch.manual_seed(SEED)
    rng = np.random.default_rng(SEED)
    ids = rng.choice(1_000_000, size=256 + 144 + 48 + 128, replace=False)
    demos, rollouts, validation, heldout = np.split(ids, [256, 400, 448])
    model = nn.Sequential(nn.Linear(6, 24), nn.Tanh(), nn.Linear(24, 1))
    report = {
        "seed": SEED,
        "tick_hz": HZ,
        "decision_interval": INTERVAL,
        "untrained": score(sim, heldout, numpy_policy(model)),
    }
    traces = [sim.episode(n, teacher) for n in demos]
    if not all(e["passed"] for e in traces):
        raise RuntimeError("Demonstration missed a hurdle")
    human = load_examples(recordings, "jump", sim)
    report["human_decisions"] = sum(len(pairs) for _, pairs in human)
    report["human_runs"] = len(human)
    for _, pairs in human:
        traces.append({"states": [s for s, _ in pairs], "actions": [a for _, a in pairs]})
    states, actions = batch(traces)
    np.savez_compressed(
        folder / "demonstrations.npz",
        states=states.numpy(),
        actions=actions.numpy(),
        episode_lengths=[len(e["states"]) for e in traces],
        seeds=[*demos, *(seed for seed, _ in human)],
    )
    report.update(demos=len(demos), decision_pairs=len(states))
    opt = torch.optim.Adam(model.parameters(), lr=0.018)
    for _ in range(45):
        for index in torch.randperm(len(states)).split(256):
            logits = model(states[index]).flatten()
            loss = nn.functional.binary_cross_entropy_with_logits(
                logits, actions[index], pos_weight=torch.tensor(3.0)
            )
            opt.zero_grad()
            loss.backward()
            opt.step()
    print("Behavior cloning complete", flush=True)
    cloned = {k: v.detach().clone() for k, v in model.state_dict().items()}
    report["bc_validation"] = score(sim, validation, numpy_policy(model))
    report["ppo_successes_per_24"] = refine(model, sim, rollouts, rng)
    report["ppo_validation"] = score(sim, validation, numpy_policy(model))

    def rank(metrics):
        return (metrics["successes"], metrics["mean_reward"])

    if rank(report["ppo_validation"]) < rank(report["bc_validation"]):
        model.load_state_dict(cloned)
        report["selected"] = "behavior cloning"
    else:
        report["selected"] = "behavior cloning + PPO"
    model.eval()
    path = folder / "jump.onnx"
    torch.onnx.export(
        model,
        states[:1],
        str(path),
        input_names=["state"],
        output_names=["jump_logit"],
        opset_version=17,
        dynamic_axes={"state": {0: "batch"}, "jump_logit": {0: "batch"}},
        dynamo=False,
    )
    onnx.checker.check_model(str(path))
    opts = ort.SessionOptions()
    opts.intra_op_num_threads = 1
    runtime = ort.InferenceSession(str(path), opts, providers=["CPUExecutionProvider"])
    inputs = states[::31]
    delta = np.max(
        np.abs(runtime.run(None, {"state": inputs.numpy()})[0] - model(inputs).detach().numpy())
    )
    report["onnx_max_abs_error"] = float(delta)
    if delta > 1e-4:
        raise RuntimeError("ONNX numerical mismatch")

    def deployed(state):
        return runtime.run(None, {"state": np.asarray([state], np.float32)})[0].item() >= 0

    report["heldout"] = score(sim, heldout, deployed)
    report["heldout_seeds"] = heldout.tolist()
    if report["heldout"]["successes"] < 115:
        raise RuntimeError(report["heldout"])
    shot = sim.episode(271828, deployed)
    if not shot["passed"]:
        raise RuntimeError("Shot failed")
    candidate = folder / "jump.mtb"
    write_policy(path, candidate)
    native = sim.lib.evaluate_candidate
    for seed in [*heldout, shot["seed"]]:
        expected = sim.episode(seed, deployed)
        actual = native(str(candidate.resolve()).encode("utf-8"), int(seed))
        if actual != (expected["length"] if expected["passed"] else -1):
            raise RuntimeError(f"Editor and ONNX outcomes differ on course {seed}")
    report["editor_matches"] = len(heldout) + 1
    (folder / "episode.json").write_text(json.dumps(shot, indent=2))
    cpp = sim.directory / ("mtb_replay.exe" if sys.platform == "win32" else "mtb_replay")
    if cpp.is_file():
        csvfile = folder / "trace.csv"
        subprocess.run([str(cpp), str(path), str(shot["seed"]), str(csvfile)], check=True)
        with csvfile.open() as f:
            rows = list(csv.DictReader(f))
        jumps = [int(r["tick"]) - 1 for r in rows if r["jump"] == "1"]
        expected = [t for t, a in zip(shot["ticks"], shot["actions"], strict=True) if a]
        if jumps != expected or len(rows) != shot["length"] + 1:
            raise RuntimeError("C++ replay diverged")
        report["cpp_jump_ticks"] = jumps
    (folder / "results.json").write_text(json.dumps(report, indent=2))
    print({k: v for k, v in report.items() if k != "heldout_seeds"})


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, default=HERE.parent / "build" / "studio-agent")
    parser.add_argument("--out", type=Path, default=HERE / "output")
    parser.add_argument("--demos", type=Path)
    args = parser.parse_args()
    train(Simulator(args.build), args.out, args.demos)

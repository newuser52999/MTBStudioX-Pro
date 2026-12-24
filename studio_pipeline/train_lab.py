"""Train compact combat, racing and navigation actors against the editor DLL."""
import argparse
import ctypes as ct
import json
import math
from pathlib import Path

import numpy as np
import onnx
from onnx import TensorProto, helper, numpy_helper
import onnxruntime as ort
import torch
from torch import nn

from train import Simulator
from demonstrations import load_examples

MODES = ("combat", "racing", "npc")
DEMO = 271828
TEST = range(70000, 70128)
VALIDATION = range(30000, 30032)


def expert(mode, s):
    if mode == "combat":
        # Guard a telegraphed contact, close the gap and punish during recovery.
        if s[2] and s[0] < 0.5:
            return (0, 1, 0)
        if s[7] and s[4]:
            return (0, 0, 1)
        return (1, 0, 0)
    if mode == "racing":
        steer = 0.52 * s[0] + 1.5 * s[1] + 1.6 * s[2]
        pedal = 4 * (min(s[4], s[5]) - s[3])
        return (max(-1, min(1, steer)), max(-1, min(1, pedal)), 0)
    dx, dy = s[0] * 6, s[1] * 5
    length = max(math.hypot(dx, dy), 0.01)
    return (dx / length, dy / length, 0)


class World:
    def __init__(self, build, mode):
        self.mode = mode
        self.index = MODES.index(mode) + 1
        self.dll = Simulator(build).lib
        ptr, num, floats = ct.c_void_p, ct.c_int, ct.POINTER(ct.c_float)
        for name, args, result in [
            ("lab_begin", [num, ct.c_uint32], ptr),
            ("lab_end", [ptr], None),
            ("lab_state", [ptr, floats], None),
            ("lab_step", [ptr, floats], num),
            ("lab_evaluate", [num, ct.c_char_p, ct.c_uint32], num),
        ]:
            fn = getattr(self.dll, name)
            fn.argtypes = args
            fn.restype = result

    def episode(self, seed, policy, examples=None):
        game = self.dll.lab_begin(self.index, seed)
        if not game:
            raise MemoryError("Could not create scenario")
        state = (ct.c_float * 8)()
        try:
            for step in range(1, 116):
                self.dll.lab_state(game, state)
                s = list(state)
                if examples is not None:
                    examples.append((s, expert(self.mode, s)))
                action = (ct.c_float * 3)(*policy(s))
                status = self.dll.lab_step(game, action)
                if status == -2:
                    raise RuntimeError("Native simulation error")
                if status:
                    return step if status == 1 else -1
            raise RuntimeError("Episode exceeded its decision budget")
        finally:
            self.dll.lab_end(game)


def actor(model):
    w, b, v, c = [p.detach().numpy().copy() for p in model.parameters()]
    return lambda s: v @ np.tanh(w @ np.asarray(s, np.float32) + b) + c


def score(world, policy, seeds):
    return sum(world.episode(seed, policy) > 0 for seed in seeds)


def fit(world, model, examples, optimizer):
    for round_id in range(3):
        # Aggregate expert corrections on visited states after the initial demonstrations.
        policy = actor(model) if round_id else lambda s: expert(world.mode, s)
        start = 1000 + round_id * 256
        for seed in range(start, start + (64 if round_id else 192)):
            world.episode(seed, policy, examples)
        states, targets = (torch.tensor(batch, dtype=torch.float32) for batch in zip(*examples))
        for _ in range(18):
            for idx in torch.randperm(len(states)).split(512):
                prediction = model(states[idx])
                if world.mode == "combat":
                    loss = nn.functional.cross_entropy(prediction, targets[idx].argmax(dim=1))
                else:
                    loss = nn.functional.mse_loss(prediction, targets[idx])
                optimizer.zero_grad()
                loss.backward()
                optimizer.step()
        yield score(world, actor(model), VALIDATION), states, targets


def export(model, mode, folder):
    # One set of float32 tensors for both ONNX and the editor's 8-24-3 evaluator.
    tensors = [p.detach().numpy() for p in model.parameters()]
    names = ["w1", "b1", "w2", "b2"]
    graph = helper.make_graph([
        helper.make_node("Gemm", ["state", "w1", "b1"], ["z"], transB=1),
        helper.make_node("Tanh", ["z"], ["h"]),
        helper.make_node("Gemm", ["h", "w2", "b2"], ["action"], transB=1),
    ], mode, [helper.make_tensor_value_info("state", TensorProto.FLOAT, [None, 8])],
        [helper.make_tensor_value_info("action", TensorProto.FLOAT, [None, 3])],
        [numpy_helper.from_array(t, n) for n, t in zip(names, tensors, strict=True)])
    net = helper.make_model(graph, opset_imports=[helper.make_opsetid("", 17)], ir_version=9)
    onnx.checker.check_model(net)
    onnx.save(net, folder / f"{mode}.onnx")
    weights = np.concatenate([t.flatten() for t in tensors])
    if weights.size != 291 or not np.isfinite(weights).all() or np.abs(weights).max() > 100:
        raise ValueError("Invalid policy weights")
    values = [format(float(w), ".9e") for w in weights]
    (folder / f"{mode}.mtb").write_text(
        f"MTBLAB1 {mode}\n" + "\n".join(values) + "\n", encoding="ascii")
    (folder / f"{mode}.inc").write_text(
        "".join("    " + ", ".join(v+"f" for v in values[i:i+6]) + ",\n"
                for i in range(0, len(values), 6)), encoding="ascii")
    opts = ort.SessionOptions()
    opts.intra_op_num_threads = 1
    return ort.InferenceSession(net.SerializeToString(), opts, providers=["CPUExecutionProvider"])


def train(mode, build, folder, recordings=None):
    folder.mkdir(exist_ok=True, parents=True)
    world = World(build, mode)
    torch.manual_seed(417 + world.index)
    model = nn.Sequential(nn.Linear(8, 24), nn.Tanh(), nn.Linear(24, 3))
    initial = actor(model)
    human = load_examples(recordings, mode, world)
    examples = [pair for _, pairs in human for pair in pairs]
    human_count = len(examples)
    validation = []
    optimizer = torch.optim.Adam(model.parameters(), lr=.012)
    for passed, states, targets in fit(world, model, examples, optimizer):
        if not validation or passed >= max(validation):
            chosen = {k: v.detach().clone() for k, v in model.state_dict().items()}
        validation.append(passed)
    model.load_state_dict(chosen)
    model.eval()
    session = export(model, mode, folder)
    inputs = states[::13]
    delta = float(np.max(np.abs(session.run(None, {"state": inputs.numpy()})[0]
                                - model(inputs).detach().numpy())))
    if not math.isfinite(delta) or delta > 1e-4:
        raise ValueError("ONNX output mismatch")

    def deployed(s):
        return session.run(None, {"state": np.asarray([s], np.float32)})[0][0]

    candidate = str((folder / f"{mode}.mtb").resolve()).encode("utf-8")
    results = []
    for seed in [*TEST, DEMO]:
        expected = world.episode(seed, deployed)
        native = world.dll.lab_evaluate(world.index, candidate, seed)
        results.append([seed, expected, native])
    successes = sum(r[1] > 0 for r in results[:-1])
    matches = sum(r[1] == r[2] for r in results)
    report = dict(task=mode, tick_hz=120, decision_interval=12, training_episodes=320 + len(human),
                  human_runs=len(human), human_decisions=human_count,
                  decision_pairs=len(examples), validation_per_32=validation,
                  untrained=score(world, initial, TEST), heldout=dict(successes=successes, attempts=len(TEST)),
                  editor_matches=matches, demo_decisions=results[-1][1], onnx_max_abs_error=delta)
    print(json.dumps(report), flush=True)
    (folder / "results.json").write_text(json.dumps(report, indent=2))
    (folder / "evaluation.json").write_text(json.dumps(results))
    np.savez_compressed(folder / "examples.npz", states=states.numpy(), actions=targets.numpy())
    if successes < 115 or matches != len(results) or results[-1][1] < 1:
        raise RuntimeError("Candidate rejected. See results.json and evaluation.json.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--task", choices=MODES, required=True)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--demos", type=Path)
    args = parser.parse_args()
    train(args.task, args.build, args.out, args.demos)

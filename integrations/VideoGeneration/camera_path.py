"""Original world-to-camera paths for the VideoX-Fun pose file format."""
import math

MOVES = ("Pan left", "Pan right", "Tilt up", "Tilt down", "Dolly in", "Dolly out")


def trajectory(move, frames):
    if move not in MOVES or frames not in (49, 81):
        raise ValueError("Select a camera move and 49 or 81 frames.")
    # Leading header line, then index, normalized intrinsics, two zeros and
    # a row-major 3x4 world-to-camera transform per frame.
    lines = [""]
    for i in range(frames):
        t = i / (frames - 1)
        progress = t * t * (3 - 2 * t)
        angle = math.radians(20) * progress
        yaw = {"Pan left": angle, "Pan right": -angle}.get(move, 0)
        pitch = {"Tilt up": -angle, "Tilt down": angle}.get(move, 0)
        z = {"Dolly in": -progress, "Dolly out": progress}.get(move, 0)
        c, s = math.cos(yaw), math.sin(yaw)
        u, v = math.cos(pitch), math.sin(pitch)
        transform = [c, 0, s, 0, v*s, u, -v*c, 0, -u*s, v, u*c, z]
        row = [i, 0.55, 0.55 * 832 / 480, 0.5, 0.5, 0, 0, *transform]
        lines.append(" ".join(f"{value:.10g}" for value in row))
    return "\n".join(lines) + "\n"

"""Oddworld-inspired 120 Hz mechanics reference.

Configurable research model, not recovered proprietary source or verified
exact game-balance data. Kept as a Python cross-check for the C++20 reference.
"""
from dataclasses import dataclass, field
from enum import Enum, auto
from math import isfinite, floor
from typing import List

HZ = 120.0
DT = 1.0 / HZ
CELLS = 32


class AbeMove(Enum):
    SNEAK = auto()
    WALK = auto()
    RUN = auto()
    ROLL = auto()
    CHANT = auto()


class Emotion(Enum):
    NORMAL = auto()
    ANGRY = auto()
    DEPRESSED = auto()
    WIRED = auto()
    SICK = auto()


@dataclass
class ThermalConfig:
    ambient: float = 20.0
    diffusivity: float = 4.5
    brew_heat_rate: float = 420.0
    base_burn_rate: float = 180.0
    cooling_rate: float = 0.65
    evaporation_rate: float = 0.04
    ignition: float = 160.0
    fuel_min: float = 0.01
    brew_scale: float = 1.0


@dataclass
class ThermalField:
    wet: List[float] = field(default_factory=lambda: [0.0] * CELLS)
    temp: List[float] = field(default_factory=lambda: [20.0] * CELLS)
    burning: List[bool] = field(default_factory=lambda: [False] * CELLS)

    def coat(self, first: int, last: int) -> None:
        if not (0 <= first <= last < CELLS):
            raise ValueError("invalid thermal segment range")
        for i in range(first, last + 1):
            self.wet[i] = 1.0

    def extinguish(self, center: int, radius: int, bottles: int,
                   ambient: float = 20.0):
        if not 0 <= center < CELLS or radius < 0 or bottles <= 0:
            raise ValueError("invalid water-bottle request")
        lo, hi = max(0, center - radius), min(CELLS - 1, center + radius)
        for i in range(lo, hi + 1):
            self.wet[i], self.temp[i], self.burning[i] = 0.0, ambient, False
        return bottles - 1

    def step(self, cfg: ThermalConfig = ThermalConfig(), dt: float = DT) -> None:
        values = (dt, cfg.ambient, cfg.diffusivity, cfg.brew_heat_rate,
                  cfg.base_burn_rate, cfg.cooling_rate, cfg.evaporation_rate,
                  cfg.ignition, cfg.fuel_min, cfg.brew_scale)
        if not all(isfinite(v) for v in values) or dt <= 0:
            raise ValueError("non-finite or non-positive simulation input")
        if min(cfg.diffusivity, cfg.brew_heat_rate, cfg.base_burn_rate,
               cfg.cooling_rate, cfg.evaporation_rate, cfg.fuel_min) < 0:
            raise ValueError("negative thermal coefficient")
        if cfg.diffusivity * dt > 0.5:
            raise ValueError("explicit diffusion stability bound exceeded")

        next_temp = self.temp.copy()
        next_burning = self.burning.copy()
        for i in range(CELLS):
            self.wet[i] = max(0.0, self.wet[i] - cfg.evaporation_rate * dt)
            left = self.temp[i - 1] if i else self.temp[i]
            right = self.temp[i + 1] if i + 1 < CELLS else self.temp[i]
            diffusion = cfg.diffusivity * (left + right - 2.0 * self.temp[i])
            combustion = (cfg.base_burn_rate +
                          cfg.brew_heat_rate * cfg.brew_scale * self.wet[i]) if self.burning[i] else 0.0
            cooling = cfg.cooling_rate * (self.temp[i] - cfg.ambient)
            next_temp[i] = max(cfg.ambient,
                               self.temp[i] + (diffusion + combustion - cooling) * dt)
            if not self.burning[i] and next_temp[i] >= cfg.ignition and self.wet[i] > cfg.fuel_min:
                next_burning[i] = True
            if self.burning[i] and self.wet[i] <= cfg.fuel_min:
                next_burning[i] = False
        self.temp, self.burning = next_temp, next_burning


@dataclass
class Quarma:
    total: int
    saved: int
    killed: int

    def valid(self) -> bool:
        return self.total > 0 and 0 <= self.saved <= self.total and 0 <= self.killed <= self.total

    def score(self) -> float:
        if not self.valid():
            return 0.0
        return max(0.0, min(1.0, (self.saved - 0.5 * self.killed) / self.total))

    def good_ending(self, threshold: float = 0.5) -> bool:
        return self.valid() and isfinite(threshold) and 0.0 <= threshold <= 1.0 and self.score() >= threshold


@dataclass
class Abe:
    x: float = 0.0
    y: float = 0.0
    vy: float = 0.0
    grounded: bool = True
    slig_awake: bool = False
    slig_possessed: bool = False
    chant_radius: float = 0.0
    emotion: Emotion = Emotion.NORMAL


def step_abe(abe: Abe, move: AbeMove, slig_x: float, jump: bool = False,
             released: bool = False, apology: bool = False, dt: float = DT) -> None:
    if not all(isfinite(v) for v in (abe.x, abe.y, abe.vy, slig_x, dt)) or dt <= 0:
        raise ValueError("invalid movement input")
    speeds = {AbeMove.SNEAK: (45.0, 0.0), AbeMove.WALK: (110.0, 35.0),
              AbeMove.RUN: (230.0, 95.0), AbeMove.ROLL: (260.0, 55.0),
              AbeMove.CHANT: (0.0, 15.0)}
    speed, noise = speeds[move]
    abe.x += speed * dt
    if jump and abe.grounded:
        abe.vy, abe.grounded = 340.0, False
    if not abe.grounded:
        abe.vy -= 820.0 * dt
        if released and abe.vy > 0:
            abe.vy *= 0.5
        abe.y += abe.vy * dt
        if abe.y <= 0:
            abe.y, abe.vy, abe.grounded = 0.0, 0.0, True
    distance_tiles = max(1.0, abs(slig_x - abe.x) / 25.0)
    if not abe.slig_awake and noise / distance_tiles >= 12.0:
        abe.slig_awake = True
    if apology and abe.emotion in (Emotion.ANGRY, Emotion.DEPRESSED):
        abe.emotion = Emotion.NORMAL
    if move is AbeMove.CHANT:
        abe.chant_radius = min(180.0, abe.chant_radius + 140.0 * dt)
        if abs(slig_x - abe.x) <= abe.chant_radius:
            abe.slig_possessed = True
    else:
        abe.chant_radius = max(0.0, abe.chant_radius - 220.0 * dt)


def snap_to_grid(x: float, grid: float = 25.0) -> float:
    if not isfinite(x) or not isfinite(grid) or grid <= 0:
        raise ValueError("invalid grid coordinate")
    return floor(x / grid + 0.5) * grid


def self_test() -> None:
    fire = ThermalField()
    fire.coat(4, 18)
    fire.burning[4], fire.temp[4] = True, 350.0
    water = 2
    cfg = ThermalConfig()
    for tick in range(600):
        if tick == 180:
            water = fire.extinguish(14, 2, water, cfg.ambient)
        fire.step(cfg)

    abe = Abe(emotion=Emotion.DEPRESSED)
    for tick in range(480):
        step_abe(abe, AbeMove.SNEAK if tick < 240 else AbeMove.CHANT,
                 320.0, apology=(tick == 230))
    q = Quarma(total=299, saved=215, killed=12)
    assert q.valid() and q.good_ending()
    assert not Quarma(0, 0, 0).valid()
    assert snap_to_grid(37.5) == 50.0
    assert water == 1
    print(f"Quarma={q.score() * 100:.2f}% good={q.good_ending()} "
          f"Slig awake={abe.slig_awake} possessed={abe.slig_possessed} "
          f"peak temperature={max(fire.temp):.1f} C")


if __name__ == "__main__":
    self_test()

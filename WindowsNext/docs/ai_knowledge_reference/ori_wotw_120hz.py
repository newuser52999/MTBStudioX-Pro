"""Ori-inspired 120 Hz movement/combat model; configurable, not original game code."""
from dataclasses import dataclass
from math import floor, hypot, isfinite
DT = 1.0 / 120.0

@dataclass
class V2:
    x: float = 0.0
    y: float = 0.0
    def __add__(self, b): return V2(self.x+b.x, self.y+b.y)
    def __sub__(self, b): return V2(self.x-b.x, self.y-b.y)
    def scale(self, s): return V2(self.x*s, self.y*s)
    def length(self): return hypot(self.x, self.y)

@dataclass
class Player:
    pos: V2 = None
    vel: V2 = None
    grounded: bool = True
    air_jumps: int = 1
    air_dashes: int = 1
    energy: float = 4.0
    life: float = 80.0
    def __post_init__(self):
        self.pos = self.pos or V2()
        self.vel = self.vel or V2()

@dataclass
class Shards:
    damage_bonus: float = 0.0
    incoming_damage_bonus: float = 0.0
    flying_bonus: float = 0.0
    melee_energy_bonus: float = 0.0

def _finite(*values):
    return all(isfinite(v) for v in values)

def step(p, axis, jump=False, released=False, dt=DT):
    if not _finite(axis, dt, p.pos.x, p.pos.y, p.vel.x, p.vel.y, p.energy, p.life):
        raise ValueError("non-finite simulation input")
    if not -1.0 <= axis <= 1.0 or not 0.0 < dt <= 0.05:
        raise ValueError("axis or timestep outside supported bounds")
    target = axis * 11.5
    accel = (85.0 if p.grounded else 58.0) * dt
    p.vel.x = min(target, p.vel.x+accel) if p.vel.x < target else max(target, p.vel.x-accel)
    if jump and p.grounded:
        p.vel.y, p.grounded = 16.5, False
    elif jump and p.air_jumps:
        p.vel.y, p.air_jumps = 15.0, p.air_jumps-1
    if not p.grounded:
        if released and p.vel.y > 0:
            p.vel.y = min(p.vel.y*0.5, p.vel.y)
        if abs(p.vel.y) <= 2.2:
            p.vel.y -= 36.0*0.45*dt
        elif p.vel.y > 0:
            p.vel.y -= 36.0*dt
        else:
            p.vel.y = max(-26.0, p.vel.y-52.0*dt)
    p.pos = p.pos + p.vel.scale(dt)
    if p.pos.y <= 0 and p.vel.y <= 0:
        p.pos.y, p.vel.y, p.grounded = 0.0, 0.0, True
        p.air_jumps = p.air_dashes = 1

def bash(p, target, aim):
    length = aim.length()
    if not _finite(length, target.x, target.y) or length < 1e-9:
        raise ValueError("invalid Bash vector")
    u = aim.scale(1.0/length)
    p.vel, target.x, target.y = u.scale(23.5), -u.x*12.0, -u.y*12.0
    p.grounded = False
    p.air_jumps = p.air_dashes = 1

def launch(p, direction):
    length = direction.length()
    if length < 1e-9 or p.energy < 1.0:
        return False
    p.energy -= 1.0
    p.vel = direction.scale(20.0/length)
    p.grounded = False
    return True

def grapple(p, anchor, detach=False, dt=DT):
    delta = anchor-p.pos
    dist = delta.length()
    if detach:
        p.vel.y = max(p.vel.y, 5.0)
        p.grounded = False
        return
    if dist > 1e-9:
        p.pos = p.pos + delta.scale(min(dist,18.0*dt)/dist)

def damage(base, combo, shards=Shards(), crit=1.0, flying=False):
    if not _finite(base, combo, crit, shards.damage_bonus, shards.flying_bonus) or min(base,combo,crit)<0:
        raise ValueError("invalid damage input")
    return floor(base*combo*max(0.0,1.0+shards.damage_bonus+
                               (shards.flying_bonus if flying else 0.0))*crit)

def self_test():
    p, target, hp = Player(), V2(), 1800.0
    peak = 0.0
    shards = Shards()
    for tick in range(360):
        step(p,1.0,jump=(tick==10))
        if tick==75: bash(p,target,V2(0.5,0.8660254037844386))
        peak=max(peak,p.pos.y)
        if tick in (120,145,175):
            hp=max(0.0,hp-damage(28.0,1.45 if tick==175 else 1.0))
            p.energy=min(10.0,p.energy+0.65)
        if tick==200 and p.energy>=2.0:
            p.energy-=2.0
            hp=max(0.0,hp-damage(165.0,1.0,shards))
    healer=Player(energy=2.0)
    healer.energy-=1.0
    healer.life=min(120.0,healer.life+3.0)
    assert healer.life==83.0
    assert damage(28,1.45,Shards(damage_bonus=.35))==54
    assert peak>=0 and hp>=0 and target.length()>0
    print(f"PeakY={peak:.3f}; target impulse={target.length():.3f}; bossHP={hp:.0f}; energy={p.energy:.2f}")

if __name__ == "__main__":
    self_test()

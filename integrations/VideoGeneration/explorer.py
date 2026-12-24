"""Articulated pressure suit, fitted in bind space to the MTB humanoid."""
from functools import lru_cache
import json
from pathlib import Path
import subprocess
import sys
import numpy as np

PALETTES = {
    "ember": ("ff5624", "ffe7bc", "70faff"),
    "polar": ("e2eee9", "e9501d", "82ffff"),
    "lagoon": ("09999d", "ffb338", "f0ffff"),
}
BRIDGE = Path(__file__).resolve().parent / "build-motion" / (
    "character_motion.exe" if sys.platform == "win32" else "character_motion")


def motion(height, build, legs, frames, speed, gait):
    if not BRIDGE.is_file():
        raise FileNotFoundError("Build the character runtime with build_motion.py first.")
    run = subprocess.run([BRIDGE, *map(str, (height, build, legs, frames, speed, gait))],
                         capture_output=True, timeout=30)
    if run.returncode:
        raise ValueError(run.stderr.decode(errors="replace") or "Invalid character recipe.")
    clip = json.loads(run.stdout)
    pose = np.asarray(clip["poses"], dtype=float)
    if (clip["fps"] != 24 or pose.shape != (frames+1, len(clip["rig"]), 7)
            or not np.isfinite(pose).all()
            or not np.allclose(np.linalg.norm(pose[:, :, 3:], axis=2), 1)):
        raise ValueError("Invalid motion data.")
    return clip["rig"], pose


def rotations(q):
    """Vectorized unit XYZW quaternion to world rotation."""
    x, y, z, w = np.moveaxis(q, -1, 0)
    return np.stack([1-2*(y*y+z*z), 2*(x*y-w*z), 2*(x*z+w*y),
                     2*(x*y+w*z), 1-2*(x*x+z*z), 2*(y*z-w*x),
                     2*(x*z-w*y), 2*(y*z+w*x), 1-2*(x*x+y*y)], -1).reshape(*q.shape[:-1], 3, 3)


def linear(rgb):
    s = np.array(list(bytes.fromhex(rgb))) / 255
    return np.where(s <= .04045, s/12.92, ((s+.055)/1.055)**2.4)


@lru_cache
def shell(power, rings, sides):
    """Superellipsoid with analytic gradient normals and single pole vertices."""
    lat, lon = np.mgrid[1:rings, 0:sides]
    a = (lat.ravel()/rings-.5)*np.pi
    b = lon.ravel()*2*np.pi/sides
    v = np.stack([np.cos(a)*np.cos(b), np.sin(a), np.cos(a)*np.sin(b)], 1)
    v = np.vstack([[0, -1, 0], v, [0, 1, 0]])
    v[np.abs(v) < 1e-12] = 0
    i = np.arange(sides)+1
    j = np.roll(i, -1)
    triangles = []
    for k in range(rings-2):
        u, t = i+k*sides, j+k*sides
        triangles.extend([(u, u+sides, t), (t, u+sides, t+sides)])
    last = len(v)-1
    triangles.extend([(i*0, i, j), (i+last-sides-1, i*0+last, j+last-sides-1)])
    return (np.sign(v)*abs(v)**power, np.sign(v)*abs(v)**(2-power),
            np.array(triangles).transpose(0, 2, 1).reshape(-1, 3))


def suit(rig, palette):
    primary, trim, light = PALETTES[palette]
    seal, dark, metal, glass = "172031", "303e4b", "87929a", "071427"
    joints = {j[0]: i for i, j in enumerate(rig)}
    bind = np.array([j[2:] for j in rig])
    scale = bind[joints["head"], 1]/1.728
    p = {name: bind[i]/scale for name, i in joints.items()}
    wide = p["right_shoulder"][0]/.252
    hip = p["right_hip"][0]
    parts, faces = [], []
    count = 0

    def add(joint, offset, size, color, power=.65, basis=None, quality=1):
        nonlocal count
        v, n, tri = shell(power, 10*quality, 16*quality)
        v, n = v*size, n/size
        if basis is not None:
            v, n = v@basis.T, n@basis.T
        n /= np.linalg.norm(n, axis=1, keepdims=True)
        center = p[joint]+offset
        attributes = [*linear(color), joints[joint], float(color == glass), float(color == light)]
        parts.append(np.column_stack([(v+center)*scale, n, np.tile(attributes, (len(v), 1))]))
        faces.append(tri+count)
        count += len(v)

    # The long axis follows the bone in its diagonal rest pose. A rigid
    # attachment keeps cuff and panel edges intact as the elbow folds.
    def segment(a, b, start, end, radius, color, power=.55):
        delta = p[b]-p[a]
        length = np.linalg.norm(delta)
        y = delta/length
        z = np.array([0, 0, 1])
        basis = np.column_stack([np.cross(y, z), y, z])
        add(a, delta*((start+end)/2), (radius, length*(end-start)/2, radius),
            color, power, basis)

    add("pelvis", (0, .015, 0), (hip+.084, .148, .145), dark)
    segment("pelvis", "spine", .07, .98, .155*wide, seal)
    add("pelvis", (0, .114, 0), (hip+.086, .047, .16), seal, .4)
    add("pelvis", (0, .114, .16), (.072, .033, .017), metal, .35)
    add("chest", (0, -.116, 0), (.222*wide, .205, .158), primary, .63, quality=2)
    add("chest", (0, .012, 0), (.222*wide, .078, .161), trim)
    add("chest", (0, -.123, .156), (.11, .085, .034), seal, .33)
    add("chest", (0, -.108, .19), (.078, .018, .006), light, .35)
    for x in (-.052, 0, .052):
        add("chest", (x, -.158, .19), (.017, .01, .007), trim, .4)
    add("chest", (0, -.07, -.178), (.192*wide, .293, .106), dark, .38)
    add("chest", (0, -.06, -.26), (.163*wide, .25, .055), trim, .4)
    for y in (-.22, -.17, -.12):
        add("chest", (0, y, -.315), (.113*wide, .013, .006), seal, .4)
    add("neck", (0, -.025, 0), (.192, .072, .187), seal, .52)
    add("neck", (0, -.017, 0), (.201, .029, .195), metal, .52)
    add("head", (0, 0, 0), (.228, .224, .217), trim, .86, quality=3)
    add("head", (0, 0, .095), (.226, .171, .155), seal, .77, quality=3)
    add("head", (0, 0, .11), (.216, .153, .158), glass, .8, quality=3)
    for side, sign in (("left_", -1), ("right_", 1)):
        for x, r, c in ((.22, .102, dark), (.24, .082, primary), (.257, .044, trim)):
            add("head", (sign*x, 0, -.016), (.02, r, r), c, .85)
        shoulder, elbow, wrist, hand, thigh, knee, foot = (
            side+s for s in ("shoulder", "elbow", "wrist", "hand", "hip", "knee", "foot"))
        add(shoulder, (0, 0, 0), (.111, .115, .12), dark)
        segment(shoulder, elbow, -.1, .92, .096, primary)
        segment(shoulder, elbow, .17, .35, .099, trim)
        add(elbow, (0, 0, 0), (.08, .083, .08), seal)
        segment(elbow, wrist, .08, 1, .084, primary)
        segment(elbow, wrist, .68, .92, .087, metal)
        segment(wrist, hand, -.26, .53, .073, seal)
        segment(wrist, hand, .32, 1.46, .078, dark, .8)
        add(hand, (0, .009, .067), (.043, .056, .04), seal)
        segment(thigh, knee, -.14, 1.04, .105*wide, primary)
        segment(thigh, knee, .66, .78, .107*wide, dark)
        add(knee, (0, 0, .012), (.098*wide, .098, .107), seal)
        add(knee, (0, 0, .084), (.085*wide, .081, .046), dark)
        ankle = side+"ankle"
        segment(knee, ankle, .11, .92, .094*wide, primary)
        segment(knee, ankle, .32, .44, .097*wide, trim)
        segment(knee, ankle, .7, 1.16, .098*wide, seal)
        radius = p[thigh][1]*.12
        # Keep the toe lever proportional to swing clearance on shorter rigs.
        boot = min(1., p[thigh][1]/.918)
        add(foot, (0, 0, .045*boot), (.099*wide, .092, .162*boot), dark, .5)
        add(foot, (0, .021-radius, .045*boot), (.102*wide, .021, .168*boot), seal, .33)
    return np.vstack(parts).astype('f4'), np.vstack(faces).astype('u4')

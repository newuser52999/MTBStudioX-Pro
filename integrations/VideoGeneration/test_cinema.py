import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest

import numpy as np
from PIL import Image
from character_glb import encode
from cinema import SHOTS, camera
from direct import DEFAULTS, create, export, load_recipe, plan
from explorer import motion, rotations
from generate import publish


class CinemaTests(unittest.TestCase):
    def test_reject_bad_projects(self):
        for changes in (dict(shots="wide:0"), dict(shots="wide:360,reveal:361"),
                        dict(shots="hero:20"), dict(shots="track:1"),
                        dict(shots="wide:2,"), dict(quality="8k"), dict(legs=.7),
                        dict(speed=float("nan")), dict(height=True), dict(name="  ")):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                plan({**DEFAULTS, **changes})
        with self.assertRaises(ValueError):
            motion(1.8, 1, .51, 721, 1., "run")

    def test_journey_uses_one_clock_across_cuts(self):
        _, poses, _ = create(plan(DEFAULTS))
        _, recut, _ = create(plan(dict(DEFAULTS, shots="reveal:216")))
        np.testing.assert_array_equal(poses, recut)
        travel = np.diff(poses[:, 0, 2])*24
        np.testing.assert_allclose(travel[:24], 0, atol=1e-10)
        np.testing.assert_allclose(travel[-12:], 0, atol=1e-10)
        self.assertGreater(travel.max(), 2.)
        self.assertGreaterEqual(travel.min(), -1e-10)

    def test_camera_and_cuts(self):
        job = plan(DEFAULTS)
        self.assertEqual([s["start"] for s in job["shots"]], [0, 72, 120])
        for shot in SHOTS:
            for u in np.linspace(0, 1, 21):
                eye, vp = camera(shot, u, 4, 1., 16/9)
                self.assertLess(eye[0], 0)  # preserve screen direction
                for y in ([1.76, 2.05] if shot == "portrait" else [0, 2.05]):
                    x, y, z, w = vp @ [0, y, 4, 1]
                    self.assertTrue(w > 0 and max(abs(x), abs(y), abs(z)) < w)

    def test_suit_winding_and_contact(self):
        for gait, ratio in (("walk", .46), ("run", .54)):
            rig, pose, (v, tri) = create(plan(dict(DEFAULTS, gait=gait, legs=ratio, speed=1.13)))
            a, b, c = v[tri, :3].transpose(1, 0, 2)
            winding = (np.cross(b-a, c-a)*v[tri[:, 0], 3:6]).sum(axis=1)
            self.assertTrue((winding > 0).all())
            for i, j in enumerate(rig):
                if not j[0].endswith("_foot"):
                    continue
                pts = v[v[:, 9] == i, :3] - j[2:]
                world = rotations(pose[:, i, 3:]) @ pts.T + pose[:, i, :3, None]
                soles = world[:, 1].min(axis=1)
                self.assertGreaterEqual(soles.min(), -1e-6)
                self.assertGreater((soles < 1e-6).sum(), 30)
                self.assertGreater(soles.max(), .05)

    def test_decode_animated_glb_against_native_world_pose(self):
        job = plan(dict(DEFAULTS, name='Pilot "A"', gait="run", shots="track:32"))
        rig, pose, mesh = create(job)
        glb = encode(rig, pose, mesh, job["recipe"]["name"], job["fps"])
        magic, version, length, size, chunk = struct.unpack_from('<4sIII4s', glb)
        self.assertEqual((magic, version, length, chunk), (b'glTF', 2, len(glb), b'JSON'))
        doc = json.loads(glb[20:20+size])

        def read(index):
            a = doc["accessors"][index]
            v = doc["bufferViews"][a["bufferView"]]
            return np.frombuffer(glb, '<f4', v["byteLength"]//4,
                                 28+size+v["byteOffset"]).reshape(a["count"], -1)

        anim = doc["animations"][0]
        self.assertEqual(anim["name"], job["recipe"]["name"])
        local = np.tile(np.eye(4), (len(pose), len(rig), 1, 1))
        for i in range(len(rig)):
            local[:, i, :3, 3] = doc["nodes"][i]["translation"]
        for ch in anim["channels"]:
            sampler = anim["samplers"][ch["sampler"]]
            np.testing.assert_allclose(read(sampler["input"]).ravel(), np.arange(33)/24)
            value = read(sampler["output"])
            i = ch["target"]["node"]
            if ch["target"]["path"] == "translation":
                local[:, i, :3, 3] = value
            else:
                self.assertTrue(((value[1:]*value[:-1]).sum(axis=1) >= 0).all())
                local[:, i, :3, :3] = rotations(value)
        for i, (_, parent, *_) in enumerate(rig):
            if parent >= 0:
                local[:, i] = local[:, parent] @ local[:, i]
        np.testing.assert_allclose(local[:, :, :3, 3], pose[:, :, :3], atol=1e-6)
        np.testing.assert_allclose(local[:, :, :3, :3], rotations(pose[:, :, 3:]), atol=1e-6)
        inverse = read(doc["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
        np.testing.assert_allclose(inverse[:, :3, 3], -np.array([j[2:] for j in rig]), atol=1e-6)

    def test_export_reload_and_cancel(self):
        recipe = dict(DEFAULTS, quality="draft", shots="wide:3,portrait:4", palette="polar")
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            video = export(root, recipe, progress=lambda text: None)
            record = video.with_name("generation.json")
            self.assertEqual(load_recipe(record), recipe)
            meta = json.loads(record.read_text())
            self.assertEqual(meta["sha256"], hashlib.sha256(video.read_bytes()).hexdigest())
            self.assertEqual(meta["frames"], 7)
            glb = export(root, load_recipe(record), True)
            self.assertEqual(glb.read_bytes(), video.with_name("character.glb").read_bytes())
            self.assertNotEqual(video.parent, glb.parent)
            attempts = iter([False, True])
            with self.assertRaises(InterruptedError):
                export(root, recipe, progress=lambda text: None, cancelled=lambda: next(attempts))
            self.assertEqual(set(root.iterdir()), {video.parent, glb.parent})

    def test_reject_long_and_invalid_streams(self):
        job = plan(dict(DEFAULTS, quality="draft", shots="track:2"))
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for size in [(640, 360), (1, 1)]:
                with self.assertRaises(ValueError):
                    publish(root, job, (Image.new("RGB", size) for _ in range(3)))
            self.assertEqual(list(root.iterdir()), [])


if __name__ == "__main__":
    unittest.main()

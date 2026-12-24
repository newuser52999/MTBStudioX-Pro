"""Offscreen OpenGL director. +Y up, +Z travel, vertical FOV in degrees."""
import math
from pathlib import Path
import sys
import moderngl as gl
import numpy as np
from PIL import Image
from explorer import rotations

SHOTS = {
    # azimuth, camera distance, lens height, target height, FOV, lead
    "wide": ((-114, 7.4, .58, 1.26, 31, 1.6), (-96, 5.3, .92, 1.07, 31, .94)),
    "portrait": ((-44, 1.92, 1.33, 1.54, 37, .16), (-14, 1.58, 1.59, 1.63, 37, .02)),
    "track": ((-87, 3.95, .58, 1.04, 39, .52), (-36, 4.4, .77, 1.06, 37, .34)),
    "reveal": ((-50, 3.71, 1.09, 1.05, 42, .32), (-118, 7.9, .55, 1.42, 32, 1.8)),
}


def unit(v):
    return v/np.linalg.norm(v)


def camera(shot, u, travel, scale, aspect):
    a, b = map(np.asarray, SHOTS[shot])
    # Minimum-jerk interpolation. Zero velocity and acceleration at endpoints.
    pan, distance, y, focus, fov, lead = a+(b-a)*(u**3*(10+u*(-15+6*u)))
    angle = math.radians(pan)
    eye = np.array([math.sin(angle)*distance, y, math.cos(angle)*distance])*scale
    forward = unit(np.array([0., focus, lead])*scale-eye)
    right = unit(np.cross(forward, [0., 1., 0.]))
    up = np.cross(right, forward)
    eye[2] += travel
    view = np.eye(4)
    view[:3, :3] = [right, up, -forward]
    view[:3, 3] = -view[:3, :3] @ eye
    f = 1/math.tan(math.radians(fov)/2)
    near, far = .025, 100.
    projection = np.array([[f/aspect, 0, 0, 0], [0, f, 0, 0],
                           [0, 0, -(far+near)/(far-near), -2*far*near/(far-near)],
                           [0, 0, -1, 0]])
    return eye, projection @ view


class Renderer:
    def __init__(self, rig, mesh, size):
        self.ctx = ctx = gl.create_standalone_context(**({"backend": "egl"} if sys.platform == "linux" else {}))
        self.size = size
        self.bind = np.array([j[2:] for j in rig])
        self.scale = self.bind[5, 1]/1.728
        self.screen = ctx.simple_framebuffer(size, samples=min(4, ctx.max_samples))
        self.output = ctx.simple_framebuffer(size)
        self.shadow = ctx.texture((1024, 1024), 4)
        self.shadow.repeat_x = self.shadow.repeat_y = False
        self.shadow.filter = (gl.NEAREST, gl.NEAREST)
        self.shadow_fb = ctx.framebuffer([self.shadow], ctx.depth_renderbuffer(self.shadow.size))
        self.sun = unit(np.array([.89, .32, .45]))
        vertices, indices = mesh
        source = (Path(__file__).with_name('cinema.glsl')).read_text(encoding="utf8")

        def program(stage):
            def shader(kind):
                return '#version 330\n#define '+stage+'\n#define '+kind+'\n'+source
            return ctx.program(vertex_shader=shader('VERTEX'), fragment_shader=shader('FRAGMENT'))

        self.land = program('LAND')
        self.land_vao = ctx.vertex_array(self.land, [])
        self.actor = program('ACTOR')
        self.cast = program('CAST')
        vbo, ibo = ctx.buffer(vertices.tobytes()), ctx.buffer(indices.tobytes())
        self.actor_vao = ctx.vertex_array(self.actor, [
            (vbo, '3f 3f 3f 1f 2f', 'point', 'normal', 'color', 'joint', 'surface')], ibo)
        self.cast_vao = ctx.vertex_array(self.cast, [(vbo, '3f 24x 1f 8x', 'point', 'joint')], ibo)
        # Tileable scalar field, stable across frames and camera cuts.
        noise = np.random.default_rng(71).integers(0, 256, (256, 256), dtype='u1')
        self.noise = ctx.texture((256, 256), 1, noise.tobytes())
        self.noise.build_mipmaps()
        self.land['field'] = 1
        self.land['shade'] = 0
        self.actor['shade'] = 0
        self.actor['field'] = 1

    def frame(self, pose, shot, u):
        w, h = self.size
        travel = pose[0, 2]
        eye, vp = camera(shot, u, travel, self.scale, w/h)
        matrices = np.tile(np.eye(4), (len(pose), 1, 1))
        matrices[:, :3, :3] = rotations(pose[:, 3:])
        matrices[:, :3, 3] = pose[:, :3]-(matrices[:, :3, :3] @ self.bind[..., None])[..., 0]
        bones = matrices.transpose(0, 2, 1).astype('f4').tobytes()
        for shader in (self.actor, self.cast, self.land):
            shader['sun'] = tuple(self.sun)
        for shader in (self.actor, self.cast):
            shader['bones'].write(bones)
        for shader in (self.cast, self.land, self.actor):
            shader['travel'] = float(travel)
            shader['scale'] = float(self.scale)
        self.ctx.enable(gl.DEPTH_TEST)
        self.shadow_fb.use()
        self.shadow_fb.clear()
        self.cast_vao.render()
        self.ctx.disable(gl.DEPTH_TEST)
        self.screen.use()
        self.screen.clear()
        self.shadow.use(0)
        self.noise.use(1)
        self.land['inverseVP'].write(np.linalg.inv(vp).T.astype('f4').tobytes())
        self.land['eye'] = tuple(eye)
        self.land_vao.render(vertices=3)
        self.ctx.enable(gl.DEPTH_TEST)
        self.actor['vp'].write(vp.T.astype('f4').tobytes())
        self.actor['eye'] = tuple(eye)
        self.actor_vao.render()
        self.ctx.copy_framebuffer(self.output, self.screen)
        return Image.frombytes("RGB", self.size, self.output.read(alignment=1), "raw", "RGB", 0, -1)

    def close(self):
        self.ctx.release()

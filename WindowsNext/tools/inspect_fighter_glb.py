#!/usr/bin/env python3
"""Independent GLB inspector and textured bind-pose renderer.

Reads only the GLB file (no editor code). Checks texture references, UVs,
skin, animation and labels, then software-renders front, side and back PNGs
with the embedded outfit texture, so the views show what an importer gets.
Usage: inspect_fighter_glb.py file.glb out_prefix
"""
import io, json, struct, sys
import numpy as np
from PIL import Image

CT = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

def load(path):
    b = open(path, "rb").read()
    magic, ver, total = struct.unpack_from("<4sII", b, 0)
    assert magic == b"glTF" and ver == 2 and total == len(b), "header"
    jl, jt = struct.unpack_from("<I4s", b, 12); assert jt == b"JSON"
    doc = json.loads(b[20:20 + jl])
    bl, bt = struct.unpack_from("<I4s", b, 20 + jl); assert bt == b"BIN\0"
    return doc, b[28 + jl:28 + jl + bl]

def accessor(doc, binc, i):
    a = doc["accessors"][i]
    n = NC[a["type"]]
    if "bufferView" not in a:
        return np.zeros((a["count"], n), np.float32)
    v = doc["bufferViews"][a["bufferView"]]
    dt = CT[a["componentType"]]
    off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    arr = np.frombuffer(binc, dt, a["count"] * n, off).reshape(a["count"], n)
    if "min" in a:
        assert np.allclose(arr.min(0), a["min"], atol=1e-5) and np.allclose(arr.max(0), a["max"], atol=1e-5), f"min/max {i}"
    return arr

def main(path, prefix):
    doc, binc = load(path)
    out = {"file": path}
    tex_imgs = {}
    for ti, t in enumerate(doc.get("textures", [])):
        img = doc["images"][t["source"]]
        v = doc["bufferViews"][img["bufferView"]]
        data = binc[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
        im = Image.open(io.BytesIO(data)); im.load()
        assert im.format == {"image/png": "PNG", "image/jpeg": "JPEG"}[img["mimeType"]]
        tex_imgs[ti] = np.asarray(im.convert("RGB"), np.float32) / 255
    prims = []
    for p in doc["meshes"][0]["primitives"]:
        m = doc["materials"][p["material"]]
        at = p["attributes"]
        pos = accessor(doc, binc, at["POSITION"])
        cnt = len(pos)
        for k, ai in at.items():
            assert doc["accessors"][ai]["count"] == cnt, f"count {k}"
        idx = accessor(doc, binc, p["indices"]).ravel()
        assert idx.max() < cnt
        w = accessor(doc, binc, at["WEIGHTS_0"]); j = accessor(doc, binc, at["JOINTS_0"])
        assert np.allclose(w.sum(1), 1, atol=1e-4) and j.max() < len(doc["skins"][0]["joints"])
        pbr = m.get("pbrMetallicRoughness", {})
        info = {"material": m["name"], "shading": m.get("extras", {}).get("mtbShading"),
                "triangles": len(idx) // 3, "vertices": cnt,
                "uv": "TEXCOORD_0" in at, "vertex_colour": "COLOR_0" in at,
                "baseColorTexture": pbr.get("baseColorTexture", {}).get("index")}
        if info["uv"]:
            uv = accessor(doc, binc, at["TEXCOORD_0"])
            assert np.isfinite(uv).all()
            info["uv_range"] = [round(float(x), 3) for x in (*uv.min(0), *uv.max(0))]
        if info["baseColorTexture"] is not None:
            assert info["uv"], "texture without UVs"
            assert info["baseColorTexture"] in tex_imgs
        prims.append((info, pos, idx, at, pbr))
    out["primitives"] = [p[0] for p in prims]
    sk = doc["skins"][0]
    out["skin_joints"] = len(sk["joints"])
    ibm = accessor(doc, binc, sk["inverseBindMatrices"])
    assert len(ibm) == len(sk["joints"])
    an = doc["animations"][0]
    times = accessor(doc, binc, an["samplers"][0]["input"]).ravel()
    out["animation"] = {"channels": len(an["channels"]), "keys": len(times),
                        "seconds": round(float(times[-1]), 4),
                        "monotonic": bool((np.diff(times) > 0).all())}
    out["copyright"] = doc["asset"].get("copyright")
    # Bind-pose textured render, orthographic, three views.
    allpos = np.concatenate([p[1] for p in prims])
    lo, hi = allpos.min(0), allpos.max(0)
    W, H = 360, 720
    views = {"front": (0, 2, 1), "side": (2, 0, -1), "back": (0, 2, -1)}
    stats = {}
    for name, (ax, depth, sign) in views.items():
        img = np.full((H, W, 3), 0.12, np.float32); zb = np.full((H, W), -1e9)
        span = max(hi[1] - lo[1], 1e-6) * 1.05
        cx = (lo[ax] + hi[ax]) / 2
        textured_px = 0
        for info, pos, idx, at, pbr in prims:
            sx = ((pos[:, ax] - cx) * (sign if name != "side" else 1) / span) * H + W / 2
            if name == "back": sx = W - sx
            sy = H - ((pos[:, 1] - lo[1]) / span * H + H * .025)
            sz = pos[:, depth] * (sign if name != "back" else -1)
            if name == "back": sz = -pos[:, depth]
            if name == "front": sz = pos[:, depth]
            if name == "side": sz = pos[:, 0]
            nrm = accessor(doc, binc, at["NORMAL"])
            lit_dir = np.array([.3, .5, 1.0]) if name == "front" else (np.array([1, .5, .3]) if name == "side" else np.array([-.3, .5, -1]))
            lit = np.clip(nrm @ (lit_dir / np.linalg.norm(lit_dir)), 0, 1) * .7 + .3
            tex = tex_imgs.get(info["baseColorTexture"]) if info["baseColorTexture"] is not None else None
            uv = accessor(doc, binc, at["TEXCOORD_0"]) if info["uv"] else None
            col = accessor(doc, binc, at["COLOR_0"]) ** (1 / 2.2) if info["vertex_colour"] else None
            for t in idx.reshape(-1, 3):
                xs, ys = sx[t], sy[t]
                x0, x1 = int(max(0, np.floor(xs.min()))), int(min(W - 1, np.ceil(xs.max())))
                y0, y1 = int(max(0, np.floor(ys.min()))), int(min(H - 1, np.ceil(ys.max())))
                if x0 > x1 or y0 > y1: continue
                d = (xs[1] - xs[0]) * (ys[2] - ys[0]) - (xs[2] - xs[0]) * (ys[1] - ys[0])
                if abs(d) < 1e-9: continue
                gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
                b1 = ((gx - xs[0]) * (ys[2] - ys[0]) - (xs[2] - xs[0]) * (gy - ys[0])) / d
                b2 = ((xs[1] - xs[0]) * (gy - ys[0]) - (gx - xs[0]) * (ys[1] - ys[0])) / d
                b0 = 1 - b1 - b2
                inside = (b0 >= 0) & (b1 >= 0) & (b2 >= 0)
                if not inside.any(): continue
                z = b0 * sz[t[0]] + b1 * sz[t[1]] + b2 * sz[t[2]]
                sub = zb[y0:y1 + 1, x0:x1 + 1]
                win = inside & (z > sub)
                if not win.any(): continue
                sub[win] = z[win]
                L = b0 * lit[t[0]] + b1 * lit[t[1]] + b2 * lit[t[2]]
                if tex is not None:
                    u = b0 * uv[t[0], 0] + b1 * uv[t[1], 0] + b2 * uv[t[2], 0]
                    v = b0 * uv[t[0], 1] + b1 * uv[t[1], 1] + b2 * uv[t[2], 1]
                    th, tw = tex.shape[:2]
                    c = tex[(np.floor(v * th).astype(int)) % th, (np.floor(u * tw).astype(int)) % tw]
                    textured_px += int(win.sum())
                elif col is not None:
                    c = (b0[..., None] * col[t[0]] + b1[..., None] * col[t[1]] + b2[..., None] * col[t[2]])
                else:
                    c = np.full(gx.shape + (3,), .7)
                img[y0:y1 + 1, x0:x1 + 1][win] = (c * L[..., None])[win]
        Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).save(f"{prefix}-{name}.png")
        stats[name] = {"covered_px": int((zb > -1e9).sum()), "textured_px_drawn": textured_px}
    out["renders"] = stats
    print(json.dumps(out, indent=1))

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])

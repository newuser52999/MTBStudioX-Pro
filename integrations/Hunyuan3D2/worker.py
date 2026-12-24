"""Single local Hunyuan3D-2mv job. No server or model downloads."""
import argparse
import hashlib
import os
from pathlib import Path
import sys

MODEL = "tencent/Hunyuan3D-2mv"
REVISION = "3a761b539b29fe4ff64714813aa9560fd66f5de0"
CONFIG = "315fd5bf601d1d103130b9fda202f1bd28eda495e68ed1621bc823d5519c5e5b"
WEIGHTS = "d36f5881bcdc56726b73e517cd444c13c60732431622da7268145355c8d38e9c"
VIEWS = ("front", "left", "back", "right")


def checked(path, digest):
    with path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
            raise ValueError(f"Unexpected {path.name}. Check model revision {REVISION}.")
    return str(path)


def inputs(paths):
    from PIL import Image
    images, hashes = {}, {}
    if "front" not in paths or len(paths) < 2 or not paths.keys() <= set(VIEWS):
        raise ValueError("Choose a front image and at least one other view.")
    for view, path in paths.items():
        if not path.is_file() or path.stat().st_size > 32 * 1024**2:
            raise ValueError(f"{view} must be a PNG up to 32 MiB.")
        with Image.open(path, formats=["PNG"]) as source:
            if source.width * source.height > 16_000_000 or source.is_animated:
                raise ValueError(f"Use a single PNG up to 16 MP for {view}.")
            image = source.convert("RGBA")
        if image.getchannel("A").getextrema()[1] == 0:
            raise ValueError(f"Empty {view} view.")
        digest = hashlib.sha256(image.tobytes()).hexdigest()
        if digest in hashes.values():
            raise ValueError("Choose different images for each view.")
        images[view], hashes[view] = image, digest
    return images, hashes


def generate(folder, images):
    config = checked(folder / "config.yaml", CONFIG)
    weights = checked(folder / "model.fp16.safetensors", WEIGHTS)
    import torch
    if not torch.cuda.is_available():
        raise RuntimeError("A CUDA GPU and CUDA-enabled PyTorch are required.")
    from hy3dgen.shapegen import Hunyuan3DDiTFlowMatchingPipeline
    with torch.inference_mode():
        pipeline = Hunyuan3DDiTFlowMatchingPipeline.from_single_file(
            ckpt_path=weights, config_path=config, use_safetensors=True, device="cuda")
        return pipeline(image=images, num_inference_steps=30, octree_resolution=380,
                        num_chunks=20000, generator=torch.manual_seed(12345),
                        output_type="trimesh")[0]


def encode(mesh, hashes):
    import numpy as np
    import trimesh
    v, f = mesh.vertices, mesh.faces
    if not (0 < len(v) <= 2_000_000 and 0 < len(f) <= 4_000_000
            and v.shape[1:] == f.shape[1:] == (3,) and np.isfinite(v).all()
            and np.max(np.abs(v)) <= 100 and np.issubdtype(f.dtype, np.integer)
            and f.min() >= 0 and f.max() < len(v)):
        raise ValueError("Invalid or oversized triangle mesh.")
    # Rebuild geometry only. Do not copy arbitrary materials or file references.
    scene = trimesh.Scene(trimesh.Trimesh(vertices=v, faces=f, process=False))
    scene.metadata.update(model=MODEL, revision=REVISION, checkpoint_sha256=WEIGHTS,
                          license="Tencent Hunyuan 3D 2.0 Community", rgba_sha256=hashes)
    data = scene.export(file_type="glb")
    if len(data) > 128 * 1024**2:
        raise ValueError("Generated GLB exceeds 128 MiB.")
    return data


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--approved-noncommercial", action="store_true", required=True)
    parser.add_argument("--model", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    for view in VIEWS:
        parser.add_argument("--" + view, type=Path)
    args = parser.parse_args()
    os.environ.update(HF_HUB_OFFLINE="1", TRANSFORMERS_OFFLINE="1", HF_HUB_DISABLE_TELEMETRY="1")
    images, hashes = inputs({v: getattr(args, v) for v in VIEWS if getattr(args, v)})
    data = encode(generate(args.model, images), hashes)
    with args.output.open("xb") as stream:
        stream.write(data)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print(f"Generation failed: {exc}", file=sys.stderr)
        sys.exit(1)

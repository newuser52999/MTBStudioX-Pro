"""One local Aero-Ex TRELLIS.2 job, run by the Qt editor in a private folder."""
import argparse
import hashlib
import os
from pathlib import Path
import sys

MODEL = "Aero-Ex/Trellis2-GGUF"
REVISION = "ae55fb267a84194fa10d6d8558cef04b82fd1987"
DINO_REVISION = "33aa61361f167fadf08fa88f312717ba5f482c42"
QUANTS = ("Q4_K_M", "Q5_K_M", "Q6_K", "Q8_0")

# Hashes of the pinned Hugging Face artifacts, including the separate DINOv3 tree.
FILES = {
    "decoders/Stage1/ss_dec_conv3d_16l8_fp16.json": "646781293f1cda74720de85d1cef50a957fb4aebd9a4bd014e454e32f2330ac5",
    "decoders/Stage1/ss_dec_conv3d_16l8_fp16.safetensors": "1c76d4a40519aa2d711cc263a8404105231ac26db31d946bed48b84fee79009a",
    "decoders/Stage2/shape_dec_next_dc_f16c32_fp16.json": "5f1b856dffce79466fb18f5f0eefc08f08c673b24b3c05b20359c0b6d318a209",
    "decoders/Stage2/shape_dec_next_dc_f16c32_fp16.safetensors": "e3b718d3e43e4f8780e9a24ac6fff231811a67e3b058e336e10fe654c911d581",
    "pipeline.json": "222c359ab1ed9bc6735a640a34f95d47f8681b9bc4aaa101bfb80274676253c6",
    "refiner/ss_flow_img_dit_1_3B_64_bf16.json": "6cdfb636854f60ffcadd8c49244169cd449f34c5ccdb55b5ff7c04678f9c399e",
    "refiner/ss_flow_img_dit_1_3B_64_bf16_Q4_K_M.gguf": "67a521fff20c9fb97d87d1a71feea4d3ead17d458eb0bbc86feb4ed87411b9d2",
    "refiner/ss_flow_img_dit_1_3B_64_bf16_Q5_K_M.gguf": "581afa00d375abedb55afde534460b3a91b92a405b6b0511d1f6b03c3bd12028",
    "refiner/ss_flow_img_dit_1_3B_64_bf16_Q6_K.gguf": "7deed041e83dac2f0c3d46e9b9aed0bf5209c2f0998d0221c530e06d953d5b77",
    "refiner/ss_flow_img_dit_1_3B_64_bf16_Q8_0.gguf": "77fe692f2361b82dadcdad202b41118ba5cee18dbd7b4b44900e15bb01f0d88e",
    "shape/slat_flow_img2shape_dit_1_3B_512_bf16.json": "ddbd7a1d34ce9a8e7af2f6ef9ae686d9ab49f69e62dacb98d8409b511cdbd5e2",
    "shape/slat_flow_img2shape_dit_1_3B_512_bf16_Q4_K_M.gguf": "14f8bb3e8a35e7a72dc31bedc5486da4e1c1d129baf13b40f8d3422ed6265f83",
    "shape/slat_flow_img2shape_dit_1_3B_512_bf16_Q5_K_M.gguf": "6f299a092fe92ea973885565b2e5b544911f85fb8628e1d543b67089e4dff675",
    "shape/slat_flow_img2shape_dit_1_3B_512_bf16_Q6_K.gguf": "7a92b7bec4b2184b6c173fdf87fdeeaf8e2efbfbc6c77f7df9a5595930cec565",
    "shape/slat_flow_img2shape_dit_1_3B_512_bf16_Q8_0.gguf": "b4ff432308ef886927b54ad2a42b61126e804f2dd9f3bfa2dfba5a43dc9569db",
    "dinov3/facebook/dinov3-vitl16-pretrain-lvd1689m/config.json": "135ecd23e34a70b6fbed8b083fdecb319b7e3a54e3d849258bbe4ddcf1783bb5",
    "dinov3/facebook/dinov3-vitl16-pretrain-lvd1689m/model.safetensors": "dcb2e45127cccbf1601e5f42fef165eea275c8e5213197e8dcf3f48822718179",
    "dinov3/facebook/dinov3-vitl16-pretrain-lvd1689m/preprocessor_config.json": "960c41d1f3a7778b936365769a2d90550b318a6c0a53a0296957adacfe5e0dd7"
}


def required_files(quant):
    if quant not in QUANTS:
        raise ValueError("Unsupported GGUF quantization")
    return {name: digest for name, digest in FILES.items()
            if not name.endswith(".gguf") or name.endswith(f"_{quant}.gguf")}


def verify_file(root, name, expected):
    path = root / name
    # Aero-Ex resolves flat filenames first. Never let an unchecked copy win.
    if "/" in name and not name.startswith("dinov3/") and (root / path.name).exists():
        raise ValueError(f"Move the conflicting flat file out of Trellis2: {path.name}")
    if not path.is_file():
        if path.is_symlink() or path.exists():
            raise ValueError(f"Expected a regular model file at {path}")
        raise FileNotFoundError(f"Missing model file: {name}")
    with path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
            raise ValueError(f"Unexpected model file {name}. Check the pinned revision.")


def verify(root, quant):
    for name, expected in required_files(quant).items():
        verify_file(root, name, expected)


def prepare(path):
    from PIL import Image
    if not path.is_file() or path.stat().st_size > 32 * 1024**2:
        raise ValueError("Choose a PNG up to 32 MiB.")
    with Image.open(path, formats=["PNG"]) as source:
        if source.width * source.height > 16_000_000 or source.is_animated:
            raise ValueError("Choose a single PNG up to 16 megapixels.")
        rgba = source.convert("RGBA")
    alpha = rgba.getchannel("A")
    lo, hi = alpha.getextrema()
    if lo == 255 or hi == 0:
        raise ValueError("Use a visible subject on a transparent background.")
    # Fit the masked subject inside a square, without loading a background model.
    crop = rgba.crop(alpha.getbbox())
    crop.thumbnail((920, 920), Image.Resampling.LANCZOS)
    side = round(max(crop.size) * 1.1)
    image = Image.new("RGB", (side, side))
    image.paste(crop, ((side-crop.width)//2, (side-crop.height)//2), crop.getchannel("A"))
    return image, hashlib.sha256(rgba.tobytes()).hexdigest()


def run_pipeline(factory, root, image, quant):
    pipe = factory.from_pretrained(str(root), enable_gguf=True, gguf_quant=quant,
                                   keep_models_loaded=False)
    pipe.low_vram = True
    pipe.cuda()
    return pipe.run(image=image, pipeline_type="512", seed=12345, max_views=1,
                    preprocess_image=False, generate_texture_slat=False,
                    use_tiled=True, sampler="euler")[0]


def check_resolution(manager, root, quant):
    """Confirm the runtime will actually use the verified configuration and weights."""
    manager.CURRENT_MODELNAME = "Trellis2"
    for name in required_files(quant):
        if not name.startswith(("decoders/", "refiner/", "shape/")) or not name.endswith(".json"):
            continue
        config = root / name
        gguf = not name.startswith("decoders/")
        weights = config.with_name(f"{config.stem}_{quant}.gguf") if gguf else config.with_suffix(".safetensors")
        cfg, model, actual_gguf = manager.resolve_local_path(
            config.stem, enable_gguf=gguf, gguf_quant=quant)
        if (actual_gguf != gguf or Path(cfg).resolve() != config.resolve()
                or Path(model).resolve() != weights.resolve()):
            raise RuntimeError(f"Unexpected Aero-Ex model selection for {config.stem}. "
                               "Check the extension revision and model layout.")


def load_runtime(comfy, quant):
    import importlib.util
    extension = comfy / "custom_nodes" / "ComfyUI-Trellis2-GGUF"
    root = comfy / "models" / "Trellis2"
    manager_file = extension / "model_manager.py"
    for path in (comfy / "folder_paths.py", manager_file, extension / "trellis2_gguf" / "pipelines" / "__init__.py"):
        if not path.is_file():
            raise FileNotFoundError(f"Missing local runtime file: {path}")
    # ComfyUI reads process arguments at import time. Do not pass editor flags.
    sys.argv = [sys.argv[0]]
    sys.path[:0] = [str(comfy), str(extension)]
    import torch
    if not torch.cuda.is_available():
        raise RuntimeError("CUDA-enabled PyTorch and an NVIDIA GPU are required.")
    import folder_paths
    if Path(folder_paths.models_dir).resolve() != root.parent.resolve():
        raise RuntimeError("ComfyUI models directory differs from the verified directory.")
    # The pinned extension loads this module lazily at the first model call.
    # Use its own module key so generation reuses the resolver checked here.
    spec = importlib.util.spec_from_file_location("trellis2_model_manager", manager_file)
    manager = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = manager
    spec.loader.exec_module(manager)
    check_resolution(manager, root, quant)
    from trellis2_gguf.pipelines import Trellis2ImageTo3DPipeline
    return torch, Trellis2ImageTo3DPipeline


def check_runtime(comfy, quant):
    """Collect independent local setup failures without starting inference."""
    from importlib import import_module
    root = comfy / "models" / "Trellis2"
    errors = []
    missing = [name for name in required_files(quant) if not (root / name).is_file()]
    if missing:
        errors.append("Missing model files: " + ", ".join(missing))
    else:
        try:
            verify(root, quant)
        except (ValueError, OSError) as exc:
            errors.append(str(exc))
    for name in ("PIL.Image", "numpy", "trimesh", "gguf", "xformers.ops"):
        try:
            import_module(name)
        except Exception as exc:
            errors.append(f"{name}: {exc}")
    try:
        torch, _ = load_runtime(comfy, quant)
        device = torch.cuda.get_device_name()
    except Exception as exc:
        errors.append(f"Local runtime: {exc}")
    if errors:
        raise RuntimeError("\n".join(errors))
    print(f"Verified {quant} files and loaded pipeline dependencies on {device}. Inference not run.")


def generate(comfy, image, quant):
    root = comfy / "models" / "Trellis2"
    verify(root, quant)
    torch, Trellis2ImageTo3DPipeline = load_runtime(comfy, quant)
    with torch.no_grad():
        mesh = run_pipeline(Trellis2ImageTo3DPipeline, root, image, quant)
        return mesh.vertices.detach().cpu().float().numpy(), mesh.faces.detach().cpu().numpy()


def encode(vertices, faces, digest, quant):
    import numpy as np
    import trimesh
    vertices, faces = np.asarray(vertices), np.asarray(faces)
    if not (vertices.ndim == faces.ndim == 2 and vertices.dtype.kind in "fiu"
            and 0 < len(vertices) <= 2_000_000 and 0 < len(faces) <= 4_000_000
            and vertices.shape[1:] == faces.shape[1:] == (3,) and np.isfinite(vertices).all()
            # abs overflows for the smallest value of each signed integer type.
            and vertices.min().item() >= -100 and vertices.max().item() <= 100
            and np.issubdtype(faces.dtype, np.integer)
            and faces.min() >= 0 and faces.max() < len(vertices)):
        raise ValueError("Invalid or oversized generated mesh.")
    # Rotate Z-up to glTF Y-up without reflecting the triangle winding.
    xyz = vertices[:, [0, 2, 1]].astype(np.float32)
    xyz[:, 2] *= -1
    # Test the coordinates at GLB precision. A valid double-precision triangle
    # can become a line on export. Bound temporary arrays on large meshes.
    keep = np.empty(len(faces), dtype=bool)
    for start in range(0, len(faces), 65536):
        chunk = faces[start:start + 65536]
        triangles = xyz[chunk].astype(np.float64)
        a, b, c = triangles.transpose(1, 0, 2)
        keep[start:start + len(chunk)] = np.any(np.cross(b - a, c - a) != 0, axis=1)
    if not keep.any():
        raise ValueError("Generated mesh has no non-degenerate triangles.")
    mesh = trimesh.Trimesh(vertices=xyz, faces=faces[keep], process=False)
    mesh.remove_unreferenced_vertices()
    scene = trimesh.Scene(mesh)
    scene.metadata.update(model=MODEL, revision=REVISION, quantization=quant,
                          vision_revision=DINO_REVISION, rgba_sha256=digest,
                          licenses=["MIT", "DINOv3"])
    data = scene.export(file_type="glb")
    if len(data) > 128 * 1024**2:
        raise ValueError("Generated GLB exceeds 128 MiB.")
    return data


def main():
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--approved", action="store_true")
    mode.add_argument("--check-runtime", action="store_true", help="Check local setup without inference")
    parser.add_argument("--model", type=Path, required=True, help="Trusted ComfyUI root")
    parser.add_argument("--front", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--quant", choices=QUANTS, required=True)
    args = parser.parse_args()
    # Libraries can cache Hub settings on first import, including during the
    # runtime check. Keep this inside the CLI so setup_models can opt in online.
    os.environ.update(HF_HUB_OFFLINE="1", TRANSFORMERS_OFFLINE="1", HF_HUB_DISABLE_TELEMETRY="1",
                      ATTN_BACKEND="xformers", SPARSE_ATTN_BACKEND="xformers")
    if args.check_runtime:
        if args.front or args.output:
            parser.error("Runtime check takes no input or output files")
        check_runtime(args.model.resolve(), args.quant)
        return
    if not args.front or not args.output:
        parser.error("Generation requires --front and --output")
    # Avoid loading weights for a job that cannot publish its result. Keep
    # exclusive creation below in case another file appears during inference.
    if args.output.exists() or args.output.is_symlink():
        raise FileExistsError(f"Output already exists: {args.output}")
    image, digest = prepare(args.front)
    vertices, faces = generate(args.model.resolve(), image, args.quant)
    data = encode(vertices, faces, digest, args.quant)
    with args.output.open("xb") as stream:
        stream.write(data)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print(f"Trellis2-GGUF failed: {exc}", file=sys.stderr)
        sys.exit(1)

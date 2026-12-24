"""Explicit setup only. The editor never runs this download utility."""
import argparse
from pathlib import Path

import worker


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("comfyui", type=Path)
    parser.add_argument("--quant", choices=worker.QUANTS, required=True)
    parser.add_argument("--download", action="store_true", help="Fetch missing files from Hugging Face")
    args = parser.parse_args()
    if not (args.comfyui / "folder_paths.py").is_file():
        parser.error("Expected a ComfyUI root containing folder_paths.py")
    root = args.comfyui / "models" / "Trellis2"
    if args.download:
        from huggingface_hub import hf_hub_download
        for name in worker.required_files(args.quant):
            if (root / name).exists():
                continue
            if name.startswith("dinov3/"):
                hf_hub_download("Aero-Ex/Dinov3", name.removeprefix("dinov3/"),
                                revision=worker.DINO_REVISION, local_dir=root / "dinov3")
            else:
                hf_hub_download(worker.MODEL, name, revision=worker.REVISION, local_dir=root)
    worker.verify(root, args.quant)
    print(f"Verified {args.quant} geometry and DINOv3 files in {root}")


if __name__ == "__main__":
    main()

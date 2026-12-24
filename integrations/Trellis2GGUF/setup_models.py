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
    files = worker.required_files(args.quant)
    missing = []
    errors = []
    # Check existing files before importing the optional download dependency.
    for name, digest in files.items():
        try:
            worker.verify_file(root, name, digest)
        except FileNotFoundError:
            missing.append(name)
        except (ValueError, OSError) as exc:
            errors.append(str(exc))
    if missing and not args.download:
        errors.append("Missing model files: " + ", ".join(missing))
    if errors:
        parser.error("\n".join(errors))
    if missing:
        from huggingface_hub import hf_hub_download
        for name in missing:
            if not (root / name).exists():
                if name.startswith("dinov3/"):
                    hf_hub_download("Aero-Ex/Dinov3", name.removeprefix("dinov3/"),
                                    revision=worker.DINO_REVISION, local_dir=root / "dinov3")
                else:
                    hf_hub_download(worker.MODEL, name, revision=worker.REVISION, local_dir=root)
            worker.verify_file(root, name, files[name])
    print(f"Verified {args.quant} geometry and DINOv3 files in {root}")


if __name__ == "__main__":
    main()

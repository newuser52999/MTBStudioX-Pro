#!/usr/bin/env bash
# MTB AMD video kit - Linux install for Ryzen AI 9 HX 470 (Radeon 890M, gfx1150).
# UNVERIFIED: written from AMD's published steps, not run on a real AMD machine.
# Needs: an AMD GPU kernel driver new enough for gfx1150 (AMD lists OEM kernels for Ryzen APUs),
# your user in the "render" and "video" groups, Python 3.12, git.
set -euo pipefail
KIT="$(cd "$(dirname "$0")" && pwd)"
ROOT="$PWD/mtb-amd"; mkdir -p "$ROOT"; cd "$ROOT"
python3.12 -m venv venv
. venv/bin/activate
# --only-binary: install ready-made wheels only, never run a package's setup script.
python -m pip install --only-binary :all: --upgrade pip wheel
# AMD's per-chip wheel index for gfx1150 (Ryzen AI 300 / 400 series).
pip install --only-binary :all: --index-url https://repo.amd.com/rocm/whl/gfx1150/ torch torchvision torchaudio
pip freeze | grep -E '^(torch|torchvision|torchaudio|rocm)' > torch-pin.txt
[ -d ComfyUI ] || git clone https://github.com/comfyanonymous/ComfyUI.git
grep -vE '^(torch|torchvision|torchaudio)\b' ComfyUI/requirements.txt > req-no-torch.txt
# If a ComfyUI requirement has no wheel for your Python, this stops; check that package before allowing a source build.
pip install --only-binary :all: -c torch-pin.txt -r req-no-torch.txt
python "$KIT/mtb_amd_check.py"
# Only if PyTorch does not see the GPU: HSA_OVERRIDE_GFX_VERSION=11.5.0 (gfx1150). Not needed on the official wheels.
echo "Start ComfyUI: venv/bin/python ComfyUI/main.py --listen 127.0.0.1 --port 8188 --use-pytorch-cross-attention"

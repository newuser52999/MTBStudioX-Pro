# MTB AMD video kit - Windows 11 install for Ryzen AI 9 HX 470 (Radeon 890M, gfx1150).
# UNVERIFIED: written from AMD's published steps, not run on a real AMD machine.
# You run this yourself, in PowerShell, in the folder you choose. It installs nothing system-wide
# except what you approve; everything else goes into .\mtb-amd\venv.
#
# Before running:
#   1. AMD Adrenalin driver that includes "PyTorch on Windows" (AMD's page names 32.0.31019 or newer for ROCm 7.2.1).
#   2. Python 3.12 (the AMD wheels are cp312 only; 3.13 will not work):   winget install --id=Python.Python.3.12 -e
#   3. Git for Windows.
#   4. In the BIOS, raise the graphics memory share (UMA/VGM) as high as it allows; video models need it.
$ErrorActionPreference = "Stop"
$Root = Join-Path (Get-Location) "mtb-amd"
New-Item -ItemType Directory -Force $Root | Out-Null
Set-Location $Root

py -3.12 -m venv venv
& .\venv\Scripts\Activate.ps1
python -m pip install --only-binary :all: --upgrade pip wheel

# ROCm 7.2.1 PyTorch for Windows (AMD's documented command; uses find-links, not an index URL).
pip install --only-binary :all: -f https://repo.radeon.com/rocm/windows/rocm-rel-7.2.1/ `
    "torch==2.9.1+rocm7.2.1" "torchvision==0.24.1+rocm7.2.1" "torchaudio==2.9.1+rocm7.2.1" numpy pillow
# If that fails with "no matching distribution", AMD's newer per-chip index for gfx1150 is the fallback:
#   pip install --only-binary :all: --index-url https://repo.amd.com/rocm/whl/gfx1150/ torch torchvision torchaudio

# Pin the AMD torch so later requirements files cannot swap in the NVIDIA build.
pip freeze | Select-String -Pattern '^(torch|torchvision|torchaudio|rocm)' | Set-Content torch-pin.txt

# ComfyUI (runs Wan 2.2, LTX, HunyuanVideo, Mochi, CogVideoX, Stable Audio templates).
if (-not (Test-Path ComfyUI)) { git clone https://github.com/comfyanonymous/ComfyUI.git }
Get-Content ComfyUI\requirements.txt | Where-Object { $_ -notmatch '^(torch|torchvision|torchaudio)\b' } | Set-Content req-no-torch.txt
pip install --only-binary :all: -c torch-pin.txt -r req-no-torch.txt

python (Join-Path $PSScriptRoot "mtb_amd_check.py")
Write-Host "Start ComfyUI with:  .\venv\Scripts\python ComfyUI\main.py --listen 127.0.0.1 --port 8188 --use-pytorch-cross-attention"

@echo off
setlocal
set "V=%LOCALAPPDATA%\MTBStudioX\WanVideo"
where ffmpeg.exe >nul || goto fail
where ffprobe.exe >nul || goto fail
py -3.11 -m venv "%V%" || goto fail
set "PY=%V%\Scripts\python.exe"
"%PY%" -m pip install torch==2.8.0 torchvision==0.23.0 --index-url https://download.pytorch.org/whl/cu128 || goto fail
"%PY%" -m pip install diffusers==0.35.2 transformers==4.56.2 accelerate==1.10.1 sentencepiece ftfy Pillow protobuf || goto fail
"%PY%" -I -c "import torch, tkinter; from diffusers import WanPipeline, AutoencoderKLWan; assert torch.cuda.is_available() and torch.cuda.is_bf16_supported(including_emulation=False), 'Native BF16 CUDA GPU required'" || goto fail
echo Ready. Open Generate.cmd
pause
exit /b 0
:fail
echo Setup failed. Check the README and messages above.
pause
exit /b 1

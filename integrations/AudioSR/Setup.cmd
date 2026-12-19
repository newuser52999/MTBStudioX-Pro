@echo off
setlocal
set "ENV_DIR=%LOCALAPPDATA%\MTBStudioX\AudioSR-007"
where ffmpeg.exe >nul || goto missing
where ffprobe.exe >nul || goto missing
py -3.10 -m venv "%ENV_DIR%" || goto missing
"%ENV_DIR%\Scripts\python.exe" -m pip install "audiosr==0.0.7" "torch==2.8.0" "torchaudio==2.8.0" "torchvision==0.23.0" "huggingface-hub<1" "scipy<1.13" || goto failed
"%ENV_DIR%\Scripts\python.exe" -I -m audiosr --help || goto failed
echo Ready. Open Enhance.cmd.
pause
exit /b 0
:missing
echo Install Python 3.10 with the py launcher and FFmpeg including ffprobe on PATH.
:failed
echo Setup incomplete. Review the messages above.
pause
exit /b 1

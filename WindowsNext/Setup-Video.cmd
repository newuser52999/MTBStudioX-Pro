@echo off
setlocal
cd /d "%~dp0"
if exist "media\ffmpeg.exe" (
  cd /d "%~dp0media"
  goto verify
)
if exist "ffmpeg.exe" goto verify
echo Automatic WinGet downloads are disabled because general-purpose FFmpeg packages
echo may include unsupported NVIDIA/CUDA dependencies.
echo Use the verified MTBStudioX AMD/CPU FFmpeg package instead.
goto manual
:verify
".\ffmpeg.exe" -hide_banner -encoders 2>nul | findstr /C:"libx264 " >nul
if errorlevel 1 goto manual
echo H.264 software encoder found. Open MTBStudioX Pro and choose Video.
pause
exit /b 0
:manual
echo Place the verified MTBStudioX FFmpeg package in media\ or ffmpeg.exe beside the app.
echo Obtain the hash-pinned MTBStudioX FFmpeg archive and follow tools\ffmpeg\README.md
pause
exit /b 1

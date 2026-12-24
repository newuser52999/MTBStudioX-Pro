@echo off
setlocal
set "V=%LOCALAPPDATA%\MTBStudioX\Cinema"
where cl.exe >nul || goto fail
where cmake.exe >nul || goto fail
where ffmpeg.exe >nul || goto fail
where ffprobe.exe >nul || goto fail
py -3.11 -m venv "%V%" || goto fail
set "PY=%V%\Scripts\python.exe"
"%PY%" -m pip install -r "%~dp0requirements-cinema.txt" || goto fail
"%PY%" -I "%~dp0build_motion.py" || goto fail
echo Ready. Open Cinema.cmd
pause
exit /b 0
:fail
echo Setup failed. Use a Visual Studio 2022 x64 Native Tools prompt and check the README.
pause
exit /b 1

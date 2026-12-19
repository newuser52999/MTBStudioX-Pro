@echo off
setlocal
set "ENV_DIR=%LOCALAPPDATA%\MTBStudioX\AudioSR-007"
if not exist "%ENV_DIR%\Scripts\python.exe" (
  echo Run Setup.cmd first.
) else (
  "%ENV_DIR%\Scripts\python.exe" -I "%~dp0enhance.py"
)
pause

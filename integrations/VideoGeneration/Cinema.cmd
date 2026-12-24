@echo off
setlocal
set "PY=%LOCALAPPDATA%\MTBStudioX\Cinema\Scripts\python.exe"
if not exist "%PY%" (
 echo Run SetupCinema.cmd first. See README.md for requirements.
 pause
 exit /b 1
)
"%PY%" -I "%~dp0studio.py"
if errorlevel 1 pause

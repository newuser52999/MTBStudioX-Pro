@echo off
setlocal
set "PY=%LOCALAPPDATA%\MTBStudioX\WanVideo\Scripts\python.exe"
if not exist "%PY%" (
 echo Run Setup.cmd first.
 pause
 exit /b 1
)
"%PY%" -I "%~dp0generate.py"
if errorlevel 1 pause

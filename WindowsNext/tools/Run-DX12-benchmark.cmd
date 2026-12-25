@echo off
setlocal
set "log=%TEMP%\MTBStudioX-DX12-%RANDOM%-%RANDOM%.txt"
echo Measuring the hardware DX12 adapter. Please leave this window open.
"%~dp0dx12_model_test.exe" --hardware > "%log%" 2>&1
set "result=%errorlevel%"
type "%log%"
echo.
echo Benchmark exit code %result%. Report saved to "%log%"
if "%~1"=="" pause
exit /b %result%

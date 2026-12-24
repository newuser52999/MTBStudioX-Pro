@echo off
setlocal
set "output=%LOCALAPPDATA%\MTBStudioX\GPU-Test-%RANDOM%-%RANDOM%"
echo Rendering 1080p, 1440p, 4K and 8K using the Windows OpenGL driver.
echo Reports and exported projects will stay on this computer.
echo %output%
set "QT_QPA_PLATFORM=windows"
set "QT_OPENGL=desktop"
start "" /wait "%~dp0MTBStudioX Editor.exe" --cinema-gpu-test "%output%"
set "result=%errorlevel%"
for %%R in (1080p 1440p 4k 8k) do (
  if exist "%output%\%%R\cinema-test.txt" type "%output%\%%R\cinema-test.txt"
)
if "%result%"=="0" (
  echo GPU rendering passed. Check each Encoder line for hardware or libx264 CPU encoding.
) else (
  echo GPU verification failed. Check the report and your OpenGL driver.
)
if exist "%output%" start "" explorer.exe "%output%"
pause
exit /b %result%

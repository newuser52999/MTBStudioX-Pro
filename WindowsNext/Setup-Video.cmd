@echo off
setlocal
cd /d "%~dp0"
if exist "media\ffmpeg.exe" (
  cd /d "%~dp0media"
  goto verify
)
if exist "ffmpeg.exe" goto verify
echo This downloads the Gyan.FFmpeg Windows package via Microsoft WinGet.
echo Only ffmpeg.exe is copied beside MTBStudioX. No PATH changes are made.
choice /M "Download FFmpeg now"
if errorlevel 2 exit /b 1
where winget.exe >nul 2>&1 || goto manual
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $dir=Join-Path $env:TEMP ([guid]::NewGuid().ToString()); New-Item -ItemType Directory -Path $dir | Out-Null; try { winget.exe download --id Gyan.FFmpeg --exact --source winget --download-directory $dir; if ($LASTEXITCODE) { throw 'WinGet download failed' }; $zip=Get-ChildItem -LiteralPath $dir -Filter '*.zip' -Recurse | Select-Object -First 1; if (!$zip) {throw 'No archive found'}; Expand-Archive -LiteralPath $zip.FullName -DestinationPath (Join-Path $dir 'extracted'); $exe=Get-ChildItem -LiteralPath (Join-Path $dir 'extracted') -Filter ffmpeg.exe -Recurse | Select-Object -First 1; if (!$exe) {throw 'Encoder missing'}; [IO.File]::Copy($exe.FullName,(Join-Path $PWD 'ffmpeg.exe'),$false) } finally { Remove-Item -LiteralPath $dir -Recurse -Force }"
if errorlevel 1 goto manual
:verify
".\ffmpeg.exe" -hide_banner -encoders 2>nul | findstr /C:"libx264 " >nul
if errorlevel 1 goto manual
echo H.264 software encoder found. Open MTBStudioX Pro and choose Video.
pause
exit /b 0
:manual
echo Place a trusted static Windows build of ffmpeg.exe with libx264 beside the app.
echo Download options at https://ffmpeg.org/download.html
pause
exit /b 1

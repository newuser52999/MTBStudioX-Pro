$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (!(Test-Path $vswhere)) { throw "vswhere.exe not found; install Visual Studio C++ x64 tools." }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw "No MSVC x64 toolchain found." }
$dev = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
if (!(Test-Path $dev)) { throw "VsDevCmd.bat not found." }
$envLines = cmd.exe /d /s /c "`"$dev`" -arch=amd64 -host_arch=amd64 >nul && set"
if ($LASTEXITCODE -ne 0) { throw "VsDevCmd failed." }
foreach ($line in $envLines) {
 if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($matches[1],$matches[2],"Process") }
}
if (!(Get-Command cl.exe -ErrorAction SilentlyContinue)) { throw "cl.exe unavailable after VsDevCmd." }
$src = Join-Path $root "vehicle_reference_test.cpp"
$out = Join-Path $root "build"
New-Item -ItemType Directory -Force -Path $out | Out-Null
foreach ($std in @("c++17","c++20")) {
 $exe = Join-Path $out ("vehicle_reference_" + $std.Replace("+","") + ".exe")
 & cl.exe /nologo /EHsc /W4 /WX /permissive- "/std:$std" "/I$root" $src "/Fe:$exe"
 if ($LASTEXITCODE -ne 0) { throw "MSVC $std compile failed: $LASTEXITCODE" }
 & $exe
 if ($LASTEXITCODE -ne 0) { throw "Vehicle reference tests $std failed: $LASTEXITCODE" }
 Write-Host "PASS: vehicle reference $std"
}
Write-Host "PASS: all vehicle CPU reference tests"

# Runs "MTBStudioX Pro.exe --crash-self-test" and checks that the crash
# handler in main.cpp wrote a readable report and a minidump.
#
#   pwsh WindowsNext/tools/check_crash_self_test.ps1 -Exe "build-next/Release/MTBStudioX Pro.exe" -Version 0.0.0.0
#
# LOCALAPPDATA is pointed at an empty temporary folder for the child process
# only, so a tester's real crash folder is never touched. -Keep copies the two
# files to a folder (for a CI artifact); they are never part of a release.
param(
  [Parameter(Mandatory)] [string] $Exe,
  [Parameter(Mandatory)] [string] $Version,
  [string] $Keep = ''
)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$base = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { [IO.Path]::GetTempPath() }
$root = Join-Path $base ("mtb-crash-self-test-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
$savedLocal = $env:LOCALAPPDATA
try {
  $env:LOCALAPPDATA = $root
  $app = Start-Process -FilePath $Exe -ArgumentList '--crash-self-test' -PassThru
  $null = $app.Handle   # keeps the exit code readable after the process ends
  if (-not $app.WaitForExit(60000)) {
    Stop-Process -Id $app.Id -Force
    throw 'The crash self-test did not exit within 60 seconds (a window or error dialog may be open).'
  }
} finally {
  $env:LOCALAPPDATA = $savedLocal
}
# Windows reports NTSTATUS exit codes as signed 32-bit numbers:
# 0xC0000005 arrives as -1073741819. Format the same int as hex to show it.
$code = [int]$app.ExitCode
"Exit code 0x{0:X8}" -f $code
if ($code -ne -1073741819) { throw ("Expected exit code 0xC0000005 (access violation), got 0x{0:X8}." -f $code) }

$folder = Join-Path $root 'MTBStudioX Pro\crashes'
if (-not (Test-Path -LiteralPath $folder)) { throw "No crash folder was created at $folder." }
$texts = @(Get-ChildItem -LiteralPath $folder -Filter 'crash-*.txt')
$dumps = @(Get-ChildItem -LiteralPath $folder -Filter 'crash-*.dmp')
if ($texts.Count -ne 1 -or $dumps.Count -ne 1) { throw "Expected one report and one dump, found $($texts.Count) and $($dumps.Count)." }
if ($texts[0].BaseName -ne $dumps[0].BaseName) { throw "Report and dump names differ: $($texts[0].Name), $($dumps[0].Name)." }
$safeVersion = $Version -replace '[^0-9A-Za-z.\-]', '_'
if ($texts[0].BaseName -notmatch ('^crash-\d{8}-\d{6}-' + [regex]::Escape($safeVersion) + '$')) { throw "Unexpected file name $($texts[0].Name)." }

$report = Get-Content -LiteralPath $texts[0].FullName -Raw
"--- $($texts[0].Name) ---"
$report
$expected = @(
  "Version: $Version`n",
  "Exception: 0xC0000005 (access violation)`n",
  "Location: MTBStudioX Pro.exe+0x",
  "Access: writing 0x0000000000000000`n",
  "Thread: "
)
foreach ($line in $expected) {
  if (-not $report.Contains($line)) { throw "The report is missing '$($line.Trim())'." }
}

$bytes = [IO.File]::ReadAllBytes($dumps[0].FullName)
"$($dumps[0].Name): $($bytes.Length) bytes"
if ($bytes.Length -lt 1024 -or [Text.Encoding]::ASCII.GetString($bytes, 0, 4) -ne 'MDMP') { throw 'The minidump is missing its MDMP header or is too small.' }

if ($Keep) {
  New-Item -ItemType Directory -Force -Path $Keep | Out-Null
  Copy-Item -LiteralPath $texts[0].FullName, $dumps[0].FullName -Destination $Keep
}
Remove-Item -Recurse -Force -LiteralPath $root
'Crash self-test passed: report and minidump written.'

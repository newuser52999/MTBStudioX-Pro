# Runs "MTBStudioX Editor.exe --self-test <Folder>" and fails unless the
# editor exits 0 within the time limit and writes RESULT PASS.
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Folder,
  [ValidateSet('offscreen','windows')][string]$Platform = 'offscreen',
  [int]$TimeoutSeconds = 180
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $Exe)) { throw "Editor not found: $Exe" }
$env:QT_QPA_PLATFORM = $Platform
$watch = [Diagnostics.Stopwatch]::StartNew()
$app = Start-Process -FilePath $Exe -ArgumentList '--self-test', "`"$Folder`"" -PassThru
$null = $app.Handle   # keep the handle so ExitCode is readable after exit
if (-not $app.WaitForExit($TimeoutSeconds * 1000)) {
  Stop-Process -Id $app.Id -Force
  throw "The editor self-test ($Platform) did not finish within $TimeoutSeconds seconds."
}
$app.WaitForExit()
$watch.Stop()
$report = Join-Path $Folder 'editor-self-test.txt'
if (Test-Path -LiteralPath $report) { Get-Content -LiteralPath $report -Encoding utf8 | Write-Host } else { Write-Host 'No self-test report was written.' }
Write-Host ("Platform {0}: exit code {1} after {2:N1} s" -f $Platform, $app.ExitCode, $watch.Elapsed.TotalSeconds)
if ($app.ExitCode -ne 0) { throw "The editor self-test ($Platform) exited with code $($app.ExitCode)." }
if (-not (Test-Path -LiteralPath $report) -or -not (Select-String -LiteralPath $report -Pattern '^RESULT PASS' -Quiet)) { throw 'The self-test report does not say RESULT PASS.' }

# Exercise one complete movie on the real desktop in the Windows Qt job.
if ($Platform -eq 'windows' -and $env:GITHUB_ACTIONS -eq 'true') {
  pwsh -NoProfile -File (Join-Path $PSScriptRoot 'test_cinema_1080p.ps1') -Exe $Exe -Folder (Join-Path $Folder 'cinema') -Software -Archive (Join-Path $PWD 'dist/MTBStudioX-Cinema-1080p.zip')
  if ($LASTEXITCODE -ne 0) { throw 'Windows Full HD cinema verification failed' }
}

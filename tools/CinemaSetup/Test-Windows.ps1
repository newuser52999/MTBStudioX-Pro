# Disposable hosted Windows runner only. Never add a software GL DLL to the distributed package.
param(
    [Parameter(Mandatory)][string]$Setup,
    [Parameter(Mandatory)][ValidateSet('1080p','1440p','4k','8k')][string]$Resolution
)
$ErrorActionPreference = 'Stop'
$Setup = (Resolve-Path -LiteralPath $Setup).Path
$app = Join-Path $env:LOCALAPPDATA 'Programs/MTBStudioX Pro Editor'
$root = Join-Path $env:LOCALAPPDATA 'MTBStudioX'
if ($env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or (Test-Path $app) -or (Test-Path $root)) {
    throw 'Use a clean GitHub-hosted Windows worker'
}
New-Item -ItemType Directory -Path evidence | Out-Null
function Invoke-SetupTest([string]$Name, [string[]]$Options, [int]$Timeout) {
    $before = @(Get-ChildItem $root -Filter 'GPU-Test-*' -Directory -ErrorAction SilentlyContinue | ForEach-Object FullName)
    $parameters = @{FilePath=$Setup;PassThru=$true}
    if ($Options) { $parameters.ArgumentList = $Options }
    $process = Start-Process @parameters
    $null = $process.Handle
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $folder = $null
    $window = $false
    while (!$process.WaitForExit(500)) {
        $process.Refresh()
        if ($process.MainWindowTitle -like '*Cinema GPU check*') { $window = $true }
        if (!$folder) {
            $folder = Get-ChildItem $root -Filter 'GPU-Test-*' -Directory -ErrorAction SilentlyContinue |
                Where-Object { $_.FullName -notin $before } | Select-Object -First 1
        }
        if ($folder -and !$Options -and (Test-Path "$folder/GPU-report.zip")) {
            if ($Resolution -eq '1080p' -and !(Test-Path 'evidence/PC-report.zip')) {
                # Keep child process stdout out of the function's returned GPU report.
                $version = (Get-Item -LiteralPath "$app/MTBStudioX Pro.exe").VersionInfo.FileVersion
                powershell.exe -NoProfile -NonInteractive -File "$PSScriptRoot/Test-Audio.ps1" -ProcessId $process.Id -Folder $folder.FullName -BuildVersion $version | Out-Host
                if ($LASTEXITCODE -ne 0) { throw 'Interactive audio check failed' }
            }
            $null = $process.CloseMainWindow()
        }
        if ($timer.Elapsed.TotalSeconds -gt $Timeout) {
            if ($folder) { Get-Content "$folder/Results.txt" }
            $process.Kill($true)
            throw "$Name timed out"
        }
    }
    if (!$folder) {
        $folder = Get-ChildItem $root -Filter 'GPU-Test-*' -Directory |
            Where-Object { $_.FullName -notin $before } | Select-Object -First 1
    }
    if (!$folder) { throw "No results from $Name. Exit $($process.ExitCode)" }
    $report = Get-Content -LiteralPath "$folder/Results.txt" -Raw
    Write-Host "$Name completed in $($timer.Elapsed.TotalSeconds) s. Exit $($process.ExitCode)"
    Write-Host $report
    Copy-Item "$folder/GPU-report.zip" "evidence/$Name.zip"
    Expand-Archive "evidence/$Name.zip" "evidence/$Name"
    $entries = @(Get-ChildItem "evidence/$Name" -File -Recurse)
    if (($entries.Extension -ne '.txt') -or (Get-Content "evidence/$Name/Results.txt" -Raw) -ne $report) {
        throw 'Unexpected report contents'
    }
    if (!$Options -and !$window) { throw 'Setup window did not appear' }
    # The hosted runner has no supported GPU. A successful hardware status here is a false positive.
    if ($process.ExitCode -ne 1) { throw "Unexpected exit code $($process.ExitCode)" }
    return $report
}

$report = Invoke-SetupTest -Name desktop -Timeout 540
if ($report -notmatch 'Installed and verified build' -or
    ([regex]::Matches($report,'Desktop OpenGL 3.3 unavailable')).Count -ne 4 -or
    $report -notmatch '0 of 4 GPU tests passed') { throw 'Driver failure did not surface for all four tests' }
foreach ($key in '1080p','1440p','4k','8k') {
    if (!(Select-String -LiteralPath "evidence/desktop/$key/cinema-test.txt" -Pattern 'OpenGL 3.3' -Quiet)) {
        throw "Missing driver diagnostic for $key"
    }
}
if (!(Test-Path 'HKCU:\Software\Classes\MTBStudioX.Project')) { throw 'Missing project registration' }

# The command shipped beside the editor must keep going after a failed
# first resolution and still return a failure to its caller.
if ($Resolution -eq '1080p') {
    $suite = Join-Path $env:RUNNER_TEMP 'GPU suite'
    $editor = Start-Process "$app/MTBStudioX Editor.exe" -ArgumentList '--cinema-gpu-test',("`"$suite`"") -PassThru
    $null = $editor.Handle
    if (!$editor.WaitForExit(60000)) { $editor.Kill($true); throw 'GPU suite stalled without a driver' }
    if ($editor.ExitCode -ne 3) { throw "Expected a failed hardware check, received $($editor.ExitCode)" }
    foreach ($key in '1080p','1440p','4k','8k') {
        if (!(Select-String -LiteralPath "$suite/$key/cinema-test.txt" -Pattern 'OpenGL 3.3' -Quiet)) {
            throw "Standalone GPU suite missed $key"
        }
    }
    Write-Host 'Standalone GPU suite reported all four failures without stalling'
}

# Only the test instance gets Mesa. All 26 application files must still pass their original checksums.
. "$PSScriptRoot/../../WindowsNext/tools/cinema_mesa.ps1"
$mesa = Get-CinemaTestDriver -Folder $env:RUNNER_TEMP
Copy-Item -Path (Join-Path $mesa.DirectoryName '*.dll') -Destination $app
Copy-Item -LiteralPath $mesa.FullName -Destination "$app/opengl32sw.dll"
$env:QT_OPENGL = 'software'
$env:GALLIUM_DRIVER = 'llvmpipe'
$oldPath = $env:PATH
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $report = Invoke-SetupTest -Name render -Options '--unattended',$Resolution -Timeout 1500
} finally {
    $env:PATH = $oldPath
}
$frames = if ($Resolution -eq '8k') {24} else {216}
if ($report -notmatch 'Verified existing build' -or $report -notmatch 'OpenGL +llvmpipe' -or
    $report -notmatch "Verified duration and $frames distinct decoded frames" -or
    $report -notmatch 'Hardware rendering unconfirmed' -or
    !(Select-String -LiteralPath "evidence/render/$Resolution/cinema-test.txt" -Pattern '^RESULT PASS$' -Quiet)) {
    throw "Installed $Resolution film or GPU guard failed"
}
$uninstall = Start-Process "$app/unins000.exe" -ArgumentList '/VERYSILENT','/NORESTART' -PassThru -Wait
if ($uninstall.ExitCode -ne 0 -or (Test-Path "$app/MTBStudioX Editor.exe") -or
    (Test-Path 'HKCU:\Software\Classes\MTBStudioX.Project')) { throw 'Uninstall failed' }
Write-Host "PASS install, desktop UI, no-driver diagnostics, reuse, $Resolution film, GPU guard and uninstall"

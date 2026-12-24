# Only on an empty GitHub-hosted Windows image. Use release artifacts directly.
$ErrorActionPreference = 'Stop'
$reg = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6F0B5D7E-3C8A-4B71-9E52-5B2D2A9C7E11}_is1'
$default = Join-Path $env:LOCALAPPDATA 'Programs\MTBStudioX Pro Editor'
$results = Join-Path $env:LOCALAPPDATA 'MTBStudioX'
$root = Join-Path $env:RUNNER_TEMP 'Studio test Ünicode 旅'
$app = Join-Path $root 'Installed editor'
$editor = Join-Path $app 'MTBStudioX Editor.exe'
$runtime = Join-Path $app 'MTBStudioX Pro.exe'
if ($env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or !$IsWindows -or
    (Test-Path $reg) -or (Test-Path $default) -or (Test-Path $root) -or (Test-Path $results)) {
    throw 'Requires a clean GitHub-hosted Windows runner'
}
$evidence = (New-Item -ItemType Directory 'cycle-evidence').FullName
$null = New-Item -ItemType Directory -Path $root
function Record-Pass([string]$Message) {
    "PASS $Message" | Tee-Object -FilePath "$evidence/checks.txt" -Append | Out-Host
}
function Confirm-File([string]$File, [string]$Expected) {
    if ((Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash -ne $Expected) { throw "Unexpected file digest for $File" }
}
function Invoke-DesktopProcess([string]$File, [string[]]$Options, [int]$Expected = 0) {
    $process = Start-Process -FilePath $File -ArgumentList $Options -PassThru
    $null = $process.Handle
    if (!$process.WaitForExit(180000)) {
        $process.Kill($true)
        throw "Timeout running $File"
    }
    $process.WaitForExit()
    if ($process.ExitCode -ne $Expected) { throw "$File expected $Expected, got $($process.ExitCode)" }
}
$v171 = '2026.12.24.171'
$v354 = '2026.12.24.354'
$setup171 = (Resolve-Path "installers/MTBStudioX-Pro-Editor-$v171-x64-setup.exe").Path
$setup354 = (Resolve-Path "installers/MTBStudioX-Pro-Editor-$v354-x64-setup.exe").Path
$pc = (Resolve-Path 'installers/MTBStudioX-Pro-171-PC-Setup-x64.exe').Path
Confirm-File $setup171 '1f79e77c8bab44d9f140c45911b28ef9cbd6a856b8415f371095c512e3bb6914'
Confirm-File $pc 'e916bd384ec6ea8e9224c9c087dfa7c14d026d0175424f6816a57de35f403f42'
Confirm-File $setup354 '53fff4d159a647494b38b064ee152e360efb4979f2c0ec7a9960f03aef504f40'
Record-Pass 'Original 171 setup, combined 171 PC launcher and 354 upgrade installer SHA-256'
$baseline = @(Get-Content 'installers/installed-files.txt')
function Confirm-Application([string]$Version) {
    $installed = Get-ItemProperty -LiteralPath $reg
    if ($installed.DisplayVersion -ne $Version -or $installed.InstallLocation.TrimEnd('\') -ne $app -or
        (Get-Item $runtime).VersionInfo.FileVersion -ne $Version -or !(Test-Path $editor)) { throw 'Installation metadata mismatch' }
    if ($Version -eq $v171) {
        if ($baseline.Count -ne 26) { throw 'Wrong release manifest size' }
        foreach ($row in $baseline) {
            Confirm-File (Join-Path $app ($row.Substring(66))) ($row.Substring(0,64))
        }
    }
}
function Invoke-Launcher([string]$Tag, [int]$Code, [string]$Message) {
    $before = @(Get-ChildItem $results -Directory -Filter 'GPU-Test-*' -ErrorAction SilentlyContinue | ForEach-Object FullName)
    Invoke-DesktopProcess $pc @('--unattended','1080p') $Code
    $new = @(Get-ChildItem $results -Directory -Filter 'GPU-Test-*' | Where-Object { $_.FullName -notin $before })
    if ($new.Count -ne 1) { throw 'Expected a single new local report' }
    $file = Join-Path $new[0].FullName 'Results.txt'
    Copy-Item -LiteralPath $file -Destination "$evidence/$Tag.txt"
    $text = Get-Content -LiteralPath $file -Raw
    if (!$text.Contains($Message) -or ($Code -eq 1 -and !$text.Contains('Desktop OpenGL 3.3 unavailable'))) {
        Write-Host $text
        throw "Wrong result for $Tag"
    }
    Record-Pass "$Tag ($Message)"
}

# Nothing from the user is present in this VM. Model an unrelated file in the target.
$null = New-Item -ItemType Directory $default
$sentinel = Join-Path $default 'existing-user-file.txt'
Set-Content -LiteralPath $sentinel -Value 'existing unrelated data'
$sentinelHash = (Get-FileHash -LiteralPath $sentinel).Hash
Invoke-Launcher 'Unmanaged folder guard' 2 'An unmanaged editor folder already exists'
Confirm-File $sentinel $sentinelHash
if ((Test-Path $reg) -or @(Get-ChildItem $default).Count -ne 1) { throw 'Unmanaged folder was changed' }
Move-Item -LiteralPath $default -Destination "$root/User files"
$installerArgs = @('/CURRENTUSER','/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART',"/DIR=`"$app`"")
Invoke-DesktopProcess $setup171 $installerArgs
Confirm-Application $v171
Record-Pass '171 custom installation path with spaces and Unicode, version and 26 installed files'
Invoke-Launcher 'Reuse custom installation' 1 "Verified existing build $v171"

# Exercise the original editor on a real desktop with project save/recovery, timeline and voices.
$demo = Join-Path $root 'Editor projects'
$env:QT_QPA_PLATFORM = 'windows'
Invoke-DesktopProcess $editor @('--self-test',"`"$demo`"")
Copy-Item -LiteralPath "$demo/editor-self-test.txt" -Destination "$evidence/editor.txt"
$editorLog = Get-Content -LiteralPath "$evidence/editor.txt" -Raw
foreach ($phrase in 'RESULT PASS','speech WAV','PASS reopen saved project','PASS workspace 7 Movie Studio','PASS workspace 8 Voice Studio') {
    if (!$editorLog.Contains($phrase)) { throw "Missing check $phrase" }
}
$projectFolder = Join-Path $demo 'SelfTest Ünïcode'
$project = Join-Path $projectFolder 'SelfTest Ünïcode.mtbx'
$voice = Join-Path $projectFolder 'Assets/Audio/line_1.wav'
$projectHash = (Get-FileHash -LiteralPath $project).Hash
$voiceHash = (Get-FileHash -LiteralPath $voice).Hash
$probe = Join-Path $app 'media/ffprobe.exe'
$ffmpeg = Join-Path $app 'media/ffmpeg.exe'
$stream = & $probe -v error -select_streams a:0 -show_entries stream=sample_rate,channels,duration -of json $voice | ConvertFrom-Json
if ($LASTEXITCODE -or [double]$stream.streams[0].duration -le 0) { throw 'Missing voice audio stream' }
$volume = (& $ffmpeg -nostdin -hide_banner -i $voice -af volumedetect -f null - 2>&1 | Out-String)
if ($LASTEXITCODE -or $volume -notmatch 'max_volume: (-?[0-9.]+) dB' -or [double]$Matches[1] -le -90) { throw 'Stored speech was silent or unreadable' }
Record-Pass "Recorded speech WAV decoded by the bundled tools, duration $($stream.streams[0].duration) s and peak $($Matches[1]) dB"
function Confirm-Project([string]$Phase) {
    Confirm-File $project $projectHash
    Confirm-File $voice $voiceHash
    $process = Start-Process -FilePath $editor -ArgumentList "`"$project`"" -PassThru
    $null = $process.Handle
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        Start-Sleep -Milliseconds 300
        $process.Refresh()
        if ($process.HasExited -or $timer.Elapsed.TotalSeconds -gt 35) { throw "Project failed to open at $Phase" }
    } until ($process.MainWindowTitle -eq 'SelfTest Ünïcode - MTBStudioX Pro Editor' -and $process.Responding)
    if (!$process.CloseMainWindow() -or !$process.WaitForExit(20000) -or $process.ExitCode -ne 0) { throw "Unclean editor exit at $Phase" }
    Confirm-File $project $projectHash
    Confirm-File $voice $voiceHash
    Record-Pass "Saved project and speech unchanged, desktop reopen and clean close $Phase"
}
Confirm-Project 'before repair'

# Move a single test copy of a shader out of the installation. The original stays in the VM.
Move-Item -LiteralPath "$app/resize_rgba.cso" -Destination "$root/original-shader.cso"
Invoke-Launcher 'Repair missing shader' 1 "Installed and verified build $v171"
Confirm-Application $v171
Confirm-Project 'after 171 repair'
foreach ($label in 'colors','sound','delay') {
    $env:MTB_SELF_TEST_MP4 = (Resolve-Path "WindowsNext/Tests/fixtures/timeline_$label.mp4").Path
    $log = Join-Path $env:TEMP 'MTBStudioX-window-self-test.txt'
    if (Test-Path $log) { Move-Item $log "$root/log-before-$label.txt" }
    Invoke-DesktopProcess $runtime @('--window-self-test')
    Copy-Item -LiteralPath $log -Destination "$evidence/runtime-$label.txt"
    $report = Get-Content -LiteralPath $log -Raw
    $count = [regex]::Matches($report,'(?m)^ok +').Count
    if ($count -ne 31 -or $report -match 'skipped|FAILED' -or $report -notmatch 'Result: all steps passed') {
        Write-Host $report
        throw "Runtime test failed with $label"
    }
    Record-Pass "Installed 171 native runtime with $label MP4, $count steps, no skips"
}
if (Get-ChildItem "$env:LOCALAPPDATA/MTBStudioX Pro/crashes" -Filter '*.txt' -ErrorAction SilentlyContinue) { throw 'Unexpected crash report' }
Invoke-DesktopProcess $setup354 $installerArgs
Confirm-Application $v354
Confirm-Project 'after upgrade to 354'
$upgradedHash = (Get-FileHash $editor).Hash
Invoke-Launcher 'Newer build guard' 2 'The installed editor is newer or has an unknown version'
Confirm-File $editor $upgradedHash
Confirm-Application $v354
Confirm-Project 'after the old launcher refused to downgrade 354'
Invoke-DesktopProcess "$app/unins000.exe" @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART')
if ((Test-Path $editor) -or (Test-Path $runtime) -or (Test-Path $reg) -or (Test-Path 'HKCU:\Software\Classes\MTBStudioX.Project')) {
    throw 'Uninstall left an application or registration behind'
}
Confirm-File $project $projectHash
Confirm-File $voice $voiceHash
Record-Pass 'Uninstall removed the applications and registration, leaving the saved project and speech intact'

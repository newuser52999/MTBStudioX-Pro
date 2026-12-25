# Run from the unpacked WindowsNext release, in a fresh interactive test account.
[CmdletBinding()]
param(
    [string]$EditorDirectory = $PSScriptRoot,
    [string]$ModelPath,
    [string]$OutputDirectory,
    [switch]$RequireRadeon890M,
    [switch]$Require32GiB,
    [ValidateSet('standard','waitable','scheduled','adaptive')][string]$Playback,
    [switch]$Offline
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $EditorDirectory).Path
if (!$ModelPath) { $ModelPath = Join-Path $root 'LocalAI\model.gguf' }
if (!$OutputDirectory) {
    $OutputDirectory = Join-Path ([Environment]::GetFolderPath('MyDocuments')) ("MTB-GPU-" + (Get-Date -Format yyyyMMdd-HHmmss))
}
$editor = Join-Path $root 'MTBStudioX Pro.exe'
$shader = Join-Path $root 'resize_rgba.cso'
$tests = Join-Path $root 'Diagnostics'
$render = Join-Path $tests 'ai_dx12_render_test.exe'
$gui = Join-Path $tests 'ai_managed_gui_live_test.exe'
$profilePath = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'MTBStudioX\WindowsNext'
if (Test-Path -LiteralPath $profilePath) { throw 'Use a new Windows test account with no WindowsNext profile. Existing data will be left untouched.' }
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a new output directory.' }
foreach ($file in $editor,$shader,$render,$gui,$ModelPath,(Join-Path $root 'LocalAI\llama-server.exe')) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing file $file" }
}
$OutputDirectory = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
Write-Host "Saving test results to $OutputDirectory"
Get-FileHash -LiteralPath $editor,$shader,$ModelPath,$render,$gui | Select-Object Hash,Path |
    Export-Csv -NoTypeInformation -Path (Join-Path $OutputDirectory 'files.csv')
Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion,VideoProcessor |
    Export-Csv -NoTypeInformation -Path (Join-Path $OutputDirectory 'controllers.csv')
# System RAM is not dedicated video memory on a unified memory adapter.
$processors = Get-CimInstance Win32_Processor | Select-Object -ExpandProperty Name
$system = Get-CimInstance Win32_ComputerSystem
# Firmware can reserve part of the installed DRAM. Check module capacity
# separately and never infer the installed RAM from DXGI or visible RAM.
$installed = $null
try {
    $modules = Get-CimInstance Win32_PhysicalMemory -ErrorAction Stop
    $installed = ($modules | Measure-Object -Property Capacity -Sum).Sum
} catch {
    Write-Warning 'Could not read installed memory capacity.'
}
[pscustomobject]@{
    Processor = $processors -join ' / '
    InstalledMemoryGiB = if ($installed) { [math]::Round($installed / 1GB, 2) } else { 'Unknown' }
    VisibleSystemMemoryGiB = [math]::Round($system.TotalPhysicalMemory / 1GB, 2)
} | Export-Csv -NoTypeInformation -Path (Join-Path $OutputDirectory 'system.csv')
if ($Require32GiB -and $installed -ne 32GB) {
    throw 'Could not confirm exactly 32 GiB of installed system RAM. See system.csv.'
}
$priorTarget = $env:MTB_DX12_REQUIRE_RADEON_890M
$priorProbe = $env:MTB_DX12_PACING_TEST
$priorPacing = $env:MTB_DX12_FRAME_PACING
Push-Location -LiteralPath $root
try {
    if ($RequireRadeon890M) { $env:MTB_DX12_REQUIRE_RADEON_890M = '1' }
    & $render 'resize_rgba.cso' --hardware | Tee-Object -FilePath (Join-Path $OutputDirectory 'render.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Physical DX12 adapter or shader verification failed. No WARP fallback.' }
    $selected = Select-String -Path (Join-Path $OutputDirectory 'render.txt') -Pattern '^DX12 selected adapter = DX12 / .*Radeon.*890M'
    $uma = Select-String -Path (Join-Path $OutputDirectory 'render.txt') -Pattern '^DX12 UMA = yes'
    $policy = Select-String -Path (Join-Path $OutputDirectory 'render.txt') -Pattern '^Radeon 890M UMA policy = active, visible MiB '
    if (!(Select-String -Path (Join-Path $OutputDirectory 'render.txt') -Pattern '^PASS simulated UMA pressure, 160 consecutive rewrites, 81920 pixels, comparisons resumed')) {
        throw 'The memory pressure and recovery test did not finish.'
    }
    if ($RequireRadeon890M -and (!$selected -or !$uma -or !$policy)) {
        throw 'The selected DirectX 12 adapter did not verify as a Radeon 890M with unified memory.'
    }
    if ($Playback) {
        $env:MTB_DX12_PACING_TEST = '1'
        $env:MTB_DX12_FRAME_PACING = $Playback.ToLowerInvariant()
    }
    $research = if ($Offline) { '--offline' } else { '--online' }
    & $gui $editor (Resolve-Path -LiteralPath $ModelPath).Path (Join-Path $OutputDirectory 'captures') $research --hardware |
        Tee-Object -FilePath (Join-Path $OutputDirectory 'inference.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Editor, live inference or rendering test failed.' }
    $editorLog = Join-Path $OutputDirectory 'inference.txt'
    if ($Offline -and !(Select-String -LiteralPath $editorLog -Pattern '^PASS offline DX12 and local Qwen, no web excerpts or web references')) {
        throw 'The editor did not verify the offline research policy.'
    }
    if (!(Select-String -Path $editorLog -Pattern '^PASS live Windows image and animated sprite preview')) {
        throw 'The editor did not verify the live sprite preview.'
    }
    if ($RequireRadeon890M -and !(Select-String -Path $editorLog -Pattern '^DX12 study = .*DX12 / .*Radeon.*890M')) {
        throw 'The editor did not select the Radeon 890M for the live test.'
    }
    if ($RequireRadeon890M -and !(Select-String -Path $editorLog -Pattern '^Editor memory policy = Radeon 890M UMA adaptive .*RAM available MiB [1-9].*DXGI free MiB [1-9]')) {
        throw 'The editor did not demonstrate live Radeon 890M memory telemetry in adaptive mode.'
    }
    if ($Playback) {
        $summary = & (Join-Path $PSScriptRoot 'Measure-Playback.ps1') -Capture (Join-Path $OutputDirectory 'captures') -Playback $Playback
        $summary | Export-Csv -NoTypeInformation -LiteralPath (Join-Path $OutputDirectory 'playback.csv')
        $summary | Format-List | Out-Host
        if (!$summary.ModeMatched) { throw 'Playback fell back. See playback.csv and inference.txt.' }
        if ($Playback -eq 'adaptive' -and !(Select-String -LiteralPath $editorLog -Pattern '^Playback timing = .*890M timing .* tests [0-9]+ wins [0-9]+ stops [0-9]+')) {
            throw 'No Radeon adaptive clock evidence. Check driver, memory and pacing status.'
        }
    }
    Write-Host 'PASS physical Direct3D 12 rendering and real local inference.'
} finally {
    $env:MTB_DX12_REQUIRE_RADEON_890M = $priorTarget
    $env:MTB_DX12_PACING_TEST = $priorProbe
    $env:MTB_DX12_FRAME_PACING = $priorPacing
    Pop-Location
}

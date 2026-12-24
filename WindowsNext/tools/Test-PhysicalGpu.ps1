# Run from the unpacked WindowsNext release, in a fresh interactive test account.
[CmdletBinding()]
param(
    [string]$EditorDirectory = $PSScriptRoot,
    [string]$ModelPath,
    [string]$OutputDirectory,
    [switch]$RequireRadeon890M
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
[pscustomobject]@{
    Processor = $processors -join ' / '
    VisibleSystemMemoryGiB = [math]::Round($system.TotalPhysicalMemory / 1GB, 2)
} | Export-Csv -NoTypeInformation -Path (Join-Path $OutputDirectory 'system.csv')
Push-Location -LiteralPath $root
try {
    & $render 'resize_rgba.cso' --hardware | Tee-Object -FilePath (Join-Path $OutputDirectory 'render.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Physical DX12 adapter or shader verification failed. No WARP fallback.' }
    $selected = Select-String -Path (Join-Path $OutputDirectory 'render.txt') -Pattern '^DX12 selected adapter = DX12 / .*Radeon.*890M'
    $uma = Select-String -Path (Join-Path $OutputDirectory 'render.txt') -Pattern '^DX12 UMA = yes'
    if ($RequireRadeon890M -and (!$selected -or !$uma)) {
        throw 'The selected DirectX 12 adapter did not verify as a Radeon 890M with unified memory.'
    }
    & $gui $editor (Resolve-Path -LiteralPath $ModelPath).Path (Join-Path $OutputDirectory 'captures') --online --hardware |
        Tee-Object -FilePath (Join-Path $OutputDirectory 'inference.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Editor, live inference or rendering test failed.' }
    $editorLog = Join-Path $OutputDirectory 'inference.txt'
    if (!(Select-String -Path $editorLog -Pattern '^PASS live Windows image and animated sprite preview')) {
        throw 'The editor did not verify the live sprite preview.'
    }
    if ($RequireRadeon890M -and !(Select-String -Path $editorLog -Pattern '^DX12 study = .*DX12 / .*Radeon.*890M')) {
        throw 'The editor did not select the Radeon 890M for the live test.'
    }
    Write-Host 'PASS physical Direct3D 12 rendering and real local inference.'
} finally {
    Pop-Location
}

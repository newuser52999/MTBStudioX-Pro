# Run from the unpacked WindowsNext release, in a fresh interactive test account.
[CmdletBinding()]
param(
    [string]$EditorDirectory = $PSScriptRoot,
    [string]$ModelPath,
    [string]$OutputDirectory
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
Push-Location -LiteralPath $root
try {
    & $render 'resize_rgba.cso' --hardware | Tee-Object -FilePath (Join-Path $OutputDirectory 'render.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Physical DX12 adapter or shader verification failed. No WARP fallback.' }
    & $gui $editor (Resolve-Path -LiteralPath $ModelPath).Path (Join-Path $OutputDirectory 'captures') --online --hardware |
        Tee-Object -FilePath (Join-Path $OutputDirectory 'inference.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Editor, live inference or rendering test failed.' }
    Write-Host 'PASS physical Direct3D 12 rendering and real local inference.'
} finally {
    Pop-Location
}

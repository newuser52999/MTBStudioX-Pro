# Use a fresh disposable interactive Windows account. Pass two unpacked
# release directories. The same verified driver controls both editors.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Previous,
    [Parameter(Mandatory)][string]$Current,
    [Parameter(Mandatory)][string]$Output,
    [switch]$Software
)
$ErrorActionPreference = 'Stop'
function Check-Payload([string]$File, [string]$Expected) {
    $actual = (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash
    if ($actual -ne $Expected) { throw "Unexpected payload $File" }
    return $actual
}
$root = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'MTBStudioX\WindowsNext'
if ((Test-Path -LiteralPath $root) -or (Test-Path -LiteralPath $Output)) { throw 'Use a fresh Windows test account and a new result folder.' }
$dirs = @{ A=(Resolve-Path -LiteralPath $Previous).Path; B=(Resolve-Path -LiteralPath $Current).Path }
$editors = @{ A='24a2e960a5a42e734c5a497f71c784b59b4526ae7a2b2c5b4bb5d7f28fa4150b'; B='987c44a8e35a10d86122d4d3768bf49173262df1ec5fca58e8d7fd77aaf5b62c' }
$driver = Join-Path $dirs.B 'Diagnostics\ai_managed_gui_live_test.exe'
$driverHash = Check-Payload $driver 'e42f127318a5e2b504d2e7c7a634cf533711ed6ebf293bf304a5b03a08803c27'
$model = Join-Path $dirs.B 'LocalAI\model.gguf'
$modelHash = Check-Payload $model '041474553fcabfc2a2d67903f9d2c2e50bd92528e670da4f33b5d0ce6e59fd55'
foreach ($folder in $dirs.Values) {
    $null = Check-Payload (Join-Path $folder 'resize_rgba.cso') '8875c0b192762bb0f35b13c6fe0ce5731e22364df304d3e4ca26a4e392e34880'
    $null = Check-Payload (Join-Path $folder 'LocalAI\llama-server.exe') '62e6a5fec588ff3ea6d26a507db4373e56c850db19b39239bd30f5e7d87751cd'
    $null = Check-Payload (Join-Path $folder 'LocalAI\model.gguf') $modelHash
}
$mode = if ($Software) { '--warp' } else { '--hardware' }
$installed = (Get-CimInstance Win32_PhysicalMemory | Measure-Object Capacity -Sum).Sum
if (!$Software -and $installed -ne 32GB) { throw 'Cannot confirm exactly 32 GiB installed RAM.' }
$Output = (New-Item -ItemType Directory -Path $Output).FullName
$prior = $env:MTB_DX12_REQUIRE_RADEON_890M
$session = [guid]::NewGuid().ToString()
try {
    if (!$Software) { $env:MTB_DX12_REQUIRE_RADEON_890M = '1' }
    $controllers = @(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion)
    [ordered]@{ session=$session; host=$env:COMPUTERNAME; os=[Environment]::OSVersion.VersionString
        cpu=(Get-CimInstance Win32_Processor | Select-Object -First 1).Name; ram=$installed
        controllers=$controllers; mode=$mode; driver=$driverHash; model=$modelHash
    } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$Output/host.json" -Encoding UTF8
    # Reverse the second pair to balance cold start and chronological drift.
    $number = 0
    foreach ($key in @('A','B','B','A')) {
        $number++
        $label = "$number-$key"
        $exe = Join-Path $dirs[$key] 'MTBStudioX Pro.exe'
        $hash = Check-Payload $exe $editors[$key]
        if (Test-Path -LiteralPath $root) { throw 'Profile already exists.' }
        Write-Host "Starting $label $hash on $env:COMPUTERNAME"
        $log = "$Output/$label.txt"
        $start = [datetime]::UtcNow
        & $driver $exe (Join-Path $dirs[$key] "LocalAI\model.gguf") "$Output/$label" --offline $mode | Tee-Object -FilePath $log
        if ($LASTEXITCODE) { throw "Failed GUI pass $label ($LASTEXITCODE)" }
        $text = Get-Content -Raw -LiteralPath $log
        foreach ($marker in @('PASS managed server startup','PASS 14 direct CPU measurement answers','PASS offline DX12 and local Qwen','PASS live Windows image and animated sprite preview','PASS simulated fault','Model reply  |  local-llm:llama-cpp/mtb-local')) {
            if (!$text.Contains($marker)) { throw "Missing $marker in $label" }
        }
        if ($Software) {
            if ($text -notmatch '(?m)^DX12 study = .*WARP software') { throw 'Expected WARP' }
        } elseif ($text -notmatch '(?m)^DX12 study = .*DX12 / .*Radeon.*890M' -or
                  $text -notmatch '(?m)^Editor memory policy = Radeon 890M UMA adaptive .*RAM available MiB [1-9].*DXGI free MiB [1-9]') {
            throw 'Radeon 890M adaptive UMA telemetry missing'
        }
        $rows = @(Import-Csv -LiteralPath "$Output/$label/performance-stages.csv")
        if ($rows.Count -ne 240) { throw "Incomplete timing export in $label" }
        [pscustomobject]@{ session=$session; host=$env:COMPUTERNAME; pass=$label; hash=$hash
            start=$start.ToString('o'); end=[datetime]::UtcNow.ToString('o'); frames=$rows.Count
        } | Export-Csv -NoTypeInformation -Append -LiteralPath "$Output/passes.csv"
        # Preserve the test-created profile outside the editor path. Never delete one.
        [IO.Directory]::Move($root, "$root-$session-$label")
        Write-Host "PASS $label on $env:COMPUTERNAME"
    }
} finally {
    $env:MTB_DX12_REQUIRE_RADEON_890M = $prior
}

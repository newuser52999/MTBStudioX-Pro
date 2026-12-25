# Default: A = 92b5515, B = 1a48ca0. With -Streaming: A = 1a48ca0, B = eef5f08.
# With -Pacing: A = eef5f08, B = 9dd0806 standard, C = 9dd0806 waitable.
# With -Clock: A = eef5f08, B = 011f13d waitable, C = 011f13d scheduled.
# With -Adaptive: A = eef5f08, B = 88e1455 scheduled, C = 88e1455 adaptive, D = 88e1455 standard.
# Use a fresh disposable interactive Windows account. Pass two unpacked
# release directories. The same verified driver controls both editors.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Previous,
    [Parameter(Mandatory)][string]$Current,
    [Parameter(Mandatory)][string]$Output,
    [switch]$Software,
    [switch]$Streaming,
    [switch]$Pacing,
    [switch]$Clock,
    [switch]$Adaptive
)
$ErrorActionPreference = 'Stop'
if ((@($Streaming,$Clock,$Pacing,$Adaptive) | Where-Object { $_ }).Count -gt 1) { throw 'Choose one comparison.' }
function Check-Payload([string]$File, [string]$Expected) {
    $actual = (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash
    if ($actual -ne $Expected) { throw "Unexpected payload $File" }
    return $actual
}
$root = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'MTBStudioX\WindowsNext'
if ((Test-Path -LiteralPath $root) -or (Test-Path -LiteralPath $Output)) { throw 'Use a fresh Windows test account and a new result folder.' }
$dirs = @{ A=(Resolve-Path -LiteralPath $Previous).Path; B=(Resolve-Path -LiteralPath $Current).Path }
$editors = @{ A='987c44a8e35a10d86122d4d3768bf49173262df1ec5fca58e8d7fd77aaf5b62c'; B='462e87e9b4bbd3661de1940fed2a3f4161fcb4da57b0ae04a4bbd2b431cbd966' }
# Each experiment uses a single pinned driver across all passes.
$reference = $dirs.B
$order = @('A','B','B','A','B','A','A','B')
if ($Streaming) {
    $reference = $dirs.A
    $editors = @{ A=$editors.B; B='38e913670bd74c3f03a6d20b935dba278d7d039f41a1144e6feeb95652da09d0' }
    $order = @('A','B','B','A')
}
$expectedDriver = '0e97bf47f927b7d34cfc0047c847c426d2191d61586692f5ddcab390d06a5c8f'
if ($Pacing -or $Clock -or $Adaptive) {
    $dirs.C = $dirs.B
    $editors = @{ A='38e913670bd74c3f03a6d20b935dba278d7d039f41a1144e6feeb95652da09d0'; B='71eb5de6984c1a6e12b65dcfc144bb06252610cbea69545a6bb4125ae18f605f'; C='71eb5de6984c1a6e12b65dcfc144bb06252610cbea69545a6bb4125ae18f605f' }
    $expectedDriver = '34ba228d1f38dabad390a822b3774f3670a4b4cc82056060e34c6f8e4e888e93'
    if ($Clock) {
        $editors.B = 'c24a5c383538fb198d7234e90045b0be59de83fb42c9b89789e7dce5f212ede1'
        $editors.C = 'c24a5c383538fb198d7234e90045b0be59de83fb42c9b89789e7dce5f212ede1'
        $expectedDriver = '0629c4398fe8d0259da645485c561e014ba240c796116ff5be5c7f835d3b97d3'
    }
    if ($Adaptive) {
        $editors.B = 'ff128fe245e95f0bb8a5ef64d2a66779aa0f3a1c1a9aad22b077763914c445ff'
        $editors.C = $editors.B
        $editors.D = $editors.B
        $dirs.D = $dirs.B
        $expectedDriver = '825d1a8e90af6544ca76c710381d7e1eb93aea3048d58ca68ee30aff2b11f5d8'
    }
    # Rotate each editor through early, middle and late positions.
    $order = @('A','B','C','B','C','A','C','A','B')
    # Add the exact candidate without pacing. Use three different positions
    # for each mode and avoid repeating an ordered pair within blocks.
    if ($Adaptive) { $order = @('A','B','D','C','B','C','A','D','C','D','B','A') }
}
$driver = Join-Path $reference 'Diagnostics\ai_managed_gui_live_test.exe'
$driverHash = Check-Payload $driver $expectedDriver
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
$priorPacing = $env:MTB_DX12_FRAME_PACING
$priorProbe = $env:MTB_DX12_PACING_TEST
$session = [guid]::NewGuid().ToString()
try {
    if (!$Software) { $env:MTB_DX12_REQUIRE_RADEON_890M = '1' }
    $env:MTB_DX12_PACING_TEST = if ($Pacing -or $Clock -or $Adaptive) { '1' } else { '0' }
    $controllers = @(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion)
    [ordered]@{ session=$session; host=$env:COMPUTERNAME; os=[Environment]::OSVersion.VersionString
        cpu=(Get-CimInstance Win32_Processor | Select-Object -First 1).Name; ram=$installed
        controllers=$controllers; mode=$mode; streaming=[bool]$Streaming; pacing=[bool]$Pacing; clock=[bool]$Clock; adaptive=[bool]$Adaptive; driver=$driverHash; model=$modelHash
    } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$Output/host.json" -Encoding UTF8
    $number = 0
    foreach ($key in $order) {
        $number++
        $label = "$number-$key"
        $env:MTB_DX12_FRAME_PACING = if ($Adaptive -and $key -eq 'C') { 'adaptive' }
            elseif (($Adaptive -and $key -eq 'B') -or ($Clock -and $key -eq 'C')) { 'scheduled' }
            elseif ($key -eq 'C' -or ($Clock -and $key -eq 'B')) { 'waitable' }
            else { 'standard' }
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
        if ($Pacing -or $Clock -or $Adaptive) {
            $probes = @(Import-Csv -LiteralPath "$Output/$label/playback-ui.csv")
            $playback = @(Import-Csv -LiteralPath "$Output/$label/playback-performance-stages.csv")
            if ($text -notmatch 'PASS 10 second playback' -or $probes.Count -lt 100 -or $playback.Count -lt 20) {
                throw "Incomplete playback capture in $label"
            }
            if ($key -ne 'A') {
                foreach ($prefix in @('', 'playback-')) {
                    $times = @(Import-Csv -LiteralPath "$Output/$label/${prefix}performance-cadence.csv")
                    $expected = if ($prefix) { $playback } else { $rows }
                    if ($times.Count -ne $expected.Count) { throw "Inconsistent timing rows in $label" }
                    for ($j=0; $j -lt $times.Count; $j++) {
                        if ($times[$j].frame_ms -ne $expected[$j].frame_ms -or $times[$j].frame -ne $expected[$j].frame) {
                            throw "Unpaired timing row in $label"
                        }
                        if ((($Pacing -and $key -eq 'B') -or $key -eq 'D') -and $times[$j].paced -ne '0') { throw 'Unexpected waitable control' }
                    }
                    if ($Adaptive -and $prefix) {
                        if ($key -eq 'B' -and @($times | Where-Object { $_.precise -ne '1' }).Count) {
                            throw "Scheduled playback fell back in $label"
                        }
                        if ($key -eq 'C') {
                            $trial = if ($Software) { 'WARP timing test' } else { '890M timing' }
                            if ($text -notmatch "(?m)^Playback timing = .* $trial .* tests [0-9]+ wins [0-9]+ stops [0-9]+") {
                                throw "Missing adaptive timing evidence in $label"
                            }
                            if (@($times | Where-Object { $_.paced -ne '1' }).Count) {
                                throw "Admission fell back in $label"
                            }
                        }
                    }
                    if ($Clock -and $prefix -and $key -eq 'B' -and $times[-1].precise -ne '0') { throw 'Unexpected precise clock in control' }
                    if ($Clock -and $prefix -and $key -eq 'C' -and $times[-1].precise -ne '1') { Write-Warning "Clock fallback in $label" }
                    if ($key -eq 'C' -and $times[-1].paced -ne '1') { Write-Warning "Pacing fallback in $label" }
                }
            }
        }
        [pscustomobject]@{ session=$session; host=$env:COMPUTERNAME; pass=$label; hash=$hash
            start=$start.ToString('o'); end=[datetime]::UtcNow.ToString('o'); frames=$rows.Count
        } | Export-Csv -NoTypeInformation -Append -LiteralPath "$Output/passes.csv"
        # Preserve the test-created profile outside the editor path. Never delete one.
        [IO.Directory]::Move($root, "$root-$session-$label")
        Write-Host "PASS $label on $env:COMPUTERNAME"
    }
} finally {
    $env:MTB_DX12_REQUIRE_RADEON_890M = $prior
    $env:MTB_DX12_FRAME_PACING = $priorPacing
    $env:MTB_DX12_PACING_TEST = $priorProbe
}

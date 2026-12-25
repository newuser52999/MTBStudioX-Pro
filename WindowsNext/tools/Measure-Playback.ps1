# Summarize one completed ten-second GUI capture. This script alone
# cannot establish adapter identity. Retain the native diagnostic logs.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Capture,
    [Parameter(Mandatory)][ValidateSet('standard','waitable','scheduled','adaptive')][string]$Playback
)
$ErrorActionPreference = 'Stop'
function Number([string]$Value) {
    $valueAsDouble = [double]::Parse($Value,[Globalization.NumberStyles]::Float,[Globalization.CultureInfo]::InvariantCulture)
    if ([double]::IsNaN($valueAsDouble) -or [double]::IsInfinity($valueAsDouble) -or $valueAsDouble -lt 0) {
        throw "Invalid timing value $Value"
    }
    return $valueAsDouble
}
function P95([double[]]$Values) {
    if (!$Values.Count) { throw 'No samples' }
    $sorted = @($Values | Sort-Object)
    return $sorted[[int][math]::Ceiling(0.95 * $Values.Count) - 1]
}
$rows = @(Import-Csv -LiteralPath (Join-Path $Capture 'playback-performance-cadence.csv'))
$frames = @(Import-Csv -LiteralPath (Join-Path $Capture 'playback-performance-stages.csv'))
$probes = @(Import-Csv -LiteralPath (Join-Path $Capture 'playback-ui.csv'))
if ($rows.Count -lt 20 -or $rows.Count -gt 240 -or $frames.Count -ne $rows.Count -or $probes.Count -lt 100) {
    throw 'Incomplete playback sample'
}
$delays = @()
$gaps = @()
$precise = 0
$paced = 0
for ($i=0; $i -lt $rows.Count; $i++) {
    $r = $rows[$i]
    if ($r.frame -ne [string]($i+1) -or $r.frame_ms -ne $frames[$i].frame_ms -or $r.frame -ne $frames[$i].frame -or
        $r.precise -notmatch '^[01]$' -or $r.paced -notmatch '^[01]$' -or $r.sequence -notmatch '^[1-9][0-9]*$' -or
        ($i -and [long]$r.sequence -ne (1 + [long]$rows[$i-1].sequence))) { throw "Invalid playback row $i" }
    $precise += [int]$r.precise
    $paced += [int]$r.paced
    if ($r.precise -eq '1' -and $r.paced -ne '1') { throw 'Missing DXGI signal on scheduled frame' }
    $delays += (Number $r.frame_ms) + (Number $r.ready_ms)
    if ($r.interval_ms) { $gaps += Number $r.interval_ms }
    elseif ($i) { throw 'Missing interval between submitted frames' }
}
$last = 0
$changes = 0
$queries = @(for ($i=0; $i -lt $probes.Count; $i++) {
    $probe = $probes[$i]
    $start = Number $probe.start_ms
    if ($probe.sample -ne [string]($i+1) -or $start -lt $last -or $probe.frame_label -notmatch '^[12]$') {
        throw "Invalid playback probe $i"
    }
    if ($i -and $probe.frame_label -ne $probes[$i-1].frame_label) { $changes++ }
    $last = $start
    Number $probe.response_ms
})
if ($last -lt 9500 -or $last -gt 11000 -or $changes -lt 20) { throw 'Incomplete ten-second UI sample' }
$matched = switch ($Playback) {
    'standard'  { $paced -eq 0 -and $precise -eq 0 }
    'waitable'  { $paced -eq $rows.Count -and $precise -eq 0 }
    'scheduled' { $paced -eq $rows.Count -and $precise -eq $rows.Count }
    'adaptive'  { $paced -eq $rows.Count }
}
[pscustomobject]@{
    Requested = $Playback
    ModeMatched = $matched
    Submissions = [long]$rows[-1].sequence
    ObservedLabelChanges = $changes
    RetainedRows = $rows.Count
    WaitableRows = $paced
    PreciseRows = $precise
    P95CompletionGapMs = P95 $gaps
    P95WorkPlusAdmissionMs = P95 $delays
    P95LabelQueryMs = P95 $queries
}

# Exercise the same button the user clicks. Run on a hosted Windows desktop
# without a sound endpoint, after the GPU tests and before the test GL driver.
param([Parameter(Mandatory)][int]$ProcessId,[Parameter(Mandatory)][string]$Folder)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
$proc = Get-Process -Id $ProcessId
$root = [System.Windows.Automation.AutomationElement]::FromHandle($proc.MainWindowHandle)
$gpu = Join-Path $Folder 'GPU-report.zip'
$report = Join-Path $Folder 'PC-report.zip'
$hash = (Get-FileHash -LiteralPath $gpu).Hash
foreach ($label in 'Test audio','Retest audio') {
    $filter = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::NameProperty, $label)
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        Start-Sleep -Milliseconds 300
        $button = $root.FindFirst([System.Windows.Automation.TreeScope]::Descendants,$filter)
        if ($timer.Elapsed.TotalSeconds -gt 15) { throw "Missing button $label" }
    } until ($button -and $button.Current.IsEnabled)
    $before = if (Test-Path $report) { (Get-Item $report).LastWriteTimeUtc }
    $button.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    do {
        Start-Sleep -Milliseconds 500
        if ($proc.HasExited -or $timer.Elapsed.TotalSeconds -gt 200) { throw "$label did not finish" }
    } until ((Test-Path $report) -and (Get-Item $report).LastWriteTimeUtc -ne $before)
    $dest = "evidence/$label"
    Expand-Archive -LiteralPath $report -DestinationPath $dest
    $items = @(Get-ChildItem -LiteralPath $dest -File -Recurse)
    if ($items.Count -ne 6 -or ($items.Extension -ne '.txt')) { throw 'Expected six text reports' }
    $text = Get-Content "$dest/Audio.txt" -Raw
    Write-Host $text
    foreach ($expected in 'MTBStudioX Pro 2026.12.24.171','Editor self-test: PASS','Movie Studio timeline: PASS','Voice Studio WAV: created','Live audio output: unconfirmed','Listening result: No live audio output') {
        if (!$text.Contains($expected)) { throw "Missing audio evidence $expected" }
    }
    if ($text.Contains($env:USERPROFILE) -or (Get-FileHash -LiteralPath $gpu).Hash -ne $hash) { throw 'Unexpected profile data or changed GPU archive' }
    if ((Get-Content "$dest/Results.txt" -Raw) -ne (Get-Content "$Folder/Results.txt" -Raw)) { throw 'Missing GPU evidence' }
    Write-Host "PASS $label via installed editor, offline mixer and unconfirmed output"
}
Copy-Item $report 'evidence/PC-report.zip'

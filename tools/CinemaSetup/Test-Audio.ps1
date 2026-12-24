# Exercise the same button the user clicks. Run on a hosted Windows desktop
# without a sound endpoint, after the GPU tests and before the test GL driver.
param([Parameter(Mandatory)][int]$ProcessId,[Parameter(Mandatory)][string]$Folder,[Parameter(Mandatory)][string]$BuildVersion)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
# Flat WinForms buttons expose the default action via MSAA on older
# Windows UI Automation providers, which do not offer InvokePattern.
Add-Type -ReferencedAssemblies 'Accessibility' -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using Accessibility;
public static class InstalledCheckButton {
    [DllImport("oleacc.dll")]
    static extern int AccessibleObjectFromWindow(IntPtr hwnd, uint id, ref Guid iid,
        [MarshalAs(UnmanagedType.Interface)] out IAccessible value);
    public static void Click(int handle, string label) {
        if(handle==0)throw new InvalidOperationException("No button handle");
        var id = typeof(IAccessible).GUID;
        IAccessible button;
        Marshal.ThrowExceptionForHR(AccessibleObjectFromWindow(new IntPtr(handle),0xfffffffc,ref id,out button));
        if(button.get_accName(0)!=label)throw new InvalidOperationException("Unexpected button");
        button.accDoDefaultAction(0);
    }
}
'@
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
    Write-Host "$label via $($button.Current.ClassName)"
    if ($button.Current.ProcessId -ne $ProcessId) { throw 'Wrong window' }
    [InstalledCheckButton]::Click($button.Current.NativeWindowHandle, $label)
    do {
        Start-Sleep -Milliseconds 500
        if ($proc.HasExited -or $timer.Elapsed.TotalSeconds -gt 200) { throw "$label did not finish" }
        $errorCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::Text)
        $errors = $root.FindAll([System.Windows.Automation.TreeScope]::Descendants, $errorCondition) | Where-Object { $_.Current.Name -like 'Audio check incomplete*' }
        if ($errors) { throw ($errors | ForEach-Object { $_.Current.Name }) }
    } until ((Test-Path $report) -and (Get-Item $report).LastWriteTimeUtc -ne $before)
    $dest = "evidence/$label"
    Expand-Archive -LiteralPath $report -DestinationPath $dest
    $items = @(Get-ChildItem -LiteralPath $dest -File -Recurse)
    if ($items.Count -ne 6 -or ($items.Extension -ne '.txt')) { throw 'Expected six text reports' }
    $text = Get-Content "$dest/Audio.txt" -Raw
    Write-Host $text
    foreach ($expected in "MTBStudioX Pro $BuildVersion",'Editor self-test: PASS','Movie Studio timeline: PASS','Voice Studio WAV: created','Live audio output: unconfirmed','Listening result: No live audio output') {
        if (!$text.Contains($expected)) { throw "Missing audio evidence $expected" }
    }
    if ($text.Contains($env:USERPROFILE) -or (Get-FileHash -LiteralPath $gpu).Hash -ne $hash) { throw 'Unexpected profile data or changed GPU archive' }
    if ((Get-Content "$dest/Results.txt" -Raw) -ne (Get-Content "$Folder/Results.txt" -Raw)) { throw 'Missing GPU evidence' }
    Write-Host "PASS $label via installed editor, offline mixer and unconfirmed output"
}
Copy-Item $report 'evidence/PC-report.zip'

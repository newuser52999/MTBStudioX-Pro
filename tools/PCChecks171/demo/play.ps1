# Real desktop check on a disposable Windows VM. Address only the verified
# editor process, using its standard Windows UI Automation controls.
param([Parameter(Mandatory)][string]$Editor,[Parameter(Mandatory)][string]$Project)
$ErrorActionPreference='Stop'
if ($env:RUNNER_ENVIRONMENT -ne 'github-hosted') { throw 'CI only' }
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Runtime.InteropServices;
public static class DemoShot {
    [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr window,IntPtr dc,uint flags);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window,out Rectangle rect);
    public static void Save(IntPtr window,string file) {
        Rectangle bounds;
        if(!GetWindowRect(window,out bounds))throw new Exception("No editor bounds");
        using(var bitmap=new Bitmap(bounds.Width-bounds.X,bounds.Height-bounds.Y))
        using(var g=Graphics.FromImage(bitmap)) {
            var hdc=g.GetHdc();
            try { if(!PrintWindow(window,hdc,2))throw new Exception("Window screenshot failed"); }
            finally {g.ReleaseHdc(hdc);}
            bitmap.Save(file, System.Drawing.Imaging.ImageFormat.Png);
        }
    }
}
'@
# Select the Movie Studio workspace for this disposable profile.
$pref='HKCU:\Software\MTBStudioX\MTBStudioX Pro Editor\studio'
$null = New-Item -Path $pref -Force
$null = New-ItemProperty -Path $pref -Name 'last' -Value 6 -PropertyType DWord
$env:QT_ACCESSIBILITY = '1'
$app = Start-Process -FilePath $Editor -ArgumentList "`"$Project`"" -PassThru
$null = $app.Handle
$wait = [Diagnostics.Stopwatch]::StartNew()
do {
    Start-Sleep -Milliseconds 300
    $app.Refresh()
    if ($app.HasExited -or $wait.Elapsed.TotalSeconds -gt 40) { throw "No project window: $($app.MainWindowTitle)" }
} until ($app.MainWindowTitle -eq 'Cinema - MTBStudioX Pro Editor' -and $app.Responding)
$window = [System.Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle)
$scope = [System.Windows.Automation.TreeScope]::Descendants
function Wait-Control([string]$Name,[int]$Seconds) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $match = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::NameProperty, $Name)
    while ($timer.Elapsed.TotalSeconds -lt $Seconds) {
        $node = $window.FindFirst($scope,$match)
        if ($node -and $node.Current.IsEnabled -and !$node.Current.IsOffscreen -and $node.Current.ProcessId -eq $app.Id) { return $node }
        Start-Sleep -Milliseconds 200
    }
    $names = $window.FindAll($scope,[System.Windows.Automation.Condition]::TrueCondition) | ForEach-Object { $_.Current.Name } | Where-Object { $_ } | Select-Object -First 55
    Write-Host ($names -join ' | ')
    throw "Missing $Name"
}
Start-Sleep -Seconds 2
[DemoShot]::Save($app.MainWindowHandle, "$PWD\play-evidence\project.png")
$null = Wait-Control 'Add asset clip' 10
$play = Wait-Control 'Play' 10
$clock = [Diagnostics.Stopwatch]::StartNew()
$play.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
$null = Wait-Control 'Pause' 5
Start-Sleep -Milliseconds 3550
[DemoShot]::Save($app.MainWindowHandle, "$PWD\play-evidence\playing.png")
$null = Wait-Control 'Play' 25
if ($clock.Elapsed.TotalSeconds -lt 8.5) { throw 'Unexpectedly short playback' }
Write-Host "Movie Studio returned to Play after $($clock.Elapsed.TotalSeconds) seconds"
if (!$app.CloseMainWindow() -or !$app.WaitForExit(20000) -or $app.ExitCode -ne 0) { throw 'Unclean editor exit' }
Write-Host 'PASS real Windows desktop playback controls and clean shutdown'

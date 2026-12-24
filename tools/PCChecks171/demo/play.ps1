# Real desktop check on a disposable Windows VM. Address only the verified
# editor process, using its standard Windows UI Automation controls.
param([Parameter(Mandatory)][string]$Editor,[Parameter(Mandatory)][string]$Project,[ValidateSet("split","continuous")][string]$Mode)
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
    public static int Sample(IntPtr window,string file) {
        Rectangle bounds;
        if(!GetWindowRect(window,out bounds))throw new Exception("No editor bounds");
        using(var bitmap=new Bitmap(bounds.Width-bounds.X,bounds.Height-bounds.Y))
        using(var g=Graphics.FromImage(bitmap)) {
            var hdc=g.GetHdc();
            try { if(!PrintWindow(window,hdc,2))throw new Exception("Window screenshot failed"); }
            finally {g.ReleaseHdc(hdc);}
            // The Ember movie has a warm sky and sand on every shot. Count
            // warm pixels across the center. Calibrate against the paused
            // first frame so an empty UI or clipped viewport cannot pass.
            int warm = 0;
            for(int y = bitmap.Height/4; y < bitmap.Height*3/4; y+=6)
                for(int x=bitmap.Width/4; x<bitmap.Width*3/4; x+=6) {
                    Color c=bitmap.GetPixel(x,y);
                    if(c.R>135 && c.R>c.B+40 && c.G>60) warm++;
                }
            if(!String.IsNullOrEmpty(file)) bitmap.Save(file, System.Drawing.Imaging.ImageFormat.Png);
            return warm;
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
$folder = New-Item -ItemType Directory -Path "play-evidence/$Mode"
Start-Sleep -Seconds 2
$null = Wait-Control 'Add asset clip' 10
$hide = $window.FindFirst($scope,[System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::NameProperty,'Hide All'))
if ($hide -and $hide.Current.IsEnabled) {
    $hide.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 800
}
$stop = Wait-Control 'Stop' 10
$stop.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
Start-Sleep -Milliseconds 1400
$initial = [DemoShot]::Sample($app.MainWindowHandle, "$folder/paused.png")
if ($initial -lt 200) { throw "No warm pixels in paused first frame ($initial)" }
$play = Wait-Control 'Play' 10
$clock = [Diagnostics.Stopwatch]::StartNew()
$play.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
$null = Wait-Control 'Pause' 5
$rows = @()
$saveAt = [Collections.Generic.Queue[int]]::new()
foreach ($ms in @(1700,2900,3200,3500,4100,4850,5300,5700,6800,8300)) { $saveAt.Enqueue($ms) }
while ($clock.ElapsedMilliseconds -lt 8750) {
    $ms = $clock.ElapsedMilliseconds
    $name = ''
    if ($saveAt.Count -and $ms -ge $saveAt.Peek()) {
        $name = "$folder/t$($saveAt.Dequeue()).png"
    }
    $warm = [DemoShot]::Sample($app.MainWindowHandle, $name)
    $rows += [pscustomobject]@{ ms=$ms; warm=$warm; initial=$initial; visible=($warm -gt $initial/5) }
    Start-Sleep -Milliseconds 75
}
$rows | Export-Csv -Path "$folder/samples.csv" -NoTypeInformation
$blank = @($rows | Where-Object { !$_.visible })
$null = Wait-Control 'Play' 25
if ($clock.Elapsed.TotalSeconds -lt 8.5) { throw 'Unexpectedly short playback' }
Write-Host "$Mode returned to Play after $($clock.Elapsed.TotalSeconds) seconds. Samples $($rows.Count), blank $($blank.Count)."
if (!$app.CloseMainWindow() -or !$app.WaitForExit(20000) -or $app.ExitCode -ne 0) { throw 'Unclean editor exit' }
if ($rows.Count -lt 30 -or $saveAt.Count) { throw 'Insufficient samples' }
if ($Mode -eq 'continuous' -and $blank.Count) { throw 'Missing continuous preview' }
Write-Host 'PASS real Windows desktop playback controls and clean shutdown'

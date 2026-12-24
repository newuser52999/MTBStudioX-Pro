# Only use the installer and portable directory from the same trusted editor build.
param(
    [Parameter(Mandatory)][string]$Installer,
    [Parameter(Mandatory)][string]$App,
    [Parameter(Mandatory)][string]$Output
)
$ErrorActionPreference = 'Stop'
$Installer = (Resolve-Path -LiteralPath $Installer).Path
$App = (Resolve-Path -LiteralPath $App).Path.TrimEnd('\')
$Output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if ((Split-Path $Installer -Leaf) -notmatch '^MTBStudioX-Pro-Editor-(\d+\.\d+\.\d+\.\d+)-x64-setup\.exe$') {
    throw 'Expected a versioned MTBStudioX x64 installer'
}
$version = [version]$Matches[1]
foreach ($name in 'MTBStudioX Editor.exe','MTBStudioX Pro.exe','media/ffmpeg.exe','media/ffprobe.exe','platforms/qwindows.dll') {
    if (!(Test-Path -LiteralPath (Join-Path $App $name) -PathType Leaf)) { throw "Missing $name" }
}
if (Test-Path -LiteralPath (Join-Path $App 'opengl32.dll')) { throw 'Do not package a test OpenGL driver' }
$files = Get-ChildItem -LiteralPath $App -Recurse -File | Sort-Object FullName | ForEach-Object {
    $path = $_.FullName.Substring($App.Length + 1).Replace('\','/')
    (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant() + '  ' + $path
}
$sha = (Get-FileHash -LiteralPath $Installer -Algorithm SHA256).Hash.ToLowerInvariant()
[string]$work = (New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid()))).FullName
try {
    $files | Set-Content -LiteralPath "$work\checksums.txt" -Encoding utf8
    @"
internal static class Package {
    public const string Version = "$version";
    public const string Build = "$($version.Revision)";
    public const string SetupHash = "$sha";
}
"@ | Set-Content -LiteralPath "$work\Package.cs" -Encoding utf8
    $compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
    & $compiler /nologo /target:winexe /platform:x64 /optimize+ /codepage:65001 /warnaserror+ `
        "/win32manifest:$PSScriptRoot\app.manifest" "/out:$Output" "/resource:$Installer,Setup" `
        "/resource:$work\checksums.txt,Checksums" /r:System.Windows.Forms.dll /r:System.Drawing.dll `
        /r:System.Management.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll `
        "$work\Package.cs" "$PSScriptRoot\CinemaCheck.cs" "$PSScriptRoot\Window.cs" "$PSScriptRoot\AudioCheck.cs"
    if ($LASTEXITCODE) { throw 'Launcher compilation failed' }
    "Bundled editor $version with $($files.Count) verified files"
    Get-FileHash -LiteralPath $Output -Algorithm SHA256 | Format-List
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force
}

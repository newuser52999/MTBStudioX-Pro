param([Parameter(Mandatory=$true)][string]$Installer)
$ErrorActionPreference = 'Stop'
$Installer = (Resolve-Path -LiteralPath $Installer).Path
if ((Get-FileHash -LiteralPath $Installer -Algorithm SHA256).Hash -ne '4e7e266e24c142e3c0c45055869f9db99a3c0e92b246451ba0fc9e8a9877f51d') {
  throw 'Expected the verified Windows editor installer from build 326.'
}
Push-Location $PSScriptRoot
try {
  $compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
  & $compiler /nologo /target:winexe /platform:x64 /optimize+ /codepage:65001 /win32manifest:app.manifest /out:MTBStudioX-Cinema-GPU-Setup.exe "/resource:$Installer,Setup" /resource:checksums.txt,Checksums /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Management.dll /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll CinemaCheck.cs Window.cs
  if ($LASTEXITCODE) { throw 'Compilation failed' }
} finally { Pop-Location }

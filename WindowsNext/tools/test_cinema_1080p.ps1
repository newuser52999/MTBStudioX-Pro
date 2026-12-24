# Run in a separate pwsh process. CI uses a private copy with a software GL
# driver, leaving the portable folder and the installer inputs untouched.
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Folder,
  [string]$Archive,
  [ValidateSet('1080p','1440p','4k','8k')][string]$Resolution = '1080p',
  [switch]$Software
)
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$Folder = (New-Item -ItemType Directory -Path $Folder).FullName
function Expand-TestDependency($Url, $Sha256, $Name) {
  $file = Join-Path $Folder ($Url.Split('/')[-1])
  curl.exe --fail --silent --show-error --location --retry 3 --max-time 180 -o $file $Url
  if ($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $file).Hash -ne $Sha256) {
    throw "Failed to download or verify $Name"
  }
  $dest = Join-Path $Folder $Name
  7z.exe x -y "-o$dest" $file | Out-Null
  if ($LASTEXITCODE -ne 0) { throw "Could not extract $Name" }
  return $dest
}
if ($Software) {
  $mesa = Expand-TestDependency 'https://github.com/pal1000/mesa-dist-win/releases/download/26.3.2/mesa3d-26.3.2-release-msvc.7z' 'c84f03ab5732298821e9d72c9d459f5301a1f1a98ce9a195f0e5fabfc8056d08' 'mesa'
  $gl = Get-ChildItem $mesa -Recurse -Filter opengl32.dll | Where-Object { $_.Directory.Name -eq 'x64' } | Select-Object -First 1
  if (!$gl) { throw 'Missing x64 OpenGL' }
  $app = Join-Path $Folder 'editor'
  Copy-Item -LiteralPath (Split-Path $Exe) -Destination $app -Recurse
  Copy-Item -Path (Join-Path $gl.DirectoryName '*.dll') -Destination $app
  Copy-Item -LiteralPath $gl.FullName -Destination (Join-Path $app 'opengl32sw.dll')
  $Exe = Join-Path $app (Split-Path $Exe -Leaf)
  $env:QT_OPENGL = 'software'
  $env:GALLIUM_DRIVER = 'llvmpipe'
}
$env:QT_QPA_PLATFORM = 'windows'
$media = Join-Path (Split-Path $Exe) 'media'
$encoder = Join-Path $media 'ffmpeg.exe'
$probeTool = Join-Path $media 'ffprobe.exe'
# The editor and verification must both work without FFmpeg on PATH.
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
& $encoder -version | Select-Object -First 1
function Test-Resolution([string]$Label, [int]$Width, [int]$Height, [int]$Frames) {
  $take = Join-Path $Folder $Label
  Write-Host "Rendering $Width x $Height"
  $report = Join-Path $take 'cinema-test.txt'
  $editor = Start-Process -FilePath $Exe -ArgumentList "--cinema-test-$Label", ("`"$take`"") -PassThru
  $null = $editor.Handle
  $watch = [Diagnostics.Stopwatch]::StartNew()
  while (!$editor.WaitForExit(30000)) {
    if (Test-Path -LiteralPath $report) { Get-Content -LiteralPath $report -Tail 1 }
    if ($watch.Elapsed.TotalMinutes -gt 22) {
      $editor.Kill($true)
      throw "$Label render timeout"
    }
  }
  $editor.WaitForExit()
  Get-Content -LiteralPath $report
  if ($editor.ExitCode -ne 0 -or !(Select-String -LiteralPath $report -Pattern '^RESULT PASS$' -Quiet)) {
    throw "Cinema test failed (exit $($editor.ExitCode))"
  }
  $project = Join-Path $take 'Cinema/Export/Cinema'
  $films = @(Get-ChildItem $project -Recurse -Filter preview.mp4)
  if ($films.Count -ne 1) { throw 'Expected one film in the exported project' }
  $film = $films[0].FullName
  $probe = & $probeTool -v error -threads 4 -count_frames -show_streams -of json $film | ConvertFrom-Json
  if ($LASTEXITCODE -ne 0 -or $probe.streams.Count -ne 1) { throw 'Expected one stream' }
  $v = $probe.streams[0]
  $v | Select-Object codec_name,width,height,pix_fmt,avg_frame_rate,nb_read_frames,duration | Format-List
  if ($v.codec_name -ne 'h264' -or $v.width -ne $Width -or $v.height -ne $Height -or
      $v.pix_fmt -ne 'yuv420p' -or $v.avg_frame_rate -ne '24/1' -or
      $v.nb_read_frames -ne $Frames -or [double]$v.duration -ne ($Frames / 24)) { throw "Unexpected $Label output" }
  # Decode every frame strictly. Count distinct decoded pictures to catch frozen output.
  $hashes = & $encoder -v error -xerror -threads 4 -i $film -f framemd5 - | Where-Object { $_ -match '^0,' } | ForEach-Object { $_.Split(',')[-1].Trim() }
  if ($LASTEXITCODE -ne 0 -or $hashes.Count -ne $Frames -or ($hashes | Sort-Object -Unique).Count -ne $Frames) {
    throw "Corrupt or frozen $Label output"
  }
  Write-Host "Verified $Frames frames of ${Width}x${Height} H.264 at 24 fps"
  if ($Archive) {
    Compress-Archive -LiteralPath $project,$report,(Join-Path $take 'cinema.png'),(Join-Path $take 'timeline.png') -DestinationPath $Archive
  }
}
switch ($Resolution) {
  '1080p' { Test-Resolution $Resolution 1920 1080 216 }
  '1440p' { Test-Resolution $Resolution 2560 1440 216 }
  '4k'    { Test-Resolution $Resolution 3840 2160 216 }
  '8k'    { Test-Resolution $Resolution 7680 4320 24 }
}

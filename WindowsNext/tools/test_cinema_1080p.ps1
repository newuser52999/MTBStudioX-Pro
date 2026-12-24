# Run in a separate pwsh process. CI uses a private copy with a software GL
# driver, leaving the portable folder and the installer inputs untouched.
param(
  [Parameter(Mandatory)][string]$Exe,
  [Parameter(Mandatory)][string]$Folder,
  [string]$Archive,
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
  $codec = Expand-TestDependency 'https://github.com/GyanD/codexffmpeg/releases/download/9.1/ffmpeg-9.1-essentials_build.zip' 'b9bbbb3acece000cbeec994f856649354e52c773807841e78908374b24d658fd' 'codec'
  $gl = Get-ChildItem $mesa -Recurse -Filter opengl32.dll | Where-Object { $_.Directory.Name -eq 'x64' } | Select-Object -First 1
  $bin = Get-ChildItem $codec -Recurse -Filter ffmpeg.exe | Select-Object -First 1
  if (!$gl -or !$bin) { throw 'Missing x64 OpenGL or FFmpeg' }
  $app = Join-Path $Folder 'editor'
  Copy-Item -LiteralPath (Split-Path $Exe) -Destination $app -Recurse
  Copy-Item -Path (Join-Path $gl.DirectoryName '*.dll') -Destination $app
  Copy-Item -LiteralPath $gl.FullName -Destination (Join-Path $app 'opengl32sw.dll')
  $Exe = Join-Path $app (Split-Path $Exe -Leaf)
  $env:QT_OPENGL = 'software'
  $env:GALLIUM_DRIVER = 'llvmpipe'
  $env:PATH = "$($bin.DirectoryName);$env:PATH"
}
$env:QT_QPA_PLATFORM = 'windows'
ffmpeg -version | Select-Object -First 1
$take = Join-Path $Folder 'Full HD'
$report = Join-Path $take 'cinema-test.txt'
$editor = Start-Process -FilePath $Exe -ArgumentList '--cinema-test-1080p', ("`"$take`"") -PassThru
$null = $editor.Handle
$watch = [Diagnostics.Stopwatch]::StartNew()
while (!$editor.WaitForExit(30000)) {
  if (Test-Path -LiteralPath $report) { Get-Content -LiteralPath $report -Tail 1 }
  if ($watch.Elapsed.TotalMinutes -gt 17) {
    $editor.Kill($true)
    throw 'Full HD render timeout'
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
$probe = ffprobe -v error -count_frames -show_streams -of json $film | ConvertFrom-Json
if ($LASTEXITCODE -ne 0 -or $probe.streams.Count -ne 1) { throw 'Expected one stream' }
$v = $probe.streams[0]
$v | Select-Object codec_name,width,height,pix_fmt,avg_frame_rate,nb_read_frames,duration | Format-List
if ($v.codec_name -ne 'h264' -or $v.width -ne 1920 -or $v.height -ne 1080 -or
    $v.pix_fmt -ne 'yuv420p' -or $v.avg_frame_rate -ne '24/1' -or
    $v.nb_read_frames -ne '216' -or [double]$v.duration -ne 9) { throw 'Unexpected Full HD output' }
# Decode every frame strictly. Count distinct decoded pictures to catch frozen output.
$hashes = ffmpeg -v error -xerror -i $film -f framemd5 - | Where-Object { $_ -match '^0,' } | ForEach-Object { $_.Split(',')[-1].Trim() }
if ($LASTEXITCODE -ne 0 -or $hashes.Count -ne 216 -or ($hashes | Sort-Object -Unique).Count -lt 210) {
  throw 'Corrupt or frozen Full HD output'
}
Write-Host 'Verified 216 frames of 1920x1080 H.264 at 24 fps'
if ($Archive) {
  Compress-Archive -LiteralPath $project,$report,(Join-Path $take 'cinema.png'),(Join-Path $take 'timeline.png') -DestinationPath $Archive
}

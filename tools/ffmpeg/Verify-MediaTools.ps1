[CmdletBinding()]
param(
 [Parameter(Mandatory=$true)][string]$Media,
 [string]$App,
 [switch]$Run,
 [switch]$RequireAmf
)
$ErrorActionPreference='Stop'
$failed=0
function Check([string]$Name,[bool]$Ok,[string]$Detail=''){
 if($Ok){Write-Host "PASS $Name"}else{$script:failed++;Write-Host "FAIL $Name $Detail" -ForegroundColor Red}
}
if(!(Test-Path -LiteralPath $Media -PathType Container)){throw "Media directory not found: $Media"}
foreach($name in @('ffmpeg.exe','ffprobe.exe','LICENSE','README.txt')){
 $p=Join-Path $Media $name
 Check "present $name" (Test-Path -LiteralPath $p -PathType Leaf)
}
foreach($name in @('x264-GPLv2.txt','x265-GPLv2.txt','libaom-BSD-2-Clause.txt','libaom-PATENTS.txt','zlib.txt','amf-headers-MIT.txt','libvpl-MIT.txt')){
 Check "licence $name" (Test-Path -LiteralPath (Join-Path (Join-Path $Media 'licenses') $name) -PathType Leaf)
}
$system=@('advapi32.dll','avicap32.dll','avrt.dll','bcrypt.dll','crypt32.dll','gdi32.dll','kernel32.dll','msvcrt.dll','ole32.dll','oleaut32.dll','psapi.dll','secur32.dll','shell32.dll','shlwapi.dll','user32.dll','uuid.dll','winmm.dll','ws2_32.dll','iphlpapi.dll','msimg32.dll','ncrypt.dll','wldap32.dll')
$nvidia=@('nvcuda.dll','nvcuvid.dll','nvencodeapi.dll','nvencodeapi64.dll','--enable-cuda','--enable-cuda-llvm','--enable-ffnvcodec','--enable-nvdec','--enable-nvenc','--enable-cuvid','--enable-libnpp')
foreach($name in @('ffmpeg.exe','ffprobe.exe')){
 $p=Join-Path $Media $name
 if(!(Test-Path -LiteralPath $p -PathType Leaf)){continue}
 $b=[IO.File]::ReadAllBytes($p)
 $pe=if($b.Length -ge 64){[BitConverter]::ToInt32($b,0x3c)}else{-1}
 $valid=$b.Length -ge 512 -and $b[0] -eq 0x4d -and $b[1] -eq 0x5a -and $pe -ge 64 -and $pe+26 -lt $b.Length -and [BitConverter]::ToUInt32($b,$pe) -eq 0x4550 -and [BitConverter]::ToUInt16($b,$pe+4) -eq 0x8664 -and [BitConverter]::ToUInt16($b,$pe+24) -eq 0x20b
 Check "$name x64 PE" $valid
 $raw=[Text.Encoding]::GetEncoding(28591).GetString($b).Replace([string][char]0,'')
 $hits=@($nvidia | Where-Object {$raw.IndexOf($_,[StringComparison]::OrdinalIgnoreCase) -ge 0})
 Check "$name no NVIDIA/CUDA markers" ($hits.Count -eq 0) ($hits -join ',')
 foreach($flag in @('--enable-amf','--enable-libvpl','--enable-libx264','--enable-libx265','--enable-libaom')){
  Check "$name $flag" ($raw.Contains($flag))
 }
 $hash=(Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLowerInvariant()
 Write-Host "INFO $name SHA256 $hash"
}
$extra=@(Get-ChildItem -LiteralPath $Media -Recurse -File | Where-Object {$_.Extension -in '.dll','.exe' -and $_.Name -notin 'ffmpeg.exe','ffprobe.exe'})
Check 'no extra DLLs or executables in media' ($extra.Count -eq 0) (($extra.FullName)-join ',')
if($App -and (Test-Path -LiteralPath $App -PathType Container)){
 $duplicates=@(Get-ChildItem -LiteralPath $App -Recurse -File | Where-Object {
  ($_.Name -in 'ffmpeg.exe','ffprobe.exe' -and $_.DirectoryName -ne (Resolve-Path -LiteralPath $Media).Path) -or
  $_.Name -match '^(nvcuda|nvcuvid|nvencodeapi|cudart)'
 })
 Check 'no duplicate tools or NVIDIA files in app' ($duplicates.Count -eq 0) (($duplicates.FullName)-join ',')
}
if($Run){
 $ff=Join-Path $Media 'ffmpeg.exe';$fp=Join-Path $Media 'ffprobe.exe'
 foreach($tool in @($ff,$fp)){
  if(Test-Path -LiteralPath $tool){
   & $tool -hide_banner -version *> $null
   Check "$([IO.Path]::GetFileName($tool)) starts" ($LASTEXITCODE -eq 0)
  }
 }
 if(Test-Path -LiteralPath $ff){
  $conf=& $ff -hide_banner -buildconf 2>&1 | Out-String
  Check 'runtime build has no NVIDIA options' (@($nvidia | Where-Object {$conf.Contains($_)}).Count -eq 0)
  $enc=& $ff -hide_banner -encoders 2>&1 | Out-String
  foreach($codec in @('libx264','libx265','libaom-av1','aac','png')){Check "encoder $codec" ($enc -match "(?m)^\s*\S+\s+$([regex]::Escape($codec))\s")}
  $amfArgs=@('-hide_banner','-v','error','-f','lavfi','-i','color=size=128x72:rate=24','-frames:v','1','-c:v','h264_amf','-f','null','-')
  # Windows PowerShell 5 converts native stderr to ErrorRecords. Keep an
  # optional AMF init failure from terminating before the CPU fallback test.
  $savedPreference=$ErrorActionPreference
  try {
   $ErrorActionPreference='Continue'
   $amfOutput=(& $ff @amfArgs 2>&1 | Out-String)
   $amfExit=$LASTEXITCODE
  } finally { $ErrorActionPreference=$savedPreference }
  $amf=($amfExit -eq 0)
  if($RequireAmf){Check 'AMD AMF hardware encode' $amf ($amfOutput.Trim())}
  elseif($amf){Check 'AMD AMF hardware encode' $true}
  else{Write-Host "INFO AMD AMF unavailable (exit $amfExit); CPU fallback will be tested. $($amfOutput.Trim())"}
  # Always test the independent software path, even when AMF cannot initialize.
  $savedPreference=$ErrorActionPreference
  try {
   $ErrorActionPreference='Continue'
   $cpuOutput=(& $ff -hide_banner -v error -f lavfi -i 'testsrc2=size=128x72:rate=24' -frames:v '1' -c:v 'libx264' -f null '-' 2>&1 | Out-String)
   $cpuExit=$LASTEXITCODE
  } finally { $ErrorActionPreference=$savedPreference }
  Check 'CPU H.264 fallback' ($cpuExit -eq 0) ($cpuOutput.Trim())
 }
}
Write-Host "$($failed) failed"
exit [int]($failed -gt 0)

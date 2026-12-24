function Get-CinemaTestDriver([string]$Folder) {
  $Url = 'https://github.com/pal1000/mesa-dist-win/releases/download/26.3.2/mesa3d-26.3.2-release-msvc.7z'
  $Sha256 = 'c84f03ab5732298821e9d72c9d459f5301a1f1a98ce9a195f0e5fabfc8056d08'
  $Name = 'mesa'
  $file = Join-Path $Folder ($Url.Split('/')[-1])
  curl.exe --fail --silent --show-error --location --retry 3 --max-time 180 -o $file $Url
  if ($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $file).Hash -ne $Sha256) {
    throw "Failed to download or verify $Name"
  }
  $dest = Join-Path $Folder $Name
  7z.exe x -y "-o$dest" $file | Out-Null
  if ($LASTEXITCODE -ne 0) { throw "Could not extract $Name" }
  $gl = Get-ChildItem $dest -Recurse -Filter opengl32.dll | Where-Object { $_.Directory.Name -eq 'x64' } | Select-Object -First 1
  if (!$gl) { throw 'Missing x64 OpenGL' }
  return $gl
}

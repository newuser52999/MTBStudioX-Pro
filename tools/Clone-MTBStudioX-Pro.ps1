# MTBStudioX Pro — Windows repository clone / update helper
# Usage: powershell -ExecutionPolicy Bypass -File .\Clone-MTBStudioX-Pro.ps1
# Optional: -Destination 'C:\MTBStudioX-Pro'
[CmdletBinding()]
param([string]$Destination = 'C:\MTBStudioX-Pro')
$ErrorActionPreference = 'Stop'
$remote = 'https://github.com/newuser52999/MTBStudioX-Pro.git'
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw 'Git is not installed or is missing from PATH. Install Git for Windows first.'
}
$resolved = [System.IO.Path]::GetFullPath($Destination)
if ([System.IO.Directory]::Exists($resolved)) {
    $existing = @(Get-ChildItem -LiteralPath $resolved -Force)
    if ($existing.Count -gt 0) {
        $gitDir = Join-Path $resolved '.git'
        if (-not (Test-Path -LiteralPath $gitDir)) {
            throw "Destination already contains files and is not a Git clone: $resolved. Choose an empty folder; existing files were not changed."
        }
        $origin = (& git -C $resolved remote get-url origin 2>&1 | Out-String).Trim()
        if ($LASTEXITCODE -ne 0 -or $origin -notin @($remote, 'git@github.com:newuser52999/MTBStudioX-Pro.git', 'https://github.com/newuser52999/MTBStudioX-Pro')) {
            throw "Existing Git folder has a different origin: $origin. Nothing was changed."
        }
        $branch = (& git -C $resolved branch --show-current | Out-String).Trim()
        if ($LASTEXITCODE -ne 0 -or $branch -ne 'main') { throw "Current branch is '$branch', expected 'main'. Nothing was changed." }
        $dirty = & git -C $resolved status --porcelain
        if ($LASTEXITCODE -ne 0) { throw 'Unable to inspect local changes.' }
        if ($dirty) { throw 'Local modifications detected. Commit/stash/backup them before updating. Nothing was changed.' }
        $head = (& git -C $resolved rev-parse HEAD | Out-String).Trim()
        if ($LASTEXITCODE -ne 0 -or -not $head) { throw 'Unable to inspect current commit.' }
        & git -C $resolved fetch origin main
        if ($LASTEXITCODE -ne 0) { throw 'Git fetch failed.' }
        & git -C $resolved merge --ff-only origin/main
        if ($LASTEXITCODE -ne 0) { throw 'Fast-forward was not possible. No forced merge was performed.' }
        Write-Host "Updated local repository safely: $resolved"
        exit 0
    }
}
$parent = Split-Path -Parent $resolved
if (-not (Test-Path -LiteralPath $parent)) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
& git clone --branch main -- $remote $resolved
if ($LASTEXITCODE -ne 0) { throw 'Git clone failed. Check repository access and network connection.' }
Write-Host "Cloned MTBStudioX Pro into: $resolved"

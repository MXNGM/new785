# Builds build\release: 785.exe, 785editor.exe, assets, tools (Python + texcook + stationgen).
#   Tools\package.ps1                local runnable copy (includes local vehicle models)
#   Tools\package.ps1 -ForRelease    public copy: no vehicle models/textures, no _backup_vehicles, plus build\785-<version>-windows.zip
param([switch]$ForRelease, [string]$Version = "")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "build\windows\bin\RelWithDebInfo"
$out = Join-Path $root "build\release"
foreach ($f in "785.exe", "785editor.exe", "texcook.exe", "stationgen.exe") {
    if (-not (Test-Path (Join-Path $bin $f))) { throw "missing $f in $bin (build the windows-release preset first)" }
}
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory $out | Out-Null
Copy-Item (Join-Path $bin "785.exe"), (Join-Path $bin "785editor.exe") $out
$xd = @("_backup_vehicles_*")
if ($ForRelease) { $xd += "model" }
robocopy (Join-Path $root "Source\assets") (Join-Path $out "assets") /E /NFL /NDL /NJH /NJS /XD @xd | Out-Null
robocopy (Join-Path $root "Tools") (Join-Path $out "tools") /E /NFL /NDL /NJH /NJS /XD linux_check SCS osm_cache __pycache__ | Out-Null
Copy-Item (Join-Path $bin "texcook.exe"), (Join-Path $bin "stationgen.exe") (Join-Path $out "tools")
Copy-Item (Join-Path $root "README.md") $out
if ($ForRelease) {
    if (-not $Version) { throw "-Version required with -ForRelease" }
    $zip = Join-Path $root "build\785-$Version-windows.zip"
    if (Test-Path $zip) { Remove-Item $zip }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::CreateFromDirectory($out, $zip, [System.IO.Compression.CompressionLevel]::Optimal, $false)
    Write-Host "zip: $zip"
}
Write-Host "release folder: $out"

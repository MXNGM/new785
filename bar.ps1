# bar = build and run. Builds 785.exe only when a source file is newer than the exe, then runs it.
#   bar                       game (Bedzin)            bar launcher            launcher (M4.5)
#   bar game --station czestochowa --editor            extra arguments go to 785.exe
#   bar editor                station editor with the OSM generator (785editor.exe), e.g. bar editor --station bedzin
#   bar --rebuild ...         build anyway             bar --debug ...         Debug instead of RelWithDebInfo
#   bar --no-run              build only, do not start 785.exe (used by /pull)
$Mode = "game"
$Force = $false
$DebugBuild = $false
$NoRun = $false
$Rest = @()
foreach ($a in $args) {
    if ($a -eq "--rebuild") { $Force = $true }
    elseif ($a -eq "--no-run") { $NoRun = $true }
    elseif ($a -eq "--debug") { $DebugBuild = $true }
    elseif (($a -eq "game" -or $a -eq "launcher" -or $a -eq "editor") -and $Rest.Count -eq 0) { $Mode = $a }
    else { $Rest += $a }
}
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if (-not $cmake) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = if (Test-Path $vswhere) { & $vswhere -latest -property installationPath } else { $null }
    if (-not $vs) { $vs = "C:\Program Files\Microsoft Visual Studio\2022\Community" }
    $env:Path = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;$env:Path"
}

$config = if ($DebugBuild) { "Debug" } else { "RelWithDebInfo" }
$preset = if ($DebugBuild) { "windows-debug" } else { "windows-release" }
$exe = "build\windows\bin\$config\785.exe"
if ($Mode -eq "editor") { $exe = "build\windows\bin\$config\785editor.exe" }

if (-not (Test-Path "build\windows\CMakeCache.txt")) {
    Write-Host "configure (cmake --preset windows)"
    Push-Location Source
    cmake --preset windows
    $code = $LASTEXITCODE
    Pop-Location
    if ($code) { exit $code }
}

$build = $Force -or -not (Test-Path $exe)
if (-not $build) {
    $exeTime = (Get-Item $exe).LastWriteTime
    $newer = Get-ChildItem Source\engine, Source\game, Source\editor, Tools\texcook, Tools\stationgen, cmake -Recurse -File -Include *.cpp, *.hpp, *.h, *.c, *.cmake, CMakeLists.txt |
        Where-Object { $_.LastWriteTime -gt $exeTime } | Select-Object -First 1
    if (-not $newer -and (Get-Item Source\CMakeLists.txt).LastWriteTime -gt $exeTime) { $newer = Get-Item Source\CMakeLists.txt }
    if ($newer) { Write-Host "changed: $($newer.FullName)"; $build = $true }
}
if ($build) {
    if (Get-Process 785, 785editor -ErrorAction SilentlyContinue) { Write-Host "785.exe or 785editor.exe is running: close it first (LNK1104)"; exit 1 }
    Write-Host "build ($config)"
    Push-Location Source
    cmake --preset windows | Out-Null
    cmake --build --preset $preset
    $code = $LASTEXITCODE
    Pop-Location
    if ($code) { exit $code }
} else {
    Write-Host "up to date: $exe"
}

if ($NoRun) { exit 0 }

$runArgs = switch ($Mode) {
    "launcher" { @("--launcher") }
    "editor" { @() }
    "game" { if ($Rest.Count -eq 0) { @("--station", "bedzin") } else { @() } }
}
& $exe @runArgs @Rest

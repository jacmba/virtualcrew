# Builds the toolbar Community package with the MSFS 2024 SDK package tool:
#   fspackagetool compiles PackageSources\InGamePanels\virtualcrew-toolbar.xml into
#   Packages\virtualcrew-toolbar\InGamePanels\virtualcrew-toolbar.spb and copies html_ui.
# Usage: powershell -ExecutionPolicy Bypass -File toolbar\build.ps1 [-Sdk "C:\MSFS 2024 SDK"]
param(
    [string]$Sdk = ""
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$package = Join-Path $root "Packages\virtualcrew-toolbar"
$project = Join-Path $root "VirtualCrewToolbar.xml"

if (-not $Sdk) {
    $Sdk = if ($env:MSFS2024_SDK) { $env:MSFS2024_SDK } else { "C:\MSFS 2024 SDK" }
}
$tool = Join-Path $Sdk "Tools\bin\fspackagetool.exe"
if (-not (Test-Path $tool)) {
    Write-Error "fspackagetool.exe not found in $tool (MSFS 2024 SDK)"
    exit 1
}

foreach ($dir in "Packages", "_PackageInt", "PackagesMetadata") {
    $path = Join-Path $root $dir
    if (Test-Path $path) { Remove-Item -Recurse -Force $path }
}

$ErrorActionPreference = "Continue"  # fspackagetool writes progress to stderr
Push-Location $root
try {
    & $tool $project -nopause
    $toolExit = $LASTEXITCODE
} finally {
    Pop-Location
}
$ErrorActionPreference = "Stop"
$spb = Join-Path $package "InGamePanels\virtualcrew-toolbar.spb"
$manifest = Join-Path $package "manifest.json"
$layout = Join-Path $package "layout.json"
$complete = (Test-Path $spb) -and (Test-Path $manifest) -and (Test-Path $layout)
if (-not $complete) {
    if ($toolExit -ne 0) {
        Write-Error "fspackagetool failed with exit code $toolExit"
    } else {
        Write-Error "The toolbar package is incomplete: $spb, manifest.json or layout.json is missing"
    }
    exit 1
}
if ($toolExit -ne 0) {
    Write-Warning "fspackagetool exited $toolExit after writing the package (simulator shutdown)"
}
Write-Host "Toolbar package: $package"

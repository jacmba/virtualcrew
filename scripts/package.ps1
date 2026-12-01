# Builds the release and packs a zip for a manual installation: the application with its Qt DLLs and voices, the
# toolbar package (built if toolbar\Packages exists, sources otherwise) and INSTALL.txt.
# Usage: powershell -ExecutionPolicy Bypass -File scripts\package.ps1 [-NoBuild]
param(
    [switch]$NoBuild
)

$root = Split-Path -Parent $PSScriptRoot
$qtBin = "C:\Qt\6.8.1\msvc2022_64\bin"
$buildApp = Join-Path $root "build\release\app"

if (-not $NoBuild) {
    & powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "build.ps1") -Preset release
    if ($LASTEXITCODE -ne 0) { Write-Error "Release build failed"; exit 1 }
}
if (-not (Test-Path (Join-Path $buildApp "virtualcrew.exe"))) { Write-Error "virtualcrew.exe not found in $buildApp"; exit 1 }

$version = (Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'project\(VirtualCrew VERSION ([0-9.]+)').Matches[0].Groups[1].Value
$commit = (git -C $root rev-parse --short HEAD).Trim()
$name = "VirtualCrew-$version-$commit"
$dist = Join-Path $root "dist"
$stage = Join-Path $dist $name
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $stage | Out-Null

# Application: exe, SimConnect, Qt DLLs and plugins, voices
$app = Join-Path $stage "VirtualCrew"
New-Item -ItemType Directory -Force $app | Out-Null
Copy-Item (Join-Path $buildApp "virtualcrew.exe"), (Join-Path $buildApp "SimConnect.dll") $app
$env:PATH = "$qtBin;$env:PATH"
& (Join-Path $qtBin "windeployqt.exe") --release --no-translations --no-system-d3d-compiler --no-opengl-sw `
    --no-compiler-runtime (Join-Path $app "virtualcrew.exe") | Out-Null
if ($LASTEXITCODE -ne 0) { Write-Error "windeployqt failed"; exit 1 }
foreach ($voice in "male", "female") {
    $target = Join-Path $app "voices\$voice"
    New-Item -ItemType Directory -Force $target | Out-Null
    Copy-Item (Join-Path $root "voices\$voice\*.wav") $target
}

# Toolbar: the built package if any, otherwise the sources to build with the SDK
$built = Join-Path $root "toolbar\Packages\virtualcrew-toolbar"
if (Test-Path $built) {
    Copy-Item -Recurse $built (Join-Path $stage "Community\virtualcrew-toolbar")
} else {
    $src = Join-Path $stage "toolbar-source"
    New-Item -ItemType Directory -Force $src | Out-Null
    Copy-Item -Recurse (Join-Path $root "toolbar\PackageDefinitions"), (Join-Path $root "toolbar\PackageSources") $src
    Copy-Item (Join-Path $root "toolbar\VirtualCrewToolbar.xml"), (Join-Path $root "toolbar\README.md") $src
}

# EFB app: the package built by efb\build.ps1, if any
$efb = Join-Path $root "efb\Packages\virtualcrew-efb"
if (Test-Path $efb) {
    Copy-Item -Recurse $efb (Join-Path $stage "Community\virtualcrew-efb")
}

Copy-Item (Join-Path $root "installer\INSTALL.txt") $stage
Copy-Item (Join-Path $root "installer\exe.xml.example") $stage

$zip = Join-Path $dist "$name.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip
Write-Host "Package: $zip"

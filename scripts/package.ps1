# Builds the release and packs a zip for a manual installation: the application with its Qt DLLs and voices, the
# toolbar package (built if toolbar\Packages exists, sources otherwise) and INSTALL.txt.
# The application carries the VC++ runtime next to the exe (app-local deployment), so a clean machine needs nothing.
# Then it builds the installer (installer\) with that zip embedded: dist\VirtualCrewSetup-<version>-<commit>.exe.
# Usage: powershell -ExecutionPolicy Bypass -File scripts\package.ps1 [-NoBuild] [-NoInstaller] [-Sign]
#   -NoBuild      reuse the existing release build
#   -NoInstaller  only the zip and dist\VirtualCrew
#   -Sign         sign the setup exe with signtool (SHA-256, DigiCert timestamp, certificate from the store)
param(
    [switch]$NoBuild,
    [switch]$NoInstaller,
    [switch]$Sign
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
# App-local VC++ runtime (Microsoft allows redistributing these DLLs with the application)
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = & $vswhere -latest -products * -property installationPath
$crt = $null
$redist = Join-Path $vsPath "VC\Redist\MSVC"
if (Test-Path $redist) {
    $crt = Get-ChildItem $redist -Directory |
        Where-Object { $_.Name -match '^\d+(\.\d+)+$' -and (Test-Path (Join-Path $_.FullName "x64\Microsoft.VC143.CRT")) } |
        Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
}
if (-not $crt) { Write-Error "VC++ redistributable (x64\Microsoft.VC143.CRT) not found under $redist"; exit 1 }
$crtDir = Join-Path $crt.FullName "x64\Microsoft.VC143.CRT"
foreach ($dll in "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll", "vcruntime140.dll", "vcruntime140_1.dll") {
    $source = Join-Path $crtDir $dll
    if (-not (Test-Path $source)) { Write-Error "$dll not found in $crtDir"; exit 1 }
    Copy-Item $source $app
}
Write-Host "VC++ runtime: $crtDir"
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

# Installer: the zip embedded as a resource of a single setup exe (builds, runs its tests)
if (-not $NoInstaller) {
    & powershell -ExecutionPolicy Bypass -File (Join-Path $root "installer\build.ps1") -Payload $zip -Version $version
    if ($LASTEXITCODE -ne 0) { Write-Error "Installer build or tests failed"; exit 1 }
    $setup = Join-Path $dist "VirtualCrewSetup-$version-$commit.exe"
    Copy-Item (Join-Path $root "build\installer\VirtualCrewSetup.exe") $setup -Force
    if ($Sign) {
        $signtool = $null
        $kits = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
        if (Test-Path $kits) {
            $signtool = Get-ChildItem $kits -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
                Where-Object { $_.FullName -like "*\x64\signtool.exe" } | Sort-Object FullName -Descending | Select-Object -First 1
        }
        if (-not $signtool) {
            Write-Warning "signtool.exe not found (Windows SDK): the installer is not signed"
        } else {
            & $signtool.FullName sign /fd sha256 /tr http://timestamp.digicert.com /td sha256 /a $setup
            if ($LASTEXITCODE -ne 0) { Write-Error "signtool failed"; exit 1 }
        }
    }
    Write-Host "Installer: $setup"
}

# Fixed copy of the application (dist\VirtualCrew): exe.xml can point to it once and for all
$current = Join-Path $dist "VirtualCrew"
if (Get-Process virtualcrew -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$current\*" }) {
    Write-Warning "Virtual Crew is running from $current : quit it (tray icon) and package again to update it"
} else {
    if (Test-Path $current) { Remove-Item -Recurse -Force $current }
    Copy-Item -Recurse $app $current
    Write-Host "Application: $current\virtualcrew.exe"
}

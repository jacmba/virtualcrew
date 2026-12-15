# Builds everything and writes a single installer: the release application, the toolbar and EFB Community
# packages, then installer\ with the payload embedded as dist\VirtualCrewSetup-<version>.exe.
# The application carries the VC++ runtime next to the exe (app-local deployment), so a clean machine needs nothing.
# Usage: powershell -ExecutionPolicy Bypass -File scripts\package.ps1 [-Sign]
#   -Sign  sign virtualcrew.exe (in the payload) and the setup exe with signtool
#          (SHA-256, DigiCert timestamp, certificate from the store)
param(
    [switch]$Sign
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$qtBin = if ($env:QT_ROOT) { Join-Path $env:QT_ROOT "bin" } else { "C:\Qt\6.8.1\msvc2022_64\bin" }  # QT_ROOT overrides the default (CI)
$buildApp = Join-Path $root "build\release\app"

function Find-SignTool {
    $kits = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
    if (-not (Test-Path $kits)) { return $null }
    Get-ChildItem $kits -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -like "*\x64\signtool.exe" } |
        Sort-Object FullName -Descending |
        Select-Object -First 1
}

function Sign-File([string]$path, $tool) {
    if (-not $tool) { return }
    & $tool.FullName sign /fd sha256 /tr http://timestamp.digicert.com /td sha256 /a $path
    if ($LASTEXITCODE -ne 0) { Write-Error "signtool failed: $path"; exit 1 }
}

& powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "build.ps1") -Preset release
if ($LASTEXITCODE -ne 0) { Write-Error "Release build failed"; exit 1 }
if (-not (Test-Path (Join-Path $buildApp "virtualcrew.exe"))) { Write-Error "virtualcrew.exe not found in $buildApp"; exit 1 }

& powershell -ExecutionPolicy Bypass -File (Join-Path $root "toolbar\build.ps1")
if ($LASTEXITCODE -ne 0) { Write-Error "Toolbar package build failed"; exit 1 }
$toolbar = Join-Path $root "toolbar\Packages\virtualcrew-toolbar"
if (-not (Test-Path $toolbar)) { Write-Error "toolbar package not found in $toolbar"; exit 1 }

& powershell -ExecutionPolicy Bypass -File (Join-Path $root "efb\build.ps1")
if ($LASTEXITCODE -ne 0) { Write-Error "EFB package build failed"; exit 1 }
$efb = Join-Path $root "efb\Packages\virtualcrew-efb"
if (-not (Test-Path $efb)) { Write-Error "EFB package not found in $efb"; exit 1 }

$version = (Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'project\(VirtualCrew VERSION ([0-9.]+)').Matches[0].Groups[1].Value
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("virtualcrew-package-" + [guid]::NewGuid().ToString("N"))
$stage = Join-Path $work "stage"
$zip = Join-Path $work "payload.zip"
New-Item -ItemType Directory -Force $stage | Out-Null

try {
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
    # Voice recognition (optional): Vosk engine + its runtime DLLs next to the exe, one model per language in models\<lang>
    $vosk = Join-Path $root "third_party\vosk\bin"
    $voskModels = Join-Path $root "models\vosk"
    if ((Test-Path (Join-Path $vosk "libvosk.dll")) -and (Test-Path $voskModels)) {
        foreach ($dll in "libvosk.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll") {
            $source = Join-Path $vosk $dll
            if (-not (Test-Path $source)) { Write-Error "$dll not found in $vosk (run scripts\fetch_vosk.ps1 -Force)"; exit 1 }
            Copy-Item $source $app
        }
        foreach ($model in Get-ChildItem $voskModels -Directory) {
            $target = Join-Path $app "models\$($model.Name)"
            New-Item -ItemType Directory -Force $target | Out-Null
            Copy-Item (Join-Path $model.FullName "*") $target -Recurse
            Write-Host "Vosk model: $($model.Name)"
        }
    } else {
        Write-Warning "Vosk not found: the package will report 'speech recognition not available'. Run scripts\fetch_vosk.ps1 first."
    }
    # Voices: one folder per language (voices\<lang>\phrases.json, voices\<lang>\<voice>\*.wav)
    $languages = Get-ChildItem (Join-Path $root "voices") -Directory |
        Where-Object { Test-Path (Join-Path $_.FullName "phrases.json") }
    if (-not $languages) { Write-Error "No voice language (voices\<lang>\phrases.json) found"; exit 1 }
    foreach ($language in $languages) {
        New-Item -ItemType Directory -Force (Join-Path $app "voices\$($language.Name)") | Out-Null
        foreach ($voiceDir in Get-ChildItem $language.FullName -Directory) {
            $target = Join-Path $app "voices\$($language.Name)\$($voiceDir.Name)"
            New-Item -ItemType Directory -Force $target | Out-Null
            # the cabin crew folders (attendant-female, attendant-male) may have no recording yet: the app copes
            if (Test-Path (Join-Path $voiceDir.FullName "*.wav")) {
                Copy-Item (Join-Path $voiceDir.FullName "*.wav") $target
            }
        }
        Copy-Item (Join-Path $language.FullName "phrases.json") (Join-Path $app "voices\$($language.Name)")
    }
    # Sound effects shared by all the languages (door knock, chimes), possibly not recorded yet
    # (voices\common\effects.json catalogue and voices\common\effects\*.wav; "common" has no phrases.json, so the loop above skips it)
    $common = Join-Path $root "voices\common"
    if (Test-Path (Join-Path $common "effects.json")) {
        New-Item -ItemType Directory -Force (Join-Path $app "voices\common") | Out-Null
        Copy-Item (Join-Path $common "effects.json") (Join-Path $app "voices\common")
        $effects = Join-Path $common "effects"
        if (Test-Path (Join-Path $effects "*.wav")) {
            New-Item -ItemType Directory -Force (Join-Path $app "voices\common\effects") | Out-Null
            Copy-Item (Join-Path $effects "*.wav") (Join-Path $app "voices\common\effects")
        }
    }

    # Candidate lists of the "Probe aircraft variables" diagnostic (Settings > Cockpit tests)
    $probeSource = Join-Path $root "tools\probe"
    if (Test-Path (Join-Path $probeSource "*.txt")) {
        New-Item -ItemType Directory -Force (Join-Path $app "probe") | Out-Null
        Copy-Item (Join-Path $probeSource "*.txt") (Join-Path $app "probe")
    }

    # User manuals (HTML printed to PDF by Edge/Chrome headless), next to the exe: English and Spanish (_ES)
    & python (Join-Path $root "docs\manual\build_manual.py") --version $version --output (Join-Path $app "VirtualCrew-Manual.pdf")
    if ($LASTEXITCODE -ne 0) { Write-Error "User manual (PDF) generation failed"; exit 1 }
    & python (Join-Path $root "docs\manual\build_manual.py") --lang es --version $version --output (Join-Path $app "VirtualCrew-Manual_ES.pdf")
    if ($LASTEXITCODE -ne 0) { Write-Error "Spanish user manual (PDF) generation failed"; exit 1 }

    $signtool = $null
    if ($Sign) {
        $signtool = Find-SignTool
        if (-not $signtool) {
            Write-Warning "signtool.exe not found (Windows SDK): executables are not signed"
        } else {
            Sign-File (Join-Path $app "virtualcrew.exe") $signtool
        }
    }

    Copy-Item -Recurse $toolbar (Join-Path $stage "Community\virtualcrew-toolbar")
    Copy-Item -Recurse $efb (Join-Path $stage "Community\virtualcrew-efb")
    # License and notices next to the exe (the installer installs the VirtualCrew folder)
    Copy-Item (Join-Path $root "LICENSE") (Join-Path $app "LICENSE.txt")
    Copy-Item (Join-Path $root "LICENSE-EXCEPTION.txt"), (Join-Path $root "THIRD-PARTY-NOTICES.txt") $app
    Copy-Item (Join-Path $root "installer\INSTALL.txt") $stage
    Copy-Item (Join-Path $root "installer\exe.xml.example") $stage

    Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip

    & powershell -ExecutionPolicy Bypass -File (Join-Path $root "installer\build.ps1") -Payload $zip -Version $version
    if ($LASTEXITCODE -ne 0) { Write-Error "Installer build or tests failed"; exit 1 }

    $dist = Join-Path $root "dist"
    New-Item -ItemType Directory -Force $dist | Out-Null
    $setup = Join-Path $dist "VirtualCrewSetup-$version.exe"
    Copy-Item (Join-Path $root "build\installer\VirtualCrewSetup.exe") $setup -Force
    if ($Sign) {
        Sign-File $setup $signtool
    }
    Write-Host "Installer: $setup"
} finally {
    if (Test-Path $work) { Remove-Item -Recurse -Force $work }
}

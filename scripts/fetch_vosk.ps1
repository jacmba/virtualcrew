# Downloads the speech recognition engine and its English and Spanish models (all Apache-2.0), verifies their SHA-256 and unpacks
# them into folders that git ignores. Nothing is committed: every developer and the packaging script run this once.
#
#   third_party/vosk/bin/      libvosk.dll and the DLLs it depends on (MinGW runtime)
#   third_party/vosk/include/  vosk_api.h (reference: the adapter declares the few functions it uses itself)
#   models/vosk/en/            vosk-model-small-en-us-0.15 (am, conf, graph, ivector)
#   models/vosk/es/            vosk-model-small-es-0.42 (Spanish voice pack: see docs/ARCHITECTURE.md)
#
# Usage:
#   scripts/fetch_vosk.ps1 [-Force]
# The build finds the files by itself; without them Virtual Crew builds and the "Voice recognition" operation mode
# reports that speech recognition is not available.
param(
    [switch]$Force
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

# Pinned releases. The hashes are the ones of the files published by the Vosk project; a different hash stops the script.
$voskVersion = "0.3.45"
$voskUrl = "https://github.com/alphacep/vosk-api/releases/download/v$voskVersion/vosk-win64-$voskVersion.zip"
$voskSha256 = "f1dcc9cca460630f81ea8f71794f69c80bed6556d2a4e6237b5785e1d2dff34b"
$modelName = "vosk-model-small-en-us-0.15"
$modelUrl = "https://alphacephei.com/vosk/models/$modelName.zip"
$modelSha256 = "30f26242c4eb449f948e42cb302dd7a686cb29a3423a8367f99ff41780942498"
$modelEsName = "vosk-model-small-es-0.42"
$modelEsUrl = "https://alphacephei.com/vosk/models/$modelEsName.zip"
$modelEsSha256 = "09b239888f633ef2f0b4e09736e3d9936acfd810bc65d53fad45261762c6511f"

$voskDir = Join-Path $root "third_party\vosk"
$modelDir = Join-Path $root "models\vosk\en"
$modelEsDir = Join-Path $root "models\vosk\es"

function Test-Installed {
    (Test-Path (Join-Path $voskDir "bin\libvosk.dll")) -and (Test-Path (Join-Path $modelDir "am\final.mdl")) -and
    (Test-Path (Join-Path $modelEsDir "am\final.mdl"))
}

if ((Test-Installed) -and -not $Force) {
    Write-Host "Vosk $voskVersion, $modelName and $modelEsName are already in place (use -Force to download them again)."
    exit 0
}

# Every download and extraction goes into its own new, empty folder
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("vcrew-vosk-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $work | Out-Null

function Get-Verified([string]$url, [string]$sha256, [string]$file) {
    Write-Host "Downloading $url"
    Invoke-WebRequest -Uri $url -OutFile $file -UseBasicParsing
    $actual = (Get-FileHash -Algorithm SHA256 -Path $file).Hash.ToLowerInvariant()
    Write-Host ("  SHA-256 {0}" -f $actual)
    if ($actual -ne $sha256) {
        throw "SHA-256 mismatch for $url`n  expected $sha256`n  actual   $actual"
    }
    Write-Host "  verified"
}

try {
    $voskZip = Join-Path $work "vosk.zip"
    Get-Verified $voskUrl $voskSha256 $voskZip
    $voskOut = Join-Path $work "vosk"
    Expand-Archive -Path $voskZip -DestinationPath $voskOut
    $release = Join-Path $voskOut "vosk-win64-$voskVersion"

    $modelZip = Join-Path $work "model.zip"
    Get-Verified $modelUrl $modelSha256 $modelZip
    $modelOut = Join-Path $work "model"
    Expand-Archive -Path $modelZip -DestinationPath $modelOut

    $modelEsZip = Join-Path $work "model-es.zip"
    Get-Verified $modelEsUrl $modelEsSha256 $modelEsZip
    $modelEsOut = Join-Path $work "model-es"
    Expand-Archive -Path $modelEsZip -DestinationPath $modelEsOut

    # third_party/vosk: the DLLs next to each other (the engine needs the MinGW runtime in its own folder)
    foreach ($sub in "bin", "include") {
        $target = Join-Path $voskDir $sub
        if (Test-Path $target) { Remove-Item -Recurse -Force $target }
        New-Item -ItemType Directory -Path $target -Force | Out-Null
    }
    Get-ChildItem -Path $release -Filter "*.dll" | Copy-Item -Destination (Join-Path $voskDir "bin")
    Copy-Item -Path (Join-Path $release "vosk_api.h") -Destination (Join-Path $voskDir "include")
    Set-Content -Path (Join-Path $voskDir "VERSION.txt") -Value "vosk-api $voskVersion ($voskUrl)`nSHA-256 $voskSha256"

    # models/vosk/en
    if (Test-Path $modelDir) { Remove-Item -Recurse -Force $modelDir }
    New-Item -ItemType Directory -Path $modelDir -Force | Out-Null
    Copy-Item -Path (Join-Path $modelOut "$modelName\*") -Destination $modelDir -Recurse
    Set-Content -Path (Join-Path $modelDir "VERSION.txt") -Value "$modelName ($modelUrl)`nSHA-256 $modelSha256"

    # models/vosk/es
    if (Test-Path $modelEsDir) { Remove-Item -Recurse -Force $modelEsDir }
    New-Item -ItemType Directory -Path $modelEsDir -Force | Out-Null
    Copy-Item -Path (Join-Path $modelEsOut "$modelEsName\*") -Destination $modelEsDir -Recurse
    Set-Content -Path (Join-Path $modelEsDir "VERSION.txt") -Value "$modelEsName ($modelEsUrl)`nSHA-256 $modelEsSha256"

    if (-not (Test-Installed)) { throw "The files were not found where expected after unpacking." }
    Write-Host ""
    Write-Host "Vosk $voskVersion  -> $voskDir"
    Write-Host "$modelName -> $modelDir"
    Write-Host "$modelEsName -> $modelEsDir"
} finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}

# Builds the EFB app and its Community package, without the package tool of the SDK (an EFB app is only copied files):
#   1. copies the EFB API and the MSFS SDK of the MSFS 2024 SDK sample into efb\sdk (git-ignored)
#   2. npm install + npm run build in a Node.js container (docker-compose.yml, Docker Desktop running)
#      -> PackageSources\VirtualCrewEfb\dist
#   3. Packages\virtualcrew-efb: html_ui\efb_ui\efb_apps\VirtualCrewEfb + manifest.json + layout.json
# Usage: powershell -ExecutionPolicy Bypass -File efb\build.ps1 [-Sdk "C:\MSFS 2024 SDK"]
param(
    [string]$Sdk = "C:\MSFS 2024 SDK"
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$app = Join-Path $root "PackageSources\VirtualCrewEfb"
$package = Join-Path $root "Packages\virtualcrew-efb"

if (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
    Write-Error "Docker (Docker Desktop) is needed to build the EFB app"
    exit 1
}

# 1. dependencies of the SDK sample
$sample = Join-Path $Sdk "Samples\DevmodeProjects\EFB\PackageSources"
$sdkCopy = Join-Path $root "sdk"
if (-not (Test-Path (Join-Path $sdkCopy "efb_api"))) {
    if (-not (Test-Path $sample)) { Write-Error "EFB sample not found in $sample"; exit 1 }
    New-Item -ItemType Directory -Force $sdkCopy | Out-Null
    Copy-Item -Recurse (Join-Path $sample "efb_api") $sdkCopy
    Copy-Item -Recurse (Join-Path $sample "vendor") $sdkCopy
}

# 2. bundle in the Node.js container
$dist = Join-Path $app "dist"
if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
$ErrorActionPreference = "Continue"  # docker writes its progress to stderr
& docker compose -f (Join-Path $root "docker-compose.yml") run --rm build
$ErrorActionPreference = "Stop"
if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $dist "VirtualCrewEfb.js"))) {
    Write-Error "The build of the EFB app failed"
    exit 1
}

# 3. Community package
if (Test-Path $package) { Remove-Item -Recurse -Force $package }
$target = Join-Path $package "html_ui\efb_ui\efb_apps\VirtualCrewEfb"
New-Item -ItemType Directory -Force $target | Out-Null
Copy-Item -Recurse (Join-Path $app "dist\*") $target

$files = Get-ChildItem $package -Recurse -File
$content = foreach ($file in $files) {
    [ordered]@{
        path = $file.FullName.Substring($package.Length + 1).Replace("\", "/")
        size = $file.Length
        date = $file.LastWriteTimeUtc.ToFileTimeUtc()
    }
}
$layout = [ordered]@{ content = @($content) }
$utf8 = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText((Join-Path $package "layout.json"), ($layout | ConvertTo-Json -Depth 4), $utf8)

$size = [long]($files | Measure-Object -Property Length -Sum).Sum
$manifest = [ordered]@{
    dependencies         = @()
    content_type         = "MISC"
    title                = "Virtual Crew EFB"
    manufacturer         = ""
    creator              = "Virtual Crew"
    package_version      = "0.1.0"
    minimum_game_version = "1.0.0"
    release_notes        = [ordered]@{ neutral = [ordered]@{ LastUpdate = ""; OlderHistory = "" } }
    total_package_size   = "{0:D20}" -f $size
}
[System.IO.File]::WriteAllText((Join-Path $package "manifest.json"), ($manifest | ConvertTo-Json -Depth 4), $utf8)
Write-Host "EFB package: $package"

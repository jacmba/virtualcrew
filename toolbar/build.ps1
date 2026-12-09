# Builds the toolbar Community package without the simulator, like the EFB app: the package is copied files
# (html_ui) + the compiled panel definition (prebuilt\virtualcrew-toolbar.spb, kept in the repository) + manifest.json
# and layout.json written here. Paths in the package are lower case, as the SDK package tool writes them.
#
# The panel definitions (PackageSources\InGamePanels\*.xml: virtualcrew-toolbar = the Virtual Crew panel,
# virtualcrew-loadsheet = the load sheet window) are compiled into one .spb each. A .spb only has to be compiled again
# when its XML changes (panel id, name, url, sizes, icon). -CompilePanel does it with fspackagetool of the MSFS 2024 SDK, which needs the simulator:
# it starts it in package-builder mode and stops it once the .spb is written, then updates prebuilt\.
#
# -RecordPanelHash records the current XML as the source of prebuilt\virtualcrew-toolbar.spb, after compiling it by hand
# in the Project Editor of the simulator and copying it there.
#
# Usage: powershell -ExecutionPolicy Bypass -File toolbar\build.ps1 [-CompilePanel | -RecordPanelHash] [-Sdk "C:\MSFS 2024 SDK"]
param(
    [switch]$CompilePanel,
    [switch]$RecordPanelHash,
    [string]$Sdk = ""
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$sources = Join-Path $root "PackageSources"
$package = Join-Path $root "Packages\virtualcrew-toolbar"
# One .spb per panel definition
$panels = @("virtualcrew-toolbar", "virtualcrew-loadsheet")

# SHA-256 of a panel definition, line endings normalized (the .spb records which source it was compiled from)
function Get-PanelSourceHash([string]$panel) {
    $panelXml = Join-Path $sources "InGamePanels\$panel.xml"
    $text = [System.IO.File]::ReadAllText($panelXml).Replace("`r`n", "`n")
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $bytes = $sha.ComputeHash([System.Text.UTF8Encoding]::new($false).GetBytes($text))
    ($bytes | ForEach-Object { $_.ToString("x2") }) -join ""
}

function Invoke-PackageTool {
    if (-not $Sdk) {
        $Sdk = if ($env:MSFS2024_SDK) { $env:MSFS2024_SDK } else { "C:\MSFS 2024 SDK" }
    }
    $tool = Join-Path $Sdk "Tools\bin\fspackagetool.exe"
    if (-not (Test-Path $tool)) { Write-Error "fspackagetool.exe not found in $tool (MSFS 2024 SDK)"; exit 1 }

    foreach ($dir in "Packages", "_PackageInt", "PackagesMetadata") {
        $path = Join-Path $root $dir
        if (Test-Path $path) { Remove-Item -Recurse -Force $path }
    }
    $spbs = $panels | ForEach-Object { Join-Path $package "InGamePanels\$_.spb" }

    # fspackagetool attaches to FlightSimulator2024.exe and often never returns after a successful build. Wait for the
    # .spb, then stop only the processes this run started.
    $simNames = @("fspackagetool", "fsdevmodelauncher", "FlightSimulator2024", "FlightSimulator")
    $before = @(Get-Process -Name $simNames -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
    $ErrorActionPreference = "Continue"
    # Pass only the project path: extra flags are read as a second project path and the build writes nothing
    $proc = Start-Process -FilePath $tool -ArgumentList @((Join-Path $root "VirtualCrewToolbar.xml")) `
        -WorkingDirectory $root -PassThru -NoNewWindow
    $deadline = (Get-Date).AddMinutes(5)
    $readyAt = $null
    while ((Get-Date) -lt $deadline) {
        if (@($spbs | Where-Object { -not (Test-Path $_) }).Count -eq 0) {
            if (-not $readyAt) { $readyAt = Get-Date }
            elseif (((Get-Date) - $readyAt).TotalSeconds -ge 2) { break }
        }
        Start-Sleep -Milliseconds 300
    }
    Get-Process -Name $simNames -ErrorAction SilentlyContinue |
        Where-Object { $before -notcontains $_.Id } |
        ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
    if ($proc -and -not $proc.HasExited) {
        cmd /c "taskkill /T /F /PID $($proc.Id)" | Out-Null
        $proc.WaitForExit(10000) | Out-Null
    }
    $ErrorActionPreference = "Stop"
    foreach ($spb in $spbs) {
        if (-not (Test-Path $spb)) { Write-Error "fspackagetool did not write $spb"; exit 1 }
    }

    foreach ($panel in $panels) {
        $prebuilt = Join-Path $root "prebuilt\$panel.spb"
        New-Item -ItemType Directory -Force (Split-Path $prebuilt) | Out-Null
        Copy-Item (Join-Path $package "InGamePanels\$panel.spb") $prebuilt -Force
        [System.IO.File]::WriteAllText("$prebuilt.source-sha256", (Get-PanelSourceHash $panel) + "`n")
        Write-Host "Panel compiled: $prebuilt (commit it with $prebuilt.source-sha256)"
    }
    foreach ($dir in "Packages", "_PackageInt", "PackagesMetadata") {
        $path = Join-Path $root $dir
        if (Test-Path $path) { Remove-Item -Recurse -Force $path }
    }
}

if ($CompilePanel) {
    Invoke-PackageTool
}
if ($RecordPanelHash) {
    # the prebuilt\*.spb were compiled by hand (Project Editor of the simulator) from the current XML files
    foreach ($panel in $panels) {
        $prebuilt = Join-Path $root "prebuilt\$panel.spb"
        [System.IO.File]::WriteAllText("$prebuilt.source-sha256", (Get-PanelSourceHash $panel) + "`n")
        Write-Host "Recorded the panel source hash in $prebuilt.source-sha256"
    }
}

# Every panel needs its compiled definition: TOOLBAR_BUTTON_TOGGLE on a panel id the simulator does not know (the
# Virtual Crew panel and the EFB app open the load sheet window) crashes MSFS 2024 in Coherent GT
$builtPanels = @()
foreach ($panel in $panels) {
    $prebuilt = Join-Path $root "prebuilt\$panel.spb"
    if (-not (Test-Path $prebuilt)) {
        Write-Error "prebuilt\$panel.spb not found: compile it with -CompilePanel (needs the simulator)"
        exit 1
    }
    $builtPanels += $panel
    $recorded = if (Test-Path "$prebuilt.source-sha256") { (Get-Content "$prebuilt.source-sha256" -Raw).Trim() } else { "" }
    if ($recorded -ne (Get-PanelSourceHash $panel)) {
        Write-Warning ("prebuilt\$panel.spb was compiled from another version of " +
            "PackageSources\InGamePanels\$panel.xml: run build.ps1 -CompilePanel to apply the changes " +
            "(the package is built with the old panel definition)")
    }
}
if ($builtPanels.Count -eq 0) {
    Write-Error "No compiled panel definition in prebuilt\: compile them once with -CompilePanel (needs the simulator)"
    exit 1
}

# Package: html_ui and the .spb, lower case paths
foreach ($dir in "Packages", "_PackageInt", "PackagesMetadata") {
    $path = Join-Path $root $dir
    if (Test-Path $path) { Remove-Item -Recurse -Force $path }
}
$htmlSource = Join-Path $sources "html_ui"
foreach ($file in Get-ChildItem $htmlSource -Recurse -File) {
    $relative = $file.FullName.Substring($htmlSource.Length + 1).ToLowerInvariant()
    $target = Join-Path $package (Join-Path "html_ui" $relative)
    New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
    Copy-Item $file.FullName $target
}
foreach ($panel in $builtPanels) {
    $spbTarget = Join-Path $package "ingamepanels\$panel.spb"
    New-Item -ItemType Directory -Force (Split-Path $spbTarget) | Out-Null
    Copy-Item (Join-Path $root "prebuilt\$panel.spb") $spbTarget
}

$files = Get-ChildItem $package -Recurse -File | Sort-Object FullName
$content = foreach ($file in $files) {
    [ordered]@{
        path = $file.FullName.Substring($package.Length + 1).Replace("\", "/")
        size = $file.Length
        date = $file.LastWriteTimeUtc.ToFileTimeUtc()
    }
}
$utf8 = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText((Join-Path $package "layout.json"),
    ([ordered]@{ content = @($content) } | ConvertTo-Json -Depth 4), $utf8)

$version = (Select-String -Path (Join-Path (Split-Path $root) "CMakeLists.txt") `
    -Pattern 'project\(VirtualCrew VERSION ([0-9.]+)').Matches[0].Groups[1].Value
$size = [long]($files | Measure-Object -Property Length -Sum).Sum
$manifest = [ordered]@{
    dependencies                  = @()
    content_type                  = "MISC"
    title                         = "Virtual Crew Toolbar"
    manufacturer                  = ""
    creator                       = "Virtual Crew"
    package_version               = $version
    minimum_game_version          = "1.9.24"
    minimum_compatibility_version = "9.21.0.251"
    export_type                   = "Community"
    builder                       = "Microsoft Flight Simulator 2024"
    package_order_hint            = "MISC"
    release_notes                 = [ordered]@{ neutral = [ordered]@{ LastUpdate = ""; OlderHistory = "" } }
    total_package_size            = "$size"
}
[System.IO.File]::WriteAllText((Join-Path $package "manifest.json"), ($manifest | ConvertTo-Json -Depth 4), $utf8)
Write-Host "Toolbar package: $package"

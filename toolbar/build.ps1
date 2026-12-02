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

$spb = Join-Path $package "InGamePanels\virtualcrew-toolbar.spb"
$manifest = Join-Path $package "manifest.json"
$layout = Join-Path $package "layout.json"

# fspackagetool attaches to FlightSimulator2024.exe and often never returns after a successful
# build. Wait for the package files, then stop only the processes this run started.
$simNames = @("fspackagetool", "fsdevmodelauncher", "FlightSimulator2024", "FlightSimulator")
$before = @(Get-Process -Name $simNames -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)

function Stop-StartedPackagers {
    Get-Process -Name $simNames -ErrorAction SilentlyContinue |
        Where-Object { $before -notcontains $_.Id } |
        ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
}

$ErrorActionPreference = "Continue"
Push-Location $root
try {
    $proc = Start-Process -FilePath $tool -ArgumentList @($project, "-nopause") `
        -WorkingDirectory $root -PassThru -NoNewWindow
    $deadline = (Get-Date).AddMinutes(3)
    $readyAt = $null
    while ((Get-Date) -lt $deadline) {
        if ((Test-Path $spb) -and (Test-Path $manifest) -and (Test-Path $layout)) {
            if (-not $readyAt) { $readyAt = Get-Date }
            elseif (((Get-Date) - $readyAt).TotalSeconds -ge 2) { break }
        }
        Start-Sleep -Milliseconds 300
        if ($proc -and -not $proc.HasExited) { $proc.Refresh() }
    }
    Stop-StartedPackagers
    if ($proc -and -not $proc.HasExited) {
        cmd /c "taskkill /T /F /PID $($proc.Id)" | Out-Null
        $proc.WaitForExit(10000) | Out-Null
    }
    $toolExit = 0
    if ($proc) {
        if ($null -ne $proc.ExitCode) { $toolExit = $proc.ExitCode }
        elseif (-not $proc.HasExited) { $toolExit = -1 }
    }
} finally {
    Pop-Location
}
$ErrorActionPreference = "Stop"
$complete = (Test-Path $spb) -and (Test-Path $manifest) -and (Test-Path $layout)
if (-not $complete) {
    Write-Error "The toolbar package is incomplete (fspackagetool exit $toolExit): $spb, $manifest or $layout is missing"
    exit 1
}
if ($toolExit -ne 0) {
    Write-Warning "fspackagetool exited $toolExit after writing the package (simulator shutdown)"
}
Write-Host "Toolbar package: $package"

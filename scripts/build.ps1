# Configures, builds and tests with a CMake preset inside the MSVC x64 environment.
# Usage:
#   scripts/build.ps1 [-Preset debug|release|core] [-NoTest]
#   scripts/build.ps1 -Preset debug -BuildDir build/simconnect -Target vc_infra_simconnect -NoTest
param(
    [string]$Preset = "debug",
    [string]$BuildDir = "",
    [string]$Target = "",
    [switch]$NoTest
)

$root = Split-Path -Parent $PSScriptRoot
$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$env:PATH = "$installer;$env:PATH"
$vswhere = Join-Path $installer "vswhere.exe"
$vs = & $vswhere -latest -products * -property installationPath
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat"
# cmd expands %PATH% when parsing the whole line, before vcvars runs: the tools are added here
# Qt bin: the Qt DLLs needed to run the test executables
# QT_ROOT (e.g. set by CI) overrides the default Qt location
$qtRoot = if ($env:QT_ROOT) { $env:QT_ROOT } else { "C:\Qt\6.8.1\msvc2022_64" }
$env:PATH = "C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;$qtRoot\bin;$env:PATH"

if ($BuildDir -ne "") {
    $configure = "cmake --preset $Preset -B `"$BuildDir`""
    $build = "cmake --build `"$BuildDir`""
    $test = "ctest --test-dir `"$BuildDir`" --output-on-failure"
} else {
    $configure = "cmake --preset $Preset"
    $build = "cmake --build --preset $Preset"
    $test = "ctest --preset $Preset"
}
if ($env:QT_ROOT) {
    # the preset hard-codes CMAKE_PREFIX_PATH; a command-line definition wins over it
    $configure += " -DCMAKE_PREFIX_PATH=`"$($env:QT_ROOT -replace '\\','/')`""
}
if ($Target -ne "") {
    $build += " --target $Target"
}

$commands = "cd /d `"$root`" && $configure && $build"
if (-not $NoTest -and $Preset -ne "release") {
    $commands += " && $test"
}
cmd /c "`"$vcvars`" >nul && $commands"
exit $LASTEXITCODE

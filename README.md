# Virtual Crew for MSFS 2024

A virtual pilot monitoring for Microsoft Flight Simulator 2024: flows, checklists, callouts and orders of the SOP,
driven by a primary and a secondary button. External Windows application (C++20, Qt 6) talking to the simulator with
SimConnect, shown from a panel of the MSFS toolbar. First aircraft: Asobo Boeing 737 MAX 8 (Boeing SOP).

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Requirements

- Visual Studio 2022 (MSVC), Qt 6.8.1 `msvc2022_64` in `C:\Qt` (with the CMake and Ninja of Qt Tools)
- MSFS 2024 SDK (SimConnect) in `C:\MSFS 2024 SDK`
- Python 3 only to regenerate the voices: they are in [voices/](voices/README.md), generated with Piper from
  `voices/phrases.json`. The executables use a `voices/` folder next to them, `--voices <dir>`, or this folder in
  development (CMake cache variable `VC_VOICES_DIR`)

## Build and test

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Preset debug
```

Presets: `debug` (everything + tests), `release`, `core` (pure layers and their tests, no Qt).

## Run

With `C:\Qt\6.8.1\msvc2022_64\bin` on the `PATH`:

- `build\debug\app\virtualcrew.exe` — the application (`--minimized` starts in the tray)
- `build\debug\app\virtualcrew-testbench.exe` — the same crew with a simulated aircraft and a control panel, no
  simulator needed

The toolbar package is in [toolbar/](toolbar/README.md).

## Package

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1 [-NoBuild] [-NoInstaller] [-Sign]
```

Builds the release and writes `dist\VirtualCrew-<version>-<commit>.zip`: the application with its Qt DLLs, the
app-local VC++ runtime and voices, the toolbar package (built if `toolbar\Packages` exists, sources otherwise), the EFB
app (if built) and [installer/INSTALL.txt](installer/INSTALL.txt) with the manual installation. It then builds the
installer ([installer/](installer/README.md)) with that zip embedded, runs its tests and writes the single file
`dist\VirtualCrewSetup-<version>-<commit>.exe` (`-Sign` signs it with signtool). It also refreshes a fixed copy of the
application in `dist\VirtualCrew` (skipped with a warning if it is running from there), so the `exe.xml` of the
simulator can point to `dist\VirtualCrew\virtualcrew.exe` for good.

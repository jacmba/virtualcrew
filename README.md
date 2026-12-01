# Virtual Crew for MSFS 2024

A virtual pilot monitoring for Microsoft Flight Simulator 2024: flows, checklists, callouts and orders of the SOP,
driven by a primary and a secondary button. External Windows application (C++20, Qt 6) talking to the simulator with
SimConnect, shown from a panel of the MSFS toolbar. First aircraft: Asobo Boeing 737 MAX 8 (Boeing SOP).

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Requirements

- Visual Studio 2022 (MSVC), Qt 6.8.1 `msvc2022_64` in `C:\Qt` (with the CMake and Ninja of Qt Tools)
- MSFS 2024 SDK (SimConnect) in `C:\MSFS 2024 SDK`
- The voice pack (`male/`, `female/` WAV files), by default `D:\projects\virtual-crew-voices`
  (CMake cache variable `VC_VOICES_DIR`, or `--voices <dir>`, or a `voices/` folder next to the exe)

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

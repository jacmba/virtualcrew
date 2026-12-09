# Virtual Crew for MSFS 2024

A virtual pilot monitoring for Microsoft Flight Simulator 2024: flows, checklists, callouts and orders of the SOP,
driven by a primary and a secondary button. External Windows application (C++20, Qt 6) talking to the simulator with
SimConnect, shown from a panel of the MSFS toolbar. First aircraft: Asobo Boeing 737 MAX 8 (Boeing SOP).

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Requirements

- Visual Studio 2022 (MSVC), Qt 6.8.1 `msvc2022_64` in `C:\Qt` (with the CMake and Ninja of Qt Tools)
- MSFS 2024 SDK (SimConnect) in `C:\MSFS 2024 SDK`
- Python 3 only to regenerate the voices: they are in [voices/](voices/README.md), generated with Piper from
  `voices/<lang>/phrases.json` (one folder per language, `en` today). The executables use a `voices/` folder next to
  them, `--voices <dir>`, or this folder in development (CMake cache variable `VC_VOICES_DIR`)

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
powershell -ExecutionPolicy Bypass -File scripts\package.ps1 [-Sign]
```

Builds the release application, the toolbar package ([toolbar/build.ps1](toolbar/build.ps1)), the EFB app
([efb/build.ps1](efb/build.ps1)) and the installer ([installer/](installer/README.md)) in one step. The only output is
`dist\VirtualCrewSetup-<version>.exe` (`-Sign` signs `virtualcrew.exe` and the setup with signtool).

## User manual

The user manual (installation, settings, flying phase by phase, checklists, troubleshooting) is in
[docs/manual](docs/manual/README.md); `python docs\manual\build_manual.py` builds the PDF.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Copyright (C) 2026 Jacinto Mba Cantero (Jacinsoft).

[GNU GPL version 3 or later](LICENSE), with an [additional permission](LICENSE-EXCEPTION.txt) to link with the
Microsoft Flight Simulator SDK (SimConnect). The Virtual Crew and Jacinsoft names and logos are not covered by the
license ([branding/TRADEMARKS.md](branding/TRADEMARKS.md)). Third-party components:
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).
The cabin crew voices and sound effects were generated with [ElevenLabs](https://elevenlabs.io) (free plan, attribution
required, non-commercial use); they are not covered by the GPL but by the ElevenLabs terms of service.

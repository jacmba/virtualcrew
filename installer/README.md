# Virtual Crew installer

One self-contained `VirtualCrewSetup-<version>.exe`: pure C++20 + Win32 (no Qt), static CRT (`/MT`), no administrator
rights. The package (the zip staged by `scripts\package.ps1`) is embedded as an `RCDATA` resource and decompressed with
[miniz](https://github.com/richgel999/miniz) 3.0.2 (fetched by CMake).

## What it does

1. Detects MSFS 2024 from `UserCfg.opt` (Microsoft Store: `%LOCALAPPDATA%\Packages\Microsoft.Limitless_8wekyb3d8bbwe\LocalCache`,
   Steam: `%APPDATA%\Microsoft Flight Simulator 2024`). `InstalledPackagesPath` + `\Community` is the Community folder;
   `exe.xml` is next to `UserCfg.opt`. Store is preferred when both exist; the wizard lets you choose or browse.
2. Installs `VirtualCrew\*` in `%LOCALAPPDATA%\Programs\VirtualCrew` (editable) and copies `Community\virtualcrew-toolbar`
   and `Community\virtualcrew-efb` (whichever the package has) into Community, replacing the folders of the same name.
   If the package only has `toolbar-source\` it is skipped and the finish page says so.
3. Optionally merges a `<Launch.Addon>` "Virtual Crew" (`--minimized`) into `exe.xml`: the rest of the file stays
   byte-identical (other add-ons, comments, line endings, encoding), `exe.xml.virtualcrew.bak` is written before the first
   change, a missing file is created.
4. Optional Start menu shortcut, uninstall entry in `HKCU\...\Uninstall\VirtualCrew`, `uninstall.exe` (a copy of the
   setup) and `install.ini` (what was installed where) in the install folder.
5. `uninstall.exe /uninstall` removes the files listed in `install.ini`, the Community folders, our `exe.xml` entry, the
   shortcut and the registry key, then deletes itself. Settings in `%LOCALAPPDATA%\VirtualCrew` are kept.

If `virtualcrew.exe` runs from the install folder, the wizard asks to quit it (tray icon, Quit) and retry.

## Silent mode (automation and tests)

```
VirtualCrewSetup.exe /S [/dir=<path>] [/community=<path>] [/exexml=<path>] [/noexexml] [/noshortcut] [/noregistry]
VirtualCrewSetup.exe /uninstall /S [/dir=<path>] [/community=<path>] [/exexml=<path>] [/noshortcut] [/noregistry]
```

No UI; exit code 0 on success (1 failure, 2 no payload, 3 Virtual Crew is running). Log: `%TEMP%\VirtualCrewSetup.log` or
`/log=<file>`. `/payload=<zip>` installs another zip instead of the embedded one. To test without touching the real MSFS
or the registry, point everything to a temporary folder:

```
VirtualCrewSetup.exe /S /dir=%TEMP%\vc\app /community=%TEMP%\vc\Community /exexml=%TEMP%\vc\exe.xml /noshortcut /noregistry
```

Without overrides the silent mode uses the detected MSFS and writes the real `exe.xml`, shortcut and registry entry.

## Layout

```
installer/
  CMakeLists.txt      VC_PAYLOAD_ZIP (zip to embed; empty = dev build with an empty payload), VC_VERSION
  build.ps1           build + tests on its own into build\installer
  src/core/           pure logic, no UI: exe.xml merge/removal, UserCfg.opt, MSFS detection, install.ini,
                      uninstall entry values, command line, zip reading
  src/engine/         install/uninstall operations and the Win32 pieces (registry, IShellLink, processes)
  src/ui/             wizard (dialog resources, common controls v6, Per-Monitor V2 DPI), silent mode, manifest, .rc
  tests/              GoogleTest (v1.15.2): logic, and install/uninstall on temporary folders
  INSTALL.txt         manual installation (goes inside the zip)
  exe.xml.example     exe.xml template (goes inside the zip)
```

## Build

`scripts\package.ps1` builds the whole thing. To work on the installer alone:

```powershell
powershell -ExecutionPolicy Bypass -File installer\build.ps1                 # dev build + tests
powershell -ExecutionPolicy Bypass -File installer\build.ps1 -Payload dist\VirtualCrew-0.1.0-abc1234.zip -Version 0.1.0
```

The wizard cannot be exercised by the unit tests; the logic it calls is.

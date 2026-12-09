# virtualcrew-efb

EFB app of MSFS 2024 with the same web panel as the toolbar panel: an iframe with `http://localhost:47820/?host=efb`
(or the port in `L:VCREW_WEB_PORT`), served by the Virtual Crew application. While the application does not answer, the
app shows "Virtual Crew is not running" and probes again every 3 seconds. The page asks the app with `postMessage` to
capture the keyboard while a field of the briefing has focus (`inputFocus`, as in the toolbar panel). As the message may not arrive, the app also polls `L:VCREW_INPUT_FOCUS` (0 none,
1 text, 2 numeric; written by the Virtual Crew application) every 100 ms while open. The app also polls `L:VCREW_LOADSHEET_REQ` from boot and opens the toolbar panel
`PANEL_VIRTUAL_CREW_LOADSHEET` (load sheet, see the toolbar package) with `Coherent.trigger("TOOLBAR_BUTTON_TOGGLE", ...)`;
the page's `openLoadSheet` message does the same. It is available in
every aircraft; the Virtual Crew application tells which ones it supports.

Built like the EFB template of the MSFS 2024 SDK (`Samples\DevmodeProjects\EFB`): TypeScript + the EFB API, bundled with
esbuild; the MSFS SDK is the `msfssdk` global of the EFB.

## Layout

```
efb/
├─ build.ps1                         # builds the app (in Docker) and the Community package
├─ docker-compose.yml                # Node.js container of the build
├─ VirtualCrewEfb.xml                # project for the package tool of the SDK (optional, build.ps1 does not need it)
├─ PackageDefinitions/virtualcrew-efb.xml
├─ PackageSources/VirtualCrewEfb/    # app sources (src/), package.json, build.js, tsconfig.json
├─ sdk/                              # EFB API and MSFS SDK copied from the SDK sample (git-ignored)
└─ Packages/virtualcrew-efb/         # result (git-ignored)
```

## Build

Requires Docker Desktop (the script starts it if its engine is not running, and waits up to 3 minutes) and the MSFS 2024 SDK. Node.js is not needed on the host: `docker-compose.yml` runs
`npm install` and `npm run build` in a `node:20` container with the `efb` folder bound (`node_modules` in a volume).

```powershell
powershell -ExecutionPolicy Bypass -File efb\build.ps1
```

The EFB app is only copied files, so `build.ps1` writes `manifest.json` and `layout.json` itself: the package tool of the
SDK (which starts the simulator) is not needed. Copy `efb\Packages\virtualcrew-efb` to the Community folder.

## To verify in the simulator

- The app appears in the EFB and loads the page (Coherent allows the iframe to localhost, as in the toolbar panel).
- The keyboard is captured while typing in the briefing fields.

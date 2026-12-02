# virtualcrew-toolbar

MSFS 2024 Community package with the toolbar panel of Virtual Crew: an iframe with the web panel served by the app at
`http://localhost:47820/` (or the port in `L:VCREW_WEB_PORT` if non-zero). If the app does not answer, the panel shows
"Virtual Crew is not running" and probes again every 3 seconds (XMLHttpRequest to `/api/status`, which is why the web
server sends CORS headers).

## Panel and iframe messages

The panel is only the iframe with the web panel of the app (the app window button and the minimize button are in the
page). The window of an in-game panel is managed by the simulator: no panel of the Community folder resizes or moves
it from JavaScript, so a minimized "floating icon" inside the panel is not possible.

The page in the iframe talks to the panel with `window.parent.postMessage(msg, "*")`:

- `{ source: "virtualcrew", type: "minimize" }` closes the panel (`Coherent.trigger("TOOLBAR_BUTTON_TOGGLE",
  "PANEL_VIRTUAL_CREW", false)`, as FS2Crew does); it is reopened from the toolbar.
- `{ source: "virtualcrew", type: "inputFocus", focused: true|false }`: while an input of the page has focus, the panel
  triggers `FOCUS_INPUT_FIELD` / `UNFOCUS_INPUT_FIELD` so keystrokes do not reach the sim bindings.

The cross-origin `postMessage` may not reach the panel in Coherent GT, so the same state also goes through the app: the
page does `POST /api/input-focus` (`{"focused":true,"numeric":false}`, refreshed every 20 s while focused) and the app
writes `L:VCREW_INPUT_FOCUS` (0 none, 1 text, 2 numeric; reset to 0 after 60 s without updates). The panel polls it every
100 ms and applies its changes. The console logs `VirtualCrew: input focus via message|lvar ...` (Coherent GT debugger)
so you can see which path works.

## Layout

```
toolbar/
├─ build.ps1                               # runs fspackagetool and checks the Community package
├─ VirtualCrewToolbar.xml                  # project for the MSFS package builder
├─ PackageDefinitions/virtualcrew-toolbar.xml   # asset groups: SPB (panel definition) + Copy (html_ui)
└─ PackageSources/
   ├─ InGamePanels/virtualcrew-toolbar.xml      # source of virtualcrew-toolbar.spb
   └─ html_ui/
      ├─ InGamePanels/VirtualCrewPanel/VirtualCrewPanel.{html,css,js}
      ├─ icons/toolbar/ICON_TOOLBAR_VIRTUAL_CREW.svg
      └─ Textures/Menu/toolbar/ICON_TOOLBAR_VIRTUAL_CREW.svg
```

## Build

Requires the MSFS 2024 SDK (`C:\MSFS 2024 SDK`, or `$env:MSFS2024_SDK`). `scripts\package.ps1` runs this script. It
calls `fspackagetool.exe` and stops it once the package files are written (the SDK tool otherwise waits on the simulator).

```powershell
powershell -ExecutionPolicy Bypass -File toolbar\build.ps1
```

Alternatively: MSFS in developer mode, Project Editor, open `VirtualCrewToolbar.xml`, Build All.

The result is `toolbar\Packages\virtualcrew-toolbar\` with `InGamePanels\virtualcrew-toolbar.spb`, `html_ui\...`,
`layout.json` and `manifest.json`.

## Install

Copy the folder `Packages\virtualcrew-toolbar` to the Community folder of MSFS 2024 and restart the simulator. Start
`virtualcrew.exe` (before or after the sim), open the toolbar in a flight and click the headset icon.

## To verify in the simulator

The package could not be built or run without the simulator. Check:

1. The `.spb` compiles: the SPB asset group and the `SimBase.Document Type="InGamePanels"` source follow the community
   template (`InGamePanels.InGamePanelDefinition`); the FS2Crew package has the same layout. If the tool rejects an
   attribute, compare with another installed toolbar package.
2. The icon appears in the toolbar (icon name `ICON_TOOLBAR_VIRTUAL_CREW`, the svg must exist in both `icons/toolbar` and
   `Textures/Menu/toolbar`). Check `manifest.json`: FS2Crew declares dependencies on `fs-base-propdefs`,
   `fs-base-ui` and `asobo-vcockpits-core`; add them if the panel does not load (the panel uses `/templates/ingameUi`).
3. The panel opens and can be resized, and the iframe shows the web panel when the app runs.
4. `SimVar.SetSimVarValue("K:VirtualCrew.SHOW", ...)` reaches the app as the client event `VirtualCrew.SHOW`. A `K:` name
   that is not a standard key event may be ignored by the sim; fallback options: the app maps the event to a standard
   unused key event, or the panel writes an `L:` variable that the app polls.
5. Coherent GT can reach `http://localhost:47820` (XHR with CORS and the iframe). Use the Coherent GT debugger
   (`C:\MSFS 2024 SDK\Tools\CoherentGT Debugger`) to see console errors.
6. The panel sizes: `defaultWidth/Height`, `minWidth/Height` in `PackageSources/InGamePanels/virtualcrew-toolbar.xml`.

# virtualcrew-toolbar

MSFS 2024 Community package with the toolbar panel of Virtual Crew: an iframe with the web panel served by the app at
`http://localhost:47820/` (or the port in `L:VCREW_WEB_PORT` if non-zero). If the app does not answer, the panel shows
"Virtual Crew is not running" and probes again every 3 seconds (XMLHttpRequest to `/api/status`, which is why the web
server sends CORS headers).

## Load sheet panel

A second panel, `PANEL_VIRTUAL_CREW_LOADSHEET` (`html_ui/InGamePanels/VirtualCrewLoadSheet`, own definition
`virtualcrew-loadsheet.xml` and `.spb`), shows the load sheet brought by the dispatcher. It polls `/api/loadsheet`
of the app and signs with `POST /api/loadsheet/sign`; after signing it closes itself 5 s later. It is opened when the
app changes `L:VCREW_LOADSHEET_REQ` (polled by the Virtual Crew panel and the EFB app) with
`Coherent.trigger("TOOLBAR_BUTTON_TOGGLE", "PANEL_VIRTUAL_CREW_LOADSHEET", true)`, or by the toolbar icon. UNVERIFIED in
the simulator: that trigger opening a panel from a panel/EFB, the CSS that tightens the frame, and Kalam loading from
the package. `prebuilt/virtualcrew-loadsheet.spb` must be compiled once with `build.ps1 -CompilePanel` (starts the
simulator); until then `build.ps1` fails: without that definition the trigger above crashes MSFS 2024 (Coherent GT,
access violation) when the dispatcher brings the sheet. Outside the simulator open the page with `?mock=unsigned`,
`signing`, `signed` or `missing`.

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
├─ build.ps1                               # builds the Community package (no simulator; -CompilePanel: .spb)
├─ prebuilt/virtualcrew-toolbar.spb        # compiled panel definition, and the hash of the source it came from
├─ VirtualCrewToolbar.xml                  # project for the MSFS package builder (only for -CompilePanel)
├─ PackageDefinitions/virtualcrew-toolbar.xml   # asset groups: SPB (panel definition) + Copy (html_ui)
└─ PackageSources/
   ├─ InGamePanels/virtualcrew-toolbar.xml      # source of virtualcrew-toolbar.spb
   └─ html_ui/
      ├─ InGamePanels/VirtualCrewPanel/VirtualCrewPanel.{html,css,js}
      ├─ icons/toolbar/ICON_TOOLBAR_VIRTUAL_CREW.svg
      └─ Textures/Menu/toolbar/ICON_TOOLBAR_VIRTUAL_CREW.svg
```

## Build

The package is copied files, like the EFB app: `html_ui` as it is, the compiled panel definition
`prebuilt\virtualcrew-toolbar.spb` (kept in the repository) and `manifest.json` / `layout.json` written by the script.
Paths are written in lower case, as the SDK package tool does. Neither the SDK nor the simulator are needed:

```powershell
powershell -ExecutionPolicy Bypass -File toolbar\build.ps1
```

`scripts\package.ps1` runs it. The result is `toolbar\Packages\virtualcrew-toolbar\`.

### Compiling the panel definition

Only `PackageSources\InGamePanels\virtualcrew-toolbar.xml` (panel id, name, url, sizes, icon) is compiled, into the
`.spb`. Changes to the HTML, JS, CSS or icons do not need it. After changing that XML, with the simulator closed:

```powershell
powershell -ExecutionPolicy Bypass -File toolbar\build.ps1 -CompilePanel
```

It runs `fspackagetool.exe` of the MSFS 2024 SDK (`C:\MSFS 2024 SDK`, `$env:MSFS2024_SDK` or `-Sdk`), which starts the
simulator in package-builder mode. The script stops the processes it started once the `.spb` is written, copies it to
`prebuilt\` and records the hash of the XML in `prebuilt\virtualcrew-toolbar.spb.source-sha256`: commit both files. A
normal build warns when the XML no longer matches that hash.

If the package tool fails from the console, build it in the simulator instead: developer mode, Project Editor, open
`VirtualCrewToolbar.xml`, Build All. Then copy `Packages\virtualcrew-toolbar\InGamePanels\virtualcrew-toolbar.spb` to
`prebuilt\` and write the hash with:

```powershell
powershell -ExecutionPolicy Bypass -File toolbar\build.ps1 -RecordPanelHash
```

## Install

Copy the folder `Packages\virtualcrew-toolbar` to the Community folder of MSFS 2024 and restart the simulator. Start
`virtualcrew.exe` (before or after the sim), open the toolbar in a flight and click the headset icon.

## To verify in the simulator

Check in the simulator:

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

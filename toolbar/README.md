# virtualcrew-toolbar

MSFS 2024 Community package with the toolbar panel of Virtual Crew. It shows a "Show Virtual Crew" button (sends the
custom client event `VirtualCrew.SHOW`, the app shows its window) and an iframe with the web panel served by the app at
`http://localhost:47820/` (or the port in `L:VCREW_WEB_PORT` if non-zero). If the app does not answer, the panel shows
"Virtual Crew is not running" and probes again every 3 seconds (XMLHttpRequest to `/api/status`, which is why the web
server sends CORS headers).

## Minimize, icon and iframe messages

Not yet verified in the simulator.

- The bar has a minimize button. Minimizing hides the window (`visibility: hidden`, the iframe stays loaded) and shows a
  floating 48px round icon (`#VcIcon`, a sibling of the `ingame-ui` element). Clicking the icon restores the window.
- The icon can be dragged (a move of more than 4px is a drag and does not restore); it stays inside the viewport. Position
  and minimized state are stored with `GetStoredData`/`SetStoredData` under `VCREW_ICON_X`, `VCREW_ICON_Y` and
  `VCREW_MINIMIZED`, and restored when the panel is reopened. Default position: right side, 30% from the top.
- The web page in the iframe can talk to the panel with `window.parent.postMessage(msg, "*")`:
  - `{ source: "virtualcrew", type: "minimize" }` minimizes the window.
  - `{ source: "virtualcrew", type: "inputFocus", focused: true|false }`: while an input of the page has focus, the panel
    triggers `FOCUS_INPUT_FIELD` / `UNFOCUS_INPUT_FIELD` so keystrokes do not reach the sim bindings (also unfocused when
    minimizing or closing the panel).

## Layout

```
toolbar/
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

Option A, command line (MSFS 2024 SDK installed):

```
"C:\MSFS 2024 SDK\Tools\bin\fspackagetool.exe" -nopause "D:\projects\virtualcrew\toolbar\VirtualCrewToolbar.xml"
```

Option B: MSFS in developer mode, Project Editor, open `VirtualCrewToolbar.xml`, Build All.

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

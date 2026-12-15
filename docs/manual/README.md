# User manual

The user manual of Virtual Crew, in English and in Spanish, is an HTML document printed to PDF by a headless Chromium-based browser.

## Build

```powershell
python docs\manual\build_manual.py [--lang en|es] [--output build\manual\VirtualCrew-Manual.pdf] [--version 1.0.1] [--browser <path>]
```

- Python 3 standard library only; no packages to install.
- Needs Microsoft Edge or Google Chrome (found automatically; or `--browser <path>`, or the environment variable
  `VIRTUALCREW_MANUAL_BROWSER`). The browser runs with a temporary profile, so it works while your browser is open.
- The version on the cover is read from `project(VirtualCrew VERSION x.y.z)` in the root `CMakeLists.txt`
  (override with `--version`).
- `--lang en` (default) builds `manual.html`; `--lang es` builds `manual_es.html` (Spanish from Spain).
- Default output: `build\manual\VirtualCrew-Manual.pdf` for English and `build\manual\VirtualCrew-Manual_ES.pdf` for Spanish
  (`build/` is not committed). `scripts\package.ps1` builds both next to the exe.
- `--save-html <dir>` also writes the final HTML site (with the table of contents filled in) to inspect it in a browser.

## Structure

| File | What |
| --- | --- |
| `manual.html` | The whole content: cover, `<!--TOC-->` placeholder, and one `<section class="chapter" id="...">` per chapter |
| `manual_es.html` | The Spanish translation of `manual.html`: same structure, ids, classes and figures (`<html lang="es">`, "Figura #."). Crew lines come from `voices/es/phrases.json`; checklist items stay in English, as the Spanish crew says them. Keep it in step with `manual.html` |
| `manual_es.css` | Loaded after `manual.css` only by `manual_es.html`: Spanish text of the CSS-generated strings (footer, "Capítulo", call-out titles) |
| `manual.css` | A4 print style: `@page` margins and footer (page number in a margin box), cover page, headings numbering (CSS counters), tables, call-outs, phase cards |
| `images/` | Logos and cover photo (copies of `branding/out` and `branding/source`, which is not committed) |
| `images/screens/` | Screenshots of the application (generated, committed; see below) |
| `capture_screenshots.py` | Regenerates `images/screens/*.png` |
| `build_manual.py` | The generator |

The generator replaces `{{VERSION}}`, gives an id to every `<h2>`, builds the table of contents from the chapters,
prints once to find the page of each chapter (read from the named destinations of the PDF), fills the page numbers in
and prints the final PDF.

## Screenshots

The figures are real screenshots of the application, produced without the simulator and without showing any window:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Preset debug      # builds the testbench (build\installer\VirtualCrewSetup.exe is used as it is)
python docs\manual\capture_screenshots.py [--only main,settings,web,installer] [--testbench <exe>] [--installer <exe>] [--qt-bin <Qt bin>] [--browser <path>]
```

- Qt windows (`main-*`, `settings-*`): `virtualcrew-testbench.exe --screenshots <folder>` (code in `app/testbench/ScreenshotMode.cpp`) runs the
  real crew on the simulated aircraft with the Qt *offscreen* platform, drives it (start flight, phases, checklist) and grabs the main
  window, the settings window and a briefing dialog with `QWidget::grab` at 2x. Volume 0 and temporary settings: your settings are not touched.
- Web panel (`web-*`): `virtualcrew-testbench.exe --offscreen` (no window, web panel on port 47821) driven through the web API, and a headless
  Edge/Chrome through the DevTools protocol (the toolbar-panel and EFB sizes are the same page at 360x640 and 800x500, `?host=efb`).
- Installer (`installer-*`): `VirtualCrewSetup.exe /preview=<folder>` (150 % pages). The options page shows folders of the machine, so it is
  only captured with `--installer-options`; it is not used in the manual.
- Not captured: the toolbar panel and the EFB inside MSFS itself, and the tray menu (the testbench has no tray icon).
- Check the images before committing: no user names or personal paths, and keep the total small (about 2 MB now).

## Editing

- Each chapter is a `<section class="chapter" id="...">` with one `<h1>`; chapters start on a new page and are numbered
  automatically. Sections are `<h2>` (numbered automatically), sub-sections `<h3>`.
- The first chapters are generic (they describe what is the same for every aircraft); what is particular to each aircraft goes in an
  appendix, `<section class="chapter" id="b737" data-appendix>`: the attribute `data-appendix` makes it lettered (Appendix A, B...) in the
  chapter heading, the section numbers (A.1, A.2...) and the table of contents, and it does not count as a numbered chapter. All the appendices have the same
  structure (roles, flight at a glance, phase by phase, flows, checklists, callouts, briefings, autoflight, cabin crew and particulars): to add an
  aircraft, copy the last appendix and keep the sections in that order. The autoflight phrases are listed (and derived from the code) in the chapter *Autoflight commands*.
- Helpers: `<span class="btn">PRIMARY</span>` (`btn sec`, `btn danger`), `<kbd>`, `<span class="mono">` for paths,
  `<div class="note|tip|warn">`, `<div class="phase">` cards in the flight walkthrough, column widths `w20`... on `<th>`.
- Figures: `<figure id="fig-x"><img src="images/screens/x.png" alt="..."><figcaption>Figure #. Text</figcaption></figure>`; the build numbers
  them in order (`#` becomes the number) and `{{fig:fig-x}}` in the text becomes a link "Figure N". Side by side: wrap them in `<div class="fig-row">`.
  Size classes on the figure: `fig-w90`, `fig-w100`, `fig-w105`, `fig-w110`, `fig-h95` (see `manual.css`). Check the pagination after adding one
  (a figure that does not fit jumps to the next page and leaves a gap).
- Keep the manual in line with the application: flows are in `app/src/aircraft/b38m/flows/B38mFlows.cpp`, checklists in
  `checklists/B38mChecklists.cpp`, briefing fields in `briefing/B38mBriefing.cpp`, phases in `B38mSop.cpp`.
- If you change a logo in `branding`, copy it again to `images/`.

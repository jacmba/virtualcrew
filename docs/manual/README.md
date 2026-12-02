# User manual

The user manual of Virtual Crew (English) is an HTML document printed to PDF by a headless Chromium-based browser.

## Build

```powershell
python docs\manual\build_manual.py [--output build\manual\VirtualCrew-Manual.pdf] [--version 0.1.0] [--browser <path>]
```

- Python 3 standard library only; no packages to install.
- Needs Microsoft Edge or Google Chrome (found automatically; or `--browser <path>`, or the environment variable
  `VIRTUALCREW_MANUAL_BROWSER`). The browser runs with a temporary profile, so it works while your browser is open.
- The version on the cover is read from `project(VirtualCrew VERSION x.y.z)` in the root `CMakeLists.txt`
  (override with `--version`).
- Default output: `build\manual\VirtualCrew-Manual.pdf` (`build/` is not committed).
- `--save-html <dir>` also writes the final HTML site (with the table of contents filled in) to inspect it in a browser.

## Structure

| File | What |
| --- | --- |
| `manual.html` | The whole content: cover, `<!--TOC-->` placeholder, and one `<section class="chapter" id="...">` per chapter |
| `manual.css` | A4 print style: `@page` margins and footer (page number in a margin box), cover page, headings numbering (CSS counters), tables, call-outs, phase cards |
| `images/` | Logos and cover photo (copies of `branding/out` and `branding/source`, which is not committed) |
| `build_manual.py` | The generator |

The generator replaces `{{VERSION}}`, gives an id to every `<h2>`, builds the table of contents from the chapters,
prints once to find the page of each chapter (read from the named destinations of the PDF), fills the page numbers in
and prints the final PDF.

## Editing

- Each chapter is a `<section class="chapter" id="...">` with one `<h1>`; chapters start on a new page and are numbered
  automatically. Sections are `<h2>` (numbered automatically), sub-sections `<h3>`.
- Helpers: `<span class="btn">PRIMARY</span>` (`btn sec`, `btn danger`), `<kbd>`, `<span class="mono">` for paths,
  `<div class="note|tip|warn">`, `<div class="phase">` cards in the flight walkthrough, column widths `w20`... on `<th>`.
- Keep the manual in line with the application: flows are in `app/src/aircraft/b38m/flows/B38mFlows.cpp`, checklists in
  `checklists/B38mChecklists.cpp`, briefing fields in `briefing/B38mBriefing.cpp`, phases in `B38mSop.cpp`.
- If you change a logo in `branding`, copy it again to `images/`.

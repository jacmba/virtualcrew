---
name: manual-update
description: Use when user-visible behaviour changes and the English and Spanish user manuals (docs/manual) must be edited, their screenshots regenerated or the PDFs built.
---

# Update the user manual

Read `docs/manual/README.md` first. Two parallel documents, both CRLF:

- `docs/manual/manual.html` (English) and `docs/manual/manual_es.html` (Spanish from Spain, `<html lang="es">`, "Figura #.").
  Same structure, ids, classes and figures; keep them in step. Styles: `manual.css`, `manual_es.css` (Spanish CSS strings).
- Structure: generic chapters first (introduction, requirements, installation, first start, interfaces, flying, crew services,
  voice recognition, autoflight commands, troubleshooting, uninstall, license), then one appendix per aircraft
  `<section class="chapter" id="b737" data-appendix>` and `id="fenix"`. All appendices have the same sections in the same order
  (roles, flight at a glance, phase by phase, flows, checklists, callouts, briefings, autoflight, cabin crew, particulars). What
  is the same for every aircraft goes in the generic chapters, what differs in the appendix.
- Spanish crew lines must match `voices/es/phrases.json`; checklist items stay in English (as the Spanish crew says them).
  Screens show checklist text in English.

## Steps

1. Edit the English HTML, then the Spanish one. Use the Edit tool (keeps CRLF; lines are very long, use unique snippets).
   Helpers: `<span class="btn">`, `<kbd>`, `<span class="mono">`, `<div class="note|tip|warn">`, `<div class="phase">`,
   figures `<figure id="fig-x"><img src="images/screens/x.png" ...><figcaption>Figure #. ...</figcaption></figure>`,
   references `{{fig:fig-x}}`.
2. Keep it true to the code: flows, checklists, briefing fields and phases per aircraft (`app/src/aircraft/<id>/`); autoflight
   phrases come from the code (see the chapter *Autoflight commands*, `virtualcrew-testbench --order`).
3. Screenshots (only if the UI changed; offscreen, no personal data): `python docs\manual\capture_screenshots.py [--only main,settings,web,installer]`.
   Check the images before reporting (no user names or paths). Do not add the installer options page.
4. Build and look at the PDFs: `python docs\manual\build_manual.py` and `python docs\manual\build_manual.py --lang es`
   (Edge or Chrome needed; output `build\manual\VirtualCrew-Manual.pdf` and `VirtualCrew-Manual_ES.pdf`; `--save-html <dir>` to
   inspect). Check pagination: a figure that does not fit leaves a gap.
5. A new aircraft: copy the last appendix in both files, keep the section order, add the chapter to the introduction list.
6. Add the change to `CHANGELOG.md`.

---
name: release
description: Use when preparing a Virtual Crew release - building the installer, the manual PDFs and screenshots, verifying the artefacts, and writing the commit message, GitHub release notes and flightsim.to listing. Never publishes by itself.
---

# Release

Only the user commits, tags and publishes. Checklist copy: `docs/runbooks/release-checklist.md`.

1. Version bumped everywhere (`bump-version` skill) and `CHANGELOG.md` has the release section with the date.
2. Tests: `scripts\build.ps1 -Preset debug`, or the test exes as described in `CLAUDE.md`. All green. Run both timelines
   (`--timeline` with and without `--aircraft a32x`) and read them.
3. Screenshots, if the UI changed (offscreen, no personal paths): `python docs\manual\capture_screenshots.py [--only main,settings,web,installer]`
   (needs a debug build of the testbench and `build\installer\VirtualCrewSetup.exe` for the installer shots).
4. Manuals: `python docs\manual\build_manual.py` and `python docs\manual\build_manual.py --lang es` (needs Edge or Chrome;
   output in `build\manual\`). Check page count and that no figure leaves a gap. Both HTML files must match in structure.
5. Installer: `powershell -ExecutionPolicy Bypass -File scripts\package.ps1 [-Sign]` builds the release app, the toolbar and
   EFB packages (EFB needs Docker Desktop), the manuals and `dist\VirtualCrewSetup-<version>.exe`. `-Sign` only with the
   user's certificate in the store; the installer is unsigned otherwise, so Windows SmartScreen warns: say so in the notes
   ("More info > Run anyway").
6. Verify: file name and version in the properties of the exe, install on a clean folder if possible, SHA-256
   (`Get-FileHash dist\VirtualCrewSetup-<version>.exe`), and scan on VirusTotal by the user (an unsigned
   installer can give false positives; state the hash in the release notes).
7. Texts to hand to the user (do not post): commit message `X.Y.Z: <short list of user-visible changes>` (the repository
   style, see `git log`); GitHub release notes from the CHANGELOG section (English, bullet list, SHA-256, SmartScreen note,
   requirements: MSFS 2024, Windows 10/11 x64, SimBrief optional); flightsim.to listing in the style of the previous
   `dist\flightsim-to-listing.md` (title, summary, category, compatibility, tags, description with sections per feature).
8. CI: the GitHub Actions pipeline in `.github/workflows/release.yml` (if present) builds the release from a `release/*`
   branch or tag; check its file for the exact trigger before relying on it, and never change secrets or publish from it.
9. Never include `dist\`, `build\`, logs or the user's settings in a commit.

---
name: bump-version
description: Use when the Virtual Crew version number changes (new release, 1.0.1 -> next) to update every file that holds it, keeping line endings, and add the CHANGELOG entry.
---

# Bump the version

Replace the old version (call it OLD, e.g. 1.0.0) with the new one (NEW) in exactly these places. Confirm first with
`git grep -n "OLD" -- . ":!*package-lock.json"` (and the lock file by hand).

| File | What |
| --- | --- |
| `CMakeLists.txt` | `project(VirtualCrew VERSION x.y.z ...)`: the source of the app, installer name, manual cover and toolbar manifest |
| `docs/manual/build_manual.py` | usage line in the docstring (`--version`) |
| `docs/manual/README.md` | the same `--version` example |
| `efb/build.ps1` | `package_version` (not `minimum_game_version`) |
| `efb/PackageDefinitions/virtualcrew-efb.xml` | `<AssetPackage Version="...">` |
| `efb/PackageSources/VirtualCrewEfb/package.json` | the project's own `"version"` |
| `efb/PackageSources/VirtualCrewEfb/package-lock.json` | only the two own entries: top-level `"version"` and `packages[""].version` (lines 3 and 9); never the dependencies |
| `installer/build.ps1` | the `-Version` example in the header comment |
| `installer/README.md` | the `-Version` example of the build command |
| `toolbar/PackageDefinitions/virtualcrew-toolbar.xml` | `<AssetPackage Version="...">` |

Not edited by hand (generated, git-ignored): `efb/Packages/*/manifest.json` (written by `efb/build.ps1` from `package_version`),
`toolbar/Packages/*/manifest.json` (written by `toolbar/build.ps1` from `CMakeLists.txt`), `dist/`, `build/`.
Left alone on purpose: `installer/src/ui/app.manifest` (`assemblyIdentity` 1.0.0.0 is a fixed side-by-side identity, not the product version).

## How

- All these files are CRLF. Edit with the Edit tool (it keeps the endings) or a byte-safe script, never PowerShell
  `Set-Content` without care. Check afterwards: `git diff --stat` shows one-line changes only (a whole-file diff means the
  line endings were changed: undo and redo).
- Then `git grep -n "OLD"` must only show unrelated hits (dependency versions, history, CHANGELOG).
- `CHANGELOG.md`: rename "## [OLD+] - Unreleased" to "## [NEW] - <date>" (date from the user) when releasing, or open a
  new "Unreleased" section on top. Keep Added / Changed / Fixed.
- Rebuild (`scripts\build.ps1 -Preset debug`) so `VC_VERSION` is regenerated, and rebuild the manuals (`docs/manual/build_manual.py`
  reads the version from `CMakeLists.txt`).
- Do not commit or tag: the user does (tag `vX.Y.Z`).

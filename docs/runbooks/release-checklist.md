# Release checklist

Companion of the `release` skill. The user commits, tags and publishes; an agent prepares everything and lists what is left.

- [ ] `CHANGELOG.md`: section of the version with the date, items grouped Added / Changed / Fixed.
- [ ] Version bumped in every file (`bump-version` skill); `git grep` for the old version shows nothing relevant.
- [ ] `scripts\build.ps1 -Preset debug`: all tests pass (or `vc_tests.exe`, `vc_qt_tests.exe`, `vc_testbench_tests.exe` by hand).
- [ ] Timelines of both aircraft complete (`--timeline`, `--aircraft a32x`, also `--ssr ivao`, `--night`, `--go-around`).
- [ ] `python voices\check_catalogue.py --lang en` and `--lang es` pass; new recordings generated and listened to.
- [ ] Screenshots regenerated if the UI changed (`capture_screenshots.py`), no personal data in them.
- [ ] Manuals build: `build_manual.py` and `build_manual.py --lang es`; both HTML files match; pagination checked.
- [ ] `scripts\package.ps1 [-Sign]` ends with `Installer: ...\dist\VirtualCrewSetup-<version>.exe` (EFB build needs Docker;
      the toolbar panel only needs recompiling, `toolbar\build.ps1 -CompilePanel`, when its panel XML changed).
- [ ] Installer checked: version in file properties, installs over the previous version, Community packages present,
      `exe.xml` entry optional, uninstall works.
- [ ] SHA-256 of the installer noted (`Get-FileHash`). VirusTotal scan by the user. Unsigned installer: SmartScreen warning.
- [ ] `THIRD-PARTY-NOTICES.txt` and the license text current (ElevenLabs attribution, Piper, Vosk, Kalam).
- [ ] Texts for the user: commit message, GitHub release notes (from the CHANGELOG, SHA-256, SmartScreen note), flightsim.to
      listing (`dist\flightsim-to-listing.md` is the previous one).
- [ ] The user commits and pushes; tag `v<version>`; the GitHub Actions release pipeline (`.github/workflows/release.yml`) builds
      from the `release/*` branch if it is present; the user attaches the installer and publishes.
- [ ] Open the next "Unreleased" section in `CHANGELOG.md`.

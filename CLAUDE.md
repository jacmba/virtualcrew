# Virtual Crew - rules for AI agents

Virtual Crew is a free, open-source (GPL-3.0, never sold) virtual first officer, cabin crew and dispatcher for MSFS 2024.
External Windows application (C++20, Qt 6.8.1, MSVC, CMake + Ninja) that talks to the simulator with SimConnect; the
user sees it in a toolbar panel, an EFB app and a web panel. Aircraft: Asobo 737 MAX 8 (`b38m`) and Fenix A320 (`a32x`).
Voices: English and Spanish. Read `docs/ARCHITECTURE.md` before changing the structure. `HANDOFF.md` is historical (0.5.0
era): do not treat it as current. `CHANGELOG.md` lists what each version contains. The user speaks Spanish in chat.

## Architecture map (hexagonal, in `app/src/`)

- `domain/` (`vc::domain`): pure C++20, no Qt, no SimConnect. `Crew`, `Flow`, `Checklist`, `Procedure` (`CalloutStep`,
  `OrderStep`), `Sop` (the policy an aircraft supplies), runners, `FlightPhase`, `Phrases`.
- `application/` (`vc::app`): `CrewSession` (commands and queries), `VoiceControl`, `SpeechQueue`, `AircraftModule` /
  `AircraftRegistry`, shared crew in `application/crew/` (cabin, dispatcher, load sheet), `voice/` (`SpeechWords`,
  spoken briefings and autoflight orders), the ports in `application/ports/` (`SimulatorPort`, `VoicePort`,
  `SpeechRecognizerPort`, `SettingsRepository`, `DiagnosticLog`...).
- `aircraft/b38m/`, `aircraft/a32x/`: one module each (library `vc_b38m`, `vc_a32x`), pure C++20: `*Module`, `*Sop`,
  `flows/`, `checklists/`, `procedures/`, `checks/`, `monitors/`, `briefing/`, `*Controls`, `*Autoflight`, `*Variables`.
- `infrastructure/<adapter>/` (`vc_infra_<adapter>`): simconnect, audio, persistence, web, speech (Vosk), input, fenix,
  simbrief, logging, clock. `presentation/`: Qt Widgets UI. `main.cpp`: composition root (`AircraftRegistry::add`).
- `testbench/` (`virtualcrew-testbench.exe`): the real crew on a simulated aircraft. `tests/` (`vc_tests`, no Qt) and
  `tests_qt/` (`vc_qt_tests`, adapters). Others: `toolbar/`, `efb/`, `installer/`, `voices/`, `docs/manual/`, `scripts/`.
- Dependencies point inwards only; domain, application and aircraft use the standard library only.
- New aircraft: see `docs/runbooks/adding-an-aircraft.md` (implement `AircraftModule`, register it in `main.cpp` and the
  testbench, add a flight test and a manual appendix).

## Build and test

- `powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Preset debug|release|core [-NoTest] [-BuildDir build\<name>] [-Target <t>]`.
  `core` = pure layers and their tests without Qt. `ctest` is not on the PATH: run the test exe directly, with Qt in the PATH:
  `$env:Path = "C:\Qt\6.8.1\msvc2022_64\bin;$env:Path"; .\build\<name>\app\vc_tests.exe --gtest_filter=Suite.*`
  (`vc_qt_tests.exe` for the adapters).
- Several agents work in parallel: use your own build folder `build\<name>` (`-BuildDir build\<name>`), never clobber
  `build\debug`. A running testbench locks its exe (leftover `*.old.exe`): see `docs/runbooks/troubleshooting-build.md`.
- Testbench (needs Qt in the PATH): `virtualcrew-testbench.exe --timeline out.md [--aircraft a32x] [--ssr ivao]
  [--night] [--last-flight] [--go-around] [--no-cabin] [--no-dispatcher]` flies a whole flight in simulated time and
  writes a Markdown timeline; `--order "heading two seven zero" --language en|es` shows what the autoflight order parser
  does; `--screenshots <dir>`, `--offscreen`, `--listen`, `--listen-file <wav>`. It is a GUI exe: run it through
  `cmd /c "<exe> <args> > file 2>&1"` to capture its output.
- Voice engine (optional): `scripts\fetch_vosk.ps1` once. Package: `scripts\package.ps1` (see `release` skill).

## Conventions

- Code, comments, docs, commits in English. Exception: `docs/manual/manual_es.html` is Spanish (Spain).
- Preserve each file's line endings: almost every tracked file is CRLF; check with `grep -c $'\r$' file` before editing and
  never rewrite a whole file just to change endings. New files: CRLF.
- Never commit or push unless the user asks (the user commits). Do not edit files you were not asked to touch while other
  agents work in parallel.
- Tests for every behaviour change (GoogleTest in `app/tests`; a complete flight per aircraft in `B38mFlightTest`,
  `A32xFlightTest`). Run the affected suites and the timelines of both aircraft before reporting done.
- Privacy: the user's logs in `Documents\VirtualCrew` (`virtualcrew.log`, `virtualcrew.previous.log`, probe logs) and the
  private reference documents of the user are read locally only, never sent to an external service, never pasted in commits
  or docs. Screenshots must show no user names or personal paths.
- Secrets: never print or log `ELEVENLABS_API_KEY` or any key.
- Voices: captain and first officer are Piper (`voices/generate_voices.py`). ElevenLabs only for the cabin crew, the
  dispatcher and sound effects (`voices/generate_elevenlabs.py`), and only when the free quota allows (about 10,000
  characters a month; use `--dry-run` first). ElevenLabs audio needs attribution (see `THIRD-PARTY-NOTICES.txt`).
- Spanish convention: callouts, conversation and numbers in Spanish; checklist items, mode names and FMA calls in English
  said with a Spanish accent. In `voices/es/phrases.json`: `"text"` is the English original, `"speak"` the respelling
  for Piper ("Flight deck door?" -> "¿Flait dek dor?"), `"recognize": "en"` so the English Vosk model listens for it.
  Use "comandante", never "capitán".
- Every user-visible change goes in `CHANGELOG.md` (under "Unreleased") and, if it changes behaviour the user sees, in
  both manuals.

## Version bump and release

The version lives in several files: see `.claude/skills/bump-version/SKILL.md`. Release process:
`.claude/skills/release/SKILL.md` and `docs/runbooks/release-checklist.md` (installer `dist\VirtualCrewSetup-<version>.exe`,
manual PDFs, GitHub release, flightsim.to listing). Only the user publishes.

## Project skills (`.claude/skills/`)

`add-voice-phrase`, `bump-version`, `release`, `aircraft-sop-change`, `voice-recognition-change`, `manual-update`.
Runbooks: `docs/runbooks/` (build troubleshooting, diagnosing a user's flight log, adding an aircraft, release checklist).

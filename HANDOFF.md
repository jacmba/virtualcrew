# Handoff: Virtual Crew 0.5.0 (work in progress, nothing committed)

Status on 2026-12-09. Everything below is in the working tree of `master`, uncommitted. The user commits
himself. Do not commit or push unless asked. Communicate with the user in Spanish; code, comments and docs in English.

## How to build, test and run

- Build + all tests (273 pass): `powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Preset debug`
- Testbench (needs Qt in PATH): `$env:Path = "C:\Qt\6.8.1\msvc2022_64\bin;$env:Path"`
  - Interactive (simulated aircraft + web panel): `.\build\debug\app\virtualcrew-testbench.exe`
  - Whole flight in simulated time: `.\build\debug\app\virtualcrew-testbench.exe --timeline timeline.md`
    Options: `--night`, `--ssr ivao`, `--last-flight`, `--no-cabin`, `--aircraft a32x` (simulated Fenix A320 instead of the 737)
  - A running testbench locks the exe and breaks the link step. `build/debug/app/virtualcrew-testbench.old.exe`
    is a leftover of that and can be deleted.
- Installer: `scripts/package.ps1` -> `dist\VirtualCrewSetup-0.4.0.exe` (last built before the dispatcher work:
  rebuild it).
- Voices:
  - Piper (captain/FO): `voices/.venv/Scripts/python voices/generate_voices.py --lang en --only id1,id2`
  - ElevenLabs (flight attendant, dispatcher, effects): `voices/generate_elevenlabs.py` (see `--dry-run`, `--variant`,
    `--only`, `--effects`, `--sample`). Key in the USER environment variable `ELEVENLABS_API_KEY` (restricted key:
    TTS and sound effects only). Free plan, about 10,000 characters a month; this month is almost used up.
  - Effects editing without API calls: `voices/effect_edit.py` (reads the `edit` object of each effect in
    `voices/common/effects.json`, raw files in git-ignored `voices/build/raw/common/effects/`).
  - PA loudspeaker effect: `voices/pa_effect.py` (applied automatically by the generator to `channel: pa` lines).
  - Check: `python voices/check_catalogue.py`

## 0.5.0: voice recognition with Vosk (first iteration, preview)

- Fetch the engine and the model once: `powershell -ExecutionPolicy Bypass -File scripts/fetch_vosk.ps1` (SHA-256 checked,
  installs in git-ignored `third_party/vosk/` and `models/vosk/en/`). Without them everything builds and the mode says
  "speech recognition not available"; the model tests are skipped.
- Live evaluation: `$env:Path = "C:\Qt\6.8.1\msvc2022_64\bin;$env:Path"`, then
  `.\build\debug\app\virtualcrew-testbench.exe --listen [--device "<name>"]` (`--list-devices` lists them),
  or `--listen-file <wav>`. It prints text, confidence, latency and the verdict of `VoiceControl`.
- New setting "Operation mode" (Button / Voice recognition), "Soft mute button/key", "Audio input device". In voice mode the
  primary button toggles the hard mute (muted at start); the voice does what the primary button did.
- Architecture: see `docs/ARCHITECTURE.md` (Speech adapter, hold observer, `VoiceControl`). Manual: chapter "Voice recognition (preview)".
- Untested: live microphone, push-to-talk observation while another program holds the key, the icon inside MSFS (EFB, toolbar).

## What 0.4.0 contains (done)

1. Multi-language voice layout: `voices/<lang>/{male,female,...}/`, `voices/<lang>/phrases.json`, setting
   "Voice language" (only English).
2. Engine start led by the FO: briefing field "Start sequence" (2 then 1 default / 1 then 2); primary button
   "Start engine two/one", FO "Check", packs OFF before the first engine, start switch to GND
   (`procedures/EngineStartProcedure.*`).
3. Taxi lights: after the before taxi checklist, primary button "Clear on the left" -> FO "Clear on the right" +
   runway turnoff and taxi lights ON (`taxiLightsFlow`).
4. Cabin crew (`monitors/CabinMonitor.*`): one flight attendant, voice Female (Alice, default) / Male (Daniel), PA
   lines on a separate non-blocking cabin channel (setting "Cabin volume", 60 %), interphone lines through the crew
   queue. Events: EOBT-20 knock + boarding request, EOBT-5 boarding PA, EOBT doors PA + armed report, first engine
   start safety demo (+ dim lights at night), cabin secure in taxi, 10,000 ft, service, descent, FO "landing in two
   minutes", arrival. EOBT = end of the FO preflight (~25 min).
5. At the EOBT doors event: `CLOSE_AIRCRAFT_DOORS` and, 6 s later, `TOGGLE_JETWAY` (only if a door was open).
   Stairs are NOT removed (no state available; a toggle could call them).
6. Dispatcher and load sheet (`monitors/DispatcherMonitor.*`, `LoadSheetBuilder.*`, setting "Dispatcher (load
   sheet)"): at 15 min of preflight, knock + dispatcher (ElevenLabs voice Brian); in-sim toolbar panel
   `toolbar/.../VirtualCrewLoadSheet/` (printed form, values in blue handwriting font Kalam, sign by typing the name ->
   handwritten name + procedural signature stroke; closes 5 s later; dispatcher thanks, captain "Thanks, see you").
   EFB/web "Load sheet" button reopens it read-only. App <-> panel: `GET /api/loadsheet`, `POST /api/loadsheet/sign`,
   `POST /api/loadsheet/open`; auto-open via `L:VCREW_LOADSHEET_REQ` polled by the Virtual Crew panel and the EFB,
   which call `Coherent.trigger("TOOLBAR_BUTTON_TOGGLE", "PANEL_VIRTUAL_CREW_LOADSHEET", true)`.
   Browser preview: `VirtualCrewLoadSheet.html?mock=unsigned|signing|signed|missing`.
7. Version 0.4.0 everywhere, ElevenLabs attribution (THIRD-PARTY-NOTICES, manual, README, voices/README; those audio
   files are under the ElevenLabs terms, not the GPL), Kalam font (OFL) in the notices, manual screenshots
   regenerated (before the dispatcher work).
8. VR/V2 autofill: dropped. The code already reads `L:AIRLINER_V1/VR/V2_SPEED`; the Asobo MAX only fills V1.

## Pending

1. **Retest load sheet in the simulator** (panel recompiled and installed 2026-12-09; app rebuilt with CORS Sign fix,
   greeting + captain ack, Load sheet button visibility, Close button, larger defaults). Checklist:
   - Button hidden until the dispatcher arrives; greeting + captain "Thank you."; Sign works; Close / title-bar close;
     default size usable; closes 5 s after Sign; dialogue after Sign; EFB/toolbar reopen; values plausible; FO not blocked.
   - Doors (still unverified): all doors close (cargo too); jetway retracted; no jetway at a remote stand; doors open
     when the jetway attaches; the 6 s delay.
   Commit `prebuilt/virtualcrew-*.spb` + `.source-sha256` with the rest when ready.
3. **Male flight attendant voice**: when the ElevenLabs quota renews, `generate_elevenlabs.py --variant male`
   (~5,533 characters). Until then "Male" falls back to the female recordings. Then repackage.
4. Regenerate the manual screenshots for the new "Dispatcher (load sheet)" setting
   (`python docs/manual/capture_screenshots.py --only main,settings`, offscreen, no personal paths).
5. Release notes for 0.4.0 (English markdown, as for 0.3.0).
6. Rebuild the installer (`scripts/package.ps1`) after the panel is recompiled and the retest is good.

## Conventions and gotchas

- Hexagonal architecture: domain <- application <- aircraft/b38m, infrastructure, presentation (`docs/ARCHITECTURE.md`).
- Files use CRLF line endings: preserve them.
- A tooling issue turned `\1` in some generated text into a raw 0x01 byte once (`check_catalogue.py`); if a regex
  replacement looks wrong, check for control characters.
- ElevenLabs sound effects come back at 44.1 kHz whatever is requested; the generator handles it.
- Images for docs must be generated offscreen and must not show personal paths.

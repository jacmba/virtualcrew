# Changelog

All notable changes to Virtual Crew are listed here, newest first. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/)
(0.x were the pre-release versions; there was no 0.9.0 and 0.6.0 was never built on its own).

## [1.0.1] - Unreleased

### Added

- A320: the crew talks at the start of the flight, and the flight can be started by voice for every aircraft
  ("let's get started"; in Spanish "vamos al lío" or "empecemos").
- A320 line up: the first officer answers "Check" and makes the cabin announcement. Takeoff: the first officer answers
  "Check" and turns the landing lights on.
- `CHANGELOG.md`, rules for AI coding agents (`CLAUDE.md`, `AGENTS.md`, project skills) and runbooks in `docs/runbooks/`.
- GitHub Actions release pipeline.

### Changed

- Autoflight voice orders are never accepted on the ground; in the air they are accepted from gear up (before the flaps
  are retracted).
- A320 flight control check: the inputs are expected in order (elevator, ailerons, rudder) and the first officer answers
  "Ready" ("Listo" in Spanish).
- A320 brake check: a lighter pedal press is enough.
- The cabin chime before takeoff is made with the flight attendant call button (737: ATTEND held about half a second; A320: CALLS ALL) instead of cycling the seat belts sign.
- A320 Spanish: the acronyms of the checklist items are pronounced as English letters with a Spanish accent.

### Fixed

- A320 flight control check: the elevator direction was inverted.
- The briefing values typed in the EFB are kept when the EFB is closed and opened again.

## [1.0.0] - 2026-12-14

### Added

- Go-around by voice ("go around, flaps"; Spanish "motor y al aire, flaps") or with the SECONDARY button, from gear down
  until touchdown: the first officer sets the go-around flaps.
- At the minimums, "continue" (Spanish "a la vista, sigo" or "sigo") is answered "Check".
- Flexible approach configuration by voice: gear down at any time of the approach, flaps in sequence, "check speed" when
  too fast.
- Anti-ice field in the departure briefing; on the A320 the first officer sets engine and wing anti-ice as briefed after
  start.
- Spanish aliases: "takeoff" accepted as well as "despegue"; "briefing de despegue" and "briefing de llegada".
- Fenix A320: "speed check" before every flaps readback, on departure and approach.
- Fenix A320: the cockpit preparation checklist is offered during the preflight once the departure briefing is done.
- User manual: autoflight commands chapter with the voice orders of each aircraft.

### Changed

- User manual restructured: generic chapters plus one appendix per aircraft (Boeing 737 MAX 8, Fenix A320), in English
  and Spanish.

### Fixed

- Fenix A320 brake check: easier to trigger, and the first officer answers "Pressure zero".

## [0.8.0] - 2026-12-13

### Added

- Load sheet from SimBrief first (weights, payload, estimated ZFW/TOW/LDW), the aircraft as the fallback.

### Changed

- The briefing values typed by the user take priority over the dictated ones.
- Preflight of 30 minutes on both aircraft; the doors are armed in its last minute.

### Fixed

- 737: the flight control check is recognised with more variants; the landing lights come on at the "Takeoff" call.
- Spanish "Check" acknowledgement; [unk] noise around an order no longer rejects it.
- A320: "clear right" only after the flight control check, answering the captain's "clear left"; the first officer no
  longer switches the fuel pumps on in the preflight.

## [0.7.0] - 2026-12-11

### Added

- Fenix A320 family (A32X) support with the Airbus SOP: its own flows, checklists, callouts, briefings, flight control
  check, monitors and per-aircraft controls.
- Spanish voice pack (callouts and cabin crew in Spanish, checklists in English with a Spanish accent), bilingual cabin
  announcements and voice recognition in Spanish with two models listening together.
- Autoflight orders by voice for both aircraft: the first officer sets the FCU / MCP (altitude, speed, heading, vertical
  speed, modes, autopilot, autothrottle) and reads it back.
- Fenix Virtual Purser handling: it is switched off while the Virtual Crew cabin crew is on.
- Aircraft probe tool to find the variables and events of an aircraft.
- Shared cabin crew, dispatcher and load sheet for every aircraft (SimBrief flight plan check).

### Changed

- A320 SOP reworked; SSR and TCAS settings split.
- A320 FCU / EFIS clean-up after landing; flight directors set during the cockpit preparation.

## [0.6.0] - 2026-12-10

Never built on its own: its changes were released with 0.7.0.

### Added

- Spoken briefings: the captain dictates the departure or approach briefing and the form is filled in.
- Voice recognition: more flexible listening (partial phrases, unknown words around the phrase are ignored).

## [0.5.0] - 2026-12-10

### Added

- Voice recognition with Vosk (offline, English; preview): orders, checklist responses and briefings with the
  microphone, with a mute button or key. New settings: operation mode (button or voice), soft mute button and audio
  input device. `scripts/fetch_vosk.ps1` downloads the engine and the model.
- Testbench tools to evaluate the recognition (`--listen`, `--listen-file`, `--order`).

## [0.4.0] - 2026-12-09

### Added

- Cabin crew: one flight attendant (female or male voice, ElevenLabs) with interphone calls and PA announcements through
  the flight (boarding, doors, safety demonstration, taxi, 10,000 ft, descent, arrival), cabin volume setting.
- Dispatcher and load sheet: the dispatcher calls during the preflight and a printed-form load sheet opens in the
  toolbar panel to be signed.
- Doors closed and jetway removed at departure.
- Multi-language voice layout (`voices/<lang>/phrases.json`) and a voice language setting.
- Engine start led by the first officer (start sequence field in the briefing), taxi lights flow.

## [0.3.0] - 2026-12-06

### Added

- Complete license documents, license shown in the About view, user manual generated as a PDF with screenshots.
- Installer for MSFS 2024 (`VirtualCrewSetup`), signed when a certificate is available.

### Changed

- First officer workflows revised: lights flow refactored, lights off flow and checks reviewed.

### Fixed

- Context menu right click, installer overwrites any previous installation, optional toolbar module recompilation.

## [0.2.0] - 2026-12-04

### Changed

- Full revision of the first officer workflow (flows, checklists and callouts of the 737 MAX).

## [0.1.0] - 2026-12-03

First public iteration, for the Asobo Boeing 737 MAX 8 in MSFS 2024.

### Added

- External C++20 / Qt 6 application connected to the simulator with SimConnect, shown in a toolbar panel, an EFB app and
  a web panel.
- Virtual first officer following the Boeing SOP: preflight countdown, flows, challenge-response checklists, callouts,
  takeoff, approach and go-around procedures, flight control check, SSR policy (VATSIM or IVAO).
- Primary and secondary buttons (keyboard and game controller bindings), briefing mode with typed fields, forced phase
  change forwards and backwards, skip of an item in a discrepancy.
- Own voice pack (Piper, male and female) and a testbench with a simulated aircraft.

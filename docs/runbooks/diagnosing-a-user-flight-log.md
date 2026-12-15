# Diagnosing a user's flight log

Privacy first: the logs belong to the user. Read them locally, never upload or paste them to an external service, never
commit them, and quote only the few lines needed (no names or paths) in docs or issues.

## Where the logs are

`%USERPROFILE%\Documents\VirtualCrew\` (the Documents folder of the user, maybe on OneDrive):

- `virtualcrew.log`: current run. `virtualcrew.previous.log`: the run before (rotated at start-up, UTF-8 with BOM).
- `probe-<date>-<time>.log`: only when the user ran "Probe aircraft variables" (aircraft diagnostic, same lines as in the log).
- `input-events*.txt`: dump of simulator input events (developer diagnostics).

## Format

`yyyy-MM-dd HH:mm:ss.zzz [LEVEL] message`, level DEBUG, INFO, WARN, ERROR, FATAL.

- INFO: adapter events (`SimConnect: connected to ...`, `SimConnect: aircraft "<title>" (...)`, controller bindings,
  `Speech recognition: model en loaded ...`, `Autopilot orders: ...`) and the *notes* of the crew: what the SOP wanted to
  explain about a decision (e.g. what a pedal read during the flight control check, an item skipped or not verified, an
  aircraft override). Notes come from `CrewEvent::Type::Note` and `InteractiveCheck::takeNote()`.
- WARN/ERROR: SimConnect problems, missing voice files, Virtual Purser (Fenix) not reachable, speech engine failures.

## Steps

1. Ask for the version (window title), the aircraft and the moment of the problem. Find the aircraft line to know which module
   (`b38m` / `a32x`) ran.
2. Find the moment by wall-clock time, then read the notes around it. Phase changes and flows are logged by the session:
   `Phase: <phase>`, `Flow: <name>`, `Checklist started/completed/stopped: <name>`, `Check: <name>`, `Order: <text>`.
3. Correlate with the phase machine (`app/src/domain/FlightPhase.h`, `<P>Sop.cpp::nextPhase`): which condition should have moved
   it (ground speed, gear, flaps, flow done)? A step that never happens usually has a variable the aircraft does not publish:
   check `<P>Variables.h` and `docs/research/fenix-a32x-interface.md`.
4. Reproduce in the testbench with the same aircraft and options: `virtualcrew-testbench.exe --timeline out.md [--aircraft a32x]
   [--ssr ivao] [--night] [--go-around] [--last-flight]` and compare the same moment. For a voice problem use `--order` or
   `--listen-file` (see the `voice-recognition-change` skill).
5. Fix with a test (see `aircraft-sop-change`). The tests must reproduce the values read from the log, not the log itself.
6. Add the symptom and the fix to `CHANGELOG.md` ("Fixed").

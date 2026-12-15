---
name: aircraft-sop-change
description: Use when changing what the virtual first officer does for an aircraft - a flow, checklist, callout, order, check, monitor or phase of the 737 MAX (b38m) or the Fenix A320 (a32x).
---

# Change an aircraft SOP

Where things live (`app/src/aircraft/<id>/`, ids `b38m` / `a32x`, class prefix `B38m` / `A32x`):

| Concept | File |
| --- | --- |
| Phase transitions, which flows / checklists / checks belong to which phase, primary action, monitors | `<P>Sop.cpp` (`nextPhase`, `phaseSequence`, `primaryAction`...) |
| Flows of the pilot monitoring (cockpit actions + phrases) | `flows/<P>Flows.cpp` |
| Challenge-response checklists, responders, verifications | `checklists/<P>Checklists.cpp` |
| Takeoff, approach, go-around: `Procedure` with `CalloutStep` and `OrderStep` | `procedures/` |
| Interactive checks (flight control, brakes) | `checks/` |
| Background callouts | `monitors/` |
| Cockpit controls / events and variables | `<P>Controls.*`, `<P>Variables.h` |
| Briefing fields and spoken briefing parsers | `briefing/` |
| Autoflight (FCU / MCP) orders | `<P>Autoflight.cpp` |

Types are in `app/src/domain/` (`Procedure.h`, `Flow.h`, `Checklist.h`, `Sop.h`, `FlightPhase.h`).

## Procedure

1. Read the current code and its tests (`app/tests/aircraft/<P>FlightTest.cpp` replays a complete flight). Read the reference
   in `docs/research/` for the Airbus (`airbus-a320-sop.md`, `fenix-a32x-interface.md`); say which document a change comes from.
2. Change the step. `OrderStep` fields that matter: `order` (phrase of the pilot flying), `orderFor` (aircraft-dependent
   phrase), `confirmation`, `confirmationPrefix` (said before the confirmation, e.g. "speedCheck" on the Fenix), `available`,
   `done`, `unavailablePhrase`, `lane` (orders of a lane stay in sequence; another lane may go first, voice only) and
   `Procedure::extraOrders` (orders possible at any time by voice, never offered by the primary button).
   `ProcedureRunner::freeOrders` / `giveFreeOrder` / `giveCurrentOrder` are what voice control uses.
3. New phrase: use the `add-voice-phrase` skill. A new variable or control: add it to `<P>Variables.h` and the simulated
   aircraft (`app/testbench/SimulatedAircraft.cpp`, `FenixAircraft.cpp` for the A320) so the timeline can fly it.
4. Tests (every behaviour): extend `<P>FlightTest` or the unit test of the piece (`ProcedureRunnerTest`, `ChecklistRunnerTest`,
   `FlowRunnerTest` in `app/tests/domain`), and a voice test if the primary action is also said
   (`app/tests/application/CrewSession*VoiceTest.cpp`).
5. Build in your own folder and run the suites (see `CLAUDE.md`): `vc_tests.exe --gtest_filter=*<P>*:*Procedure*`.
6. Timelines for BOTH aircraft and compare with the previous ones (a change to shared code, `domain` or `application`, affects
   both): `virtualcrew-testbench.exe --timeline build\<name>\tl-b38m.md` and `--timeline ... --aircraft a32x`; also `--ssr ivao`,
   `--night`, `--go-around`, `--last-flight` when relevant. Read the phase, phrases and `INPUT` lines around your change; the
   timeline must end "Result: completed". The exe is a GUI one: `cmd /c "<exe> --timeline <file> > <log> 2>&1"`.
7. Update the manual (`manual-update` skill) and `CHANGELOG.md`. Spanish crew lines: `es` entries as in `add-voice-phrase`.

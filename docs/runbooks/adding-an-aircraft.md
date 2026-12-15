# Adding an aircraft

An aircraft is a module of `app/src/aircraft/<id>/` (library `vc_<id>`, namespace `vc::<id>`), pure C++20. The core does not
change. Use `b38m` (simplest) and `a32x` (full: Fenix, autoflight, Spanish) as models; read `docs/ARCHITECTURE.md`
("Aircraft module", "Shared crew and what an aircraft implements") first.

1. Research: write the reference of the SOP and of the aircraft interface (L-vars, input events, key events) in
   `docs/research/` (see `airbus-a320-sop.md`, `fenix-a32x-interface.md`). The probe (settings > Cockpit tests > Probe aircraft
   variables) helps to discover them.
2. Copy the skeleton: `<P>Module` (derives `app::AircraftModule`: `id`, `displayName`, `matches(AircraftIdentity)`,
   `variables`, `createSop`, options, test actions, briefing fields, `understandsSpokenBriefing`/`parseSpokenBriefing`,
   `understandsAutoflight`/`planAutoflight`), `<P>Sop` (derives `domain::Sop`), `<P>Variables.h`, `<P>Controls.*`,
   `flows/`, `checklists/`, `procedures/` (takeoff, approach, go-around), `checks/`, `monitors/`, `briefing/`.
3. Shared crew: provide `<P>CabinFacts` (`app::crew::CabinFacts`) and `<P>LoadSheet` (`LoadSheetProfile`) and append
   `app::crew::loadSheetVariables()` to `variables()`; the cabin crew and dispatcher then work unchanged.
4. Build: `app/CMakeLists.txt` globs `src/aircraft/<id>/*` into a new `vc_<id>` library (copy the `vc_a32x` lines; link it to
   `vc_tests`, `vc_qt_tests`, `virtualcrew` and the testbench).
5. Register: `registry.add(std::make_unique<vc::<id>::<P>Module>())` in `app/src/main.cpp`, and in the testbench
   (`app/testbench/main.cpp`, option `--aircraft` accepts the id; simulated aircraft in `SimulatedAircraft.cpp` / `FenixAircraft.cpp`).
6. Phrases: new lines through the `add-voice-phrase` skill (en and es).
7. Tests: unit tests per piece and a complete flight in `app/tests/aircraft/<P>FlightTest.cpp`, module test, briefing tests.
   Timeline: `virtualcrew-testbench.exe --timeline out.md --aircraft <id>` must complete.
8. Manual: copy the last appendix in `manual.html` and `manual_es.html` (`manual-update` skill); README, THIRD-PARTY-NOTICES if
   needed; `CHANGELOG.md`.
9. Do not hard-code aircraft names in `domain/` or `application/`; per-aircraft behaviour is a virtual method of the module or
   an option (`AircraftOption`).

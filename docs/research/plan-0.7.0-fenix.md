# Plan: Virtual Crew 0.7.0 — Fenix A32X with Airbus SOP

This plan is based on:
- [fenix-a32x-interface.md](fenix-a32x-interface.md): how to read and operate the Fenix.
- [airbus-a320-sop.md](airbus-a320-sop.md): Airbus SOP flows, checklists and callouts.

## Target

- **Aircraft:** Fenix A319/A320/A321, version **V3** (free update, 2026-10-21; it runs in MSFS 2020 and 2024). We target MSFS 2024.
- **Detection:** the aircraft title / ATC model, plus the variable `N_CONFIG_AIRCRAFT_TYPE`. Its values are 1 to 4; an unwritten L-var reads 0, so 0 means the Fenix is not ready yet.
- **Procedures:** Airbus SOP. The user is always the PF; the virtual crew member is the PM in the other seat. On the ground the roles follow the seats (CM1/CM2).

## Phase 0 — Live verification in the simulator (blocking)

The research cannot confirm the points below; only the simulator can.

1. **Writing variables.** Does a plain SimConnect write of an L-var move a Fenix V3 switch in MSFS 2024? The community tools write through the MobiFlight WASM calculator instead. This decides the whole control layer.
2. **Value meanings to check:**
   - `S_ENG_MODE`, `S_MIP_GEAR`, the pack flow and crossbleed selectors, `A_FC_SPEEDBRAKE`, autobrake;
   - the momentary buttons, which need a 0 → 1 → 0 pulse;
   - the FCU counters, which take relative steps.
3. **Engine parameters:** the names of the N1/N2/EGT/fuel-flow variables (or use the standard `A:` simvars).
4. **Callouts the Fenix plays by itself:** RA heights, "minimum", "retard", possibly "100 above". The virtual crew must never duplicate them.
5. **The Fenix EFB checklist:** its exact wording, taken from screenshots.

Tool: a new **"Probe aircraft variables"** diagnostic.
- It reads every candidate L-var from the research list and logs each value change.
- The user moves switches in the Fenix and the log shows which variable moved and to what value.
- It also tries a write-and-read-back test on a harmless switch (the dome light).

## Phase 1 — Shared crew, independent of the aircraft

Today the flight attendant, the dispatcher and the load sheet live in the 737 module and read its variables. They move to a shared part:
- **Shared part:** the events, the timings, the dialogue and the load sheet logic.
- **Each aircraft module:** only the facts that trigger them, through a small interface: preflight progress, doors to close, first engine started, taxiing, altitudes, gear down, flaps up after landing, weights and payload stations.

The 737 behaviour must stay identical. The current tests and the timeline are the safety net.

## Phase 2 — The A32X module

New `aircraft/a32x/` module with the same structure as `b38m`: variables, controls, SOP (phases), flows, checklists, callouts, briefing and spoken briefing.

### Control layer
- Three kinds of write: position, momentary pulse, and relative counter steps with a cap.
- A "Fenix ready" gate before trusting any read.

### Flows (PM)
- **Preliminary cockpit preparation and cockpit preparation:** overhead scan, ADIRS, lights, signs and pedestal. Kept within what the Fenix lets us do.
- **Before start:** beacon. Below the line: doors closed and beacon on.
- **Engine start:** following the choice of the open question below.
- **After start:**
  - ENG MODE NORM;
  - APU bleed off, then APU off;
  - ground spoilers armed;
  - flaps set as briefed (CONF 1+F/2/3);
  - pitch trim set.
- **Taxi:**
  - autobrake MAX;
  - TO CONFIG test, with a press of `S_ECAM_TO` and then checking that the master lamps stay dark;
  - flight control check, Airbus style;
  - taxi and turnoff lights.
- **Line-up (below the line):** TCAS TA/RA, landing lights, strobes, packs as briefed, cabin call.
- **Takeoff callouts:**
  - "thrust set" (or the Airbus wording chosen);
  - "one hundred knots", "V1", "rotate", "positive climb";
  - gear up on the PF's order;
  - "flaps one" / "flaps up" at the F and S speeds, calculated or read where possible.
- **After takeoff/climb:** packs, APU off if on, flaps up, spoilers disarmed. Then the "after takeoff/climb checklist".
- **Descent and approach:**
  - approach briefing;
  - flaps 1/2/3/FULL on the PF's orders;
  - gear down, ground spoilers armed, autobrake;
  - landing checklist.
- **Landing roll:** "spoilers", "reverse green", "decel", "70 knots", or the "no …" versions.
- **Go-around:** "go around, flaps", "positive climb", "gear up".
- **After landing:** a silent flow covering flaps up, spoilers disarmed, APU start, lights, TCAS STBY and strobes AUTO.
- **Parking:** APU bleed, engines off, beacon off, fuel pumps off, then the parking checklist.
- **Securing:** ADIRS off, oxygen, APU off, batteries off, then the securing checklist.

### Checklists
- Wording from the Fenix EFB checklist where possible, otherwise from the Airbus normal checklist in the research.
- Before start and Before takeoff are split "down to the line" / "below the line". Two PRIMARY prompts each.

### Briefings
- **Departure:** runway, CONF, FLEX temp, V1/VR/V2 (default values from `N_MISC_PERF_TO_V1/VR/V2`), SID, initial altitude, transition altitude, engine-out procedure, packs, start sequence and anti-ice.
- **Arrival:** approach type, runway, minimum, CONF 3/FULL, autobrake, VAPP, go-around altitude and last flight.
- **Spoken briefing:** in English and Spanish, reusing the number and altitude parsers.

### What the PM cannot do (not readable)
- **FMA callouts:** the FMA text is not exposed. The PM skips the FMA announcements, or confirms them generically ("checked") on the PF's call. FMA confirmation stays the PF's job.
- **ECAM memos and TO CONFIG status:** these are replaced by the master-lamp check above.
- **GPU, chocks and pushback:** handled in the Fenix EFB, outside the app.

## Phase 3 — Phrases and voices

- **New phrase ids** for the Airbus lines, for example "positiveClimb", "oneHundredKnots", "spoilers", "reverseGreen", "decel", "seventyKnots", the A32X checklist items and "flapsConfOnePlusF".
- **Reused ids:** the lines that are the same as on the 737 ("V1", "rotate", "gear up").
- **Generation with Piper**, in English and Spanish (no cost). The Spanish texts follow the same rules as the 737 pack, subject to the language decision below.
- **ElevenLabs:** not needed, because the cabin and dispatcher lines do not change.

## Phase 4 — Testbench

- **Simulated A320** in the testbench: its variables and a flight scenario. **Done** (`FenixAircraft`, `FlightScenario::Airframe::A320`, preset "Fenix A320 (A32X)").
- **Timeline:** a whole flight for the A32X module (`--aircraft a32x`). **Done**: completes in about 39 simulated minutes, also with `--last-flight` and `--ssr ivao`.

## Phase 5 — Docs and release

- **User manual:** a chapter for the A32X in English and Spanish (flows, checklists, callouts) and the list of supported aircraft. **Done**: chapter "Flying the Fenix A320" / "Volar el Fenix A320".
- **Release notes.**

## Status (2026-12-10)

`vc_a32x` module registered in the composition root and detected by the live identity (title "FenixA320 CFM SL"); first
slice implemented (phases, PM flows, provisional checklists, cabin facts, load sheet, `StepVariable` action).
Also done: procedures, flight control check, callout monitors, briefings (spoken EN/ES), Airbus phrases EN/ES, the FMA call,
the simulated A320 and full-flight timeline in the testbench (`--aircraft a32x`), and the user manual (EN/ES).
Pending: Piper recordings of the new Spanish phrases, the Phase 0 checks in the live Fenix, the wording of the Fenix EFB checklists.

## Decisions (user, 2026-12-10)

1. **Callouts with the Spanish voices:** Spanish, like on the 737. Checklists stay in English with a Spanish accent.
2. **Engine start:** the user (PF) operates ENG MODE and the masters. The PM only monitors the automatic start, makes any relevant calls and goes on with its flow.
4. **FMA call (PF):** after setting FLX/TOGA the PF announces the FMA ("MAN FLEX/TOGA, SRS, RUNWAY, autothrust blue"), always in English (button "FMA call (MAN FLEX/TOGA)" or voice); only after it the PM says "thrust set". FLEX or TOGA follows the thrust lever detent. Skipped from 80 kt.
3. **Testing:** the user has the Fenix V3 in MSFS 2024. Phase 0 is done live, and the user will send screenshots of the Fenix EFB checklists.

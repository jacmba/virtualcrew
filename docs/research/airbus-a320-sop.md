# Airbus A320 family SOP: research for the Virtual Crew Airbus crew (Fenix A320)

Status: research notes, compiled from secondary sources. Airbus FCOM PRO-NOR-SOP and FCTM are proprietary and were NOT available online; no official text was read. Everything below is reconstructed from airline-style training decks, simulator guides and forum posts. Items are marked **[HIGH]** (several sources agree), **[MED]** (one decent source or common practice), **[LOW/UNSURE]** (needs verification, ideally against a real operator FCOM or a pilot friend).

Key design takeaway: Airbus SOP differs from Boeing in that (a) flows are done by memory ("flows") and checklists are read afterwards, (b) the "Before Start" and "Before Takeoff" checklists are split in two at "the line", (c) engine start is automatic (FADEC), (d) the PF does the flight control check while the PM watches the ECAM F/CTL page, (e) many callouts are made by the aircraft itself (RA callouts, "MINIMUM", "RETARD").

---

## Sources (all secondary)

- Normal-procedures deck (CM1/CM2 split, slides 10 to 40): https://es.slideshare.net/slideshow/a320-normal-procedures/259620142
- A320 checklist / callouts / flight control check wording (OCR of an operator QRH-style handbook, partly garbled): https://www.slideshare.net/slideshow/a320-simulator-training-procedure-notes-for/269696892
- SimTuts Fenix A320 normal checklist (single-pilot wording, uses its own wording, follows Airbus SOP): https://simtuts.com/guides/fenix-a320-normal-checklist
- SOP flows site (simulator only), with departure and arrival briefing items: https://nukethefox.github.io/MY_SOP_FLOWS_CHECKLIST/A320_index.html (pages A320_dept_brief, A320_arr_brief, A320_eng_start, A320_preliminary, A320_landing)
- FlyByWire A32NX docs (engine start, flight control check): https://docs.flybywiresim.com/pilots-corner/a32nx/a32nx-beginner-guide/engine-start-taxi/
- FBW pre-flight gist: https://gist.github.com/ricbermo/076d014d478a1df31d2da35b3b2309d9
- AAIB A319 G-EZEW report (PM "positive climb", PF "gear up"): https://assets.publishing.service.gov.uk/media/59afe4d540f0b6173e8d2d6f/Airbus_A319-111_G-EZEW_09-17.pdf
- easyJet-style callouts thread (could not be fetched, 403; only the search snippet was read): https://www.pprune.org/tech-log/printthread-624668-easyjet-callouts.html
- Airbus Safety First (briefing, S/F/GD speeds, parking): https://safetyfirst.airbus.com/safe-aircraft-parking/amp , https://safetyfirst.airbus.com/a-focus-on-the-landing-flare/amp
- A321 differences: https://flightsimlabs.com/wp-content/uploads/2024/11/A321X-Key-Differences.pdf , https://www.pprune.org/archive/index.php/t-619760.html
- Fenix EFB checklist copy (user-made, unverified, could not be read): https://flightsim.to/addon/42218/fenix-airbus-a320-checklist-from-the-efb
- Scribd/Würzburg (login-walled, not read): checklist_prof.pdf, "Airbus Callouts", "A320 Normal Procedures". Worth getting by hand if the user has access.

---

## 1. Phases and PF/PM split

Terminology: Airbus uses CM1 (captain seat) and CM2 (FO seat) for ground phases and PF/PM in flight. Sitting in either seat, the pilot at CM1 normally does the PF work on the ground in line with the airline; the roles swap of who is PF per sector. For Virtual Crew: user is PF; the virtual crew is PM (or CM2/CM1 depending on seat). Ground-phase duties are seat-based, not PF/PM-based, which is a decision point (see section 9).

Overall Airbus flow concept: a "flow" is memory work along a panel scan; a "checklist" is read afterwards to verify the critical items (**[HIGH]**).

| Phase | Who does what (typical, **[MED]** unless noted) |
|---|---|
| Safety/exterior inspection and preliminary cockpit preparation | CM1 (captain) does the preliminary cockpit prep: bats, ext power, ADIRS to NAV, APU fire test, ECAM recall, accumulator, brake check, emergency equipment. CM2 does the exterior walkaround, then the overhead flow. |
| Cockpit preparation | CM1: overhead, then MCDU, then glareshield (per FCOM split in many airlines). CM2: the other half (overhead/pedestal); flight plan load, performance data, load sheet. Both do "scan" of the panel. In single-pilot sim terms the SimTuts order is: overhead, then MCDU, then glareshield, then briefings. Details: batteries over 25.5 V, ADIRS 1/3/2 aligned, EFB or load sheet, fuel check, FMGS INIT A, F-PLN, RAD NAV, INIT B, PERF TO, baro QNH, FDs on, initial altitude. |
| Departure briefing (at gate, before engine start) | PF gives it (the "takeoff briefing" is TEM style: threats, mitigations, deviations from normal). See section 4. |
| Before start | "Before Start Checklist" called by CM1 ("Before Start Checklist"). CM2 reads "down to the line", then after clearance "below the line". |
| At push and start clearance | Windows/doors checked closed (both), slides armed (CM2), beacon ON, thrust levers idle, accumulator check, parking brake as required, cabin PA, ground crew contact, transponder as required. |
| Engine start | See section 6. Automatic start. PM (CM2 or the non-handling pilot) operates the master switches and monitors on many airlines; some airlines the PF does it. **[UNSURE]**: see section 6. |
| After start | PF announces/does flow, silent flow on many airlines: ENG MODE NORM, APU BLEED OFF, anti-ice as required, APU master OFF (if not needed), ground spoilers ARM, rudder trim zero, flaps set, pitch trim set, ECAM STATUS. Then "After Start Checklist". |
| Taxi | Taxi lights ON, flight control check (PF performs, PM checks on ECAM F/CTL), brake check, autobrake MAX, T.O CONFIG test, ATC/TCAS/radar. Left/right clear calls. |
| Before takeoff | Down to the line while taxiing; below the line at lineup. |
| Takeoff | See callouts. |
| After takeoff / climb | Gear up, thrust to CL at thrust reduction altitude, flaps/slats retraction at F/S, spoilers disarm, lights, packs ON, after takeoff checklist, 10,000 ft checks, set STD at transition altitude. |
| Cruise | Monitor, ECAM memo scan, fuel checks. |
| Descent preparation | Weather, landing performance, approach set up in F-PLN/PERF APPR, arrival briefing, approach checklist at TOD (many airlines). |
| Approach | Flaps selection by speed (S, F), gear, landing checklist. |
| Landing | See callouts. |
| Go-around | See callouts. |
| After landing | Silent, flows only (**[HIGH]**: not challenge-response): spoilers disarm, flaps 0, lights, radar/PWS off, ENG MODE NORM, TCAS STBY, APU start. |
| Parking | Park brake ON, engines off, beacon OFF (after engines wind down), fuel pumps off, seat belts off, "Parking Checklist". |
| Securing | "Securing the aircraft": read-and-do. |

---

## 2. Normal checklists

### Versions

- The old (pre-2020 style) Airbus checklist and the newer one differ in wording and in items; newer versions add items such as "ECAM MEMO ... TO NO BLUE". Official Airbus checklist items are in FCOM PRO-NOR-SOP-26 (or the airline QRH). **[LOW/UNSURE]** on exact current revisions; I could not find a dated Airbus publication on the 'golden rules'-style checklist.
- Format: item in capitals, response after dots. "(BOTH)" means both pilots respond; otherwise the pilot who is not reading (the one who owns the item) responds. Variable responses are underlined blanks: fuel quantity, baro ref, speeds, flap setting, etc.
- Airline versions differ: several split the "Cockpit prep" into a flow with no checklist, and the "After start" checklist is shortened.
- Fenix ships an in-EFB interactive checklist; its exact wording was not found online (community copy exists on flightsim.to but could not be read). The Fenix EFB "Normal checklist" has been reported by users as incomplete, and many procedures are incomplete or missing (**[MED]**, from the community mod description). Recommendation: do not depend on the EFB wording; implement the Airbus wording below and map it to Fenix state variables.

### Checklist wording (reconstructed from an operator handbook OCR, **[MED]**; garbled OCR in places)

**Cockpit preparation** (many airlines: flow only, "Cockpit Prep Complete")
- No standard challenge-response checklist; the item is called "COCKPIT PREP ... COMPLETED (BOTH)" in the Before Start checklist.

**Before start** (read by the PM, "down to the line" before pushback clearance; "below the line" after clearance)

Above the line (as transcribed):
- MOBILE PHONES / PED ... OFF (BOTH)
- COCKPIT PREP ... COMPLETED (BOTH)
- GEAR PINS and COVERS ... REMOVED
- SIGNS ... ON/AUTO
- ADIRS ... NAV
- FUEL QUANTITY ... ____ KG (variable)
- TO DATA ... SET
- BARO REF ... ____ SET (BOTH) (variable)

Below the line:
- WINDOWS/DOORS/SLIDES ... CLOSED (BOTH) (slides ARMED)
- BEACON ... ON
- THR LEVERS ... IDLE
- PARKING BRAKE ... AS REQD

(The transcription shows the above as one list; the line position is as per the slide deck: "down to the line" covers items up to baro ref, "below the line" the rest. **[MED]**)

**After start**
- ANTI ICE ... AS RQRD
- ECAM STATUS ... CHECKED
- PITCH TRIM ... XX.X% (variable) SET
- RUDDER TRIM ... ZERO

(Older versions also included ENG MODE SEL / APU BLEED / GND SPLRS / FLAPS; in newer versions these are flow-only. **[LOW]**)

**Before takeoff** (down to the line during taxi; below the line at lineup)

Above the line:
- FLIGHT CONTROLS ... CHECKED (BOTH)
- FLT INST ... CHECKED (BOTH)
- BRIEFING ... CONFIRMED
- FLAP SETTING ... CONF ____ (BOTH) (variable)
- V1, VR, V2 / FLX TEMP ... ____ (BOTH) (variable)  [also written "T.O SPEEDS & THRUST ... (BOTH) CONFIRMED" in some versions]
- ATC ... SET
- ECAM MEMO ... TO NO BLUE
- (AUTO BRK ... MAX; CABIN READY ... ( ) in some versions)

Below the line:
- CABIN CREW ... ADVISED
- TAKEOFF RWY ... ____ CONFIRM (BOTH) (variable)
- SPLRS ... ARM
- FLAPS ... TO / CONF ____
- TO CONFIG ... NORM
- TCAS ... TA or TA/RA
- ENG MODE SEL ... AS RQRD
- PACKS ... AS RQRD

(Item distribution between above/below the line varies by airline and revision. Treat as **[MED]**. The wording "TCAS ... TA/RA", "CABIN CREW ... ADVISED", "PACKS ... AS RQRD" is well attested.)

**After takeoff / climb**
- LDG GEAR ... UP
- FLAPS ... RETRACTED
- PACKS ... ON
- BARO REF ... ____ SET (BOTH) (variable; done at transition altitude)

**Approach**
- BRIEFING ... CONFIRMED
- ECAM STATUS ... CHECKED
- SEAT BELTS ... ON
- BARO REF ... ____ SET (BOTH) (variable)
- MINIMUM ... ____ SET (BOTH) (variable)
- ENG MODE SEL ... AS RQRD

**Landing**
- CABIN CREW ... ADVISED
- A/THR ... SPEED / OFF
- AUTOBRAKE ... AS RQRD (variable: LO/MED/MAX/OFF)
- ECAM MEMO ... LDG NO BLUE
- (LDG GEAR ... DN; SIGNS ... ON; SPLRS ... ARM; FLAPS ... SET: older versions)

**After landing**: usually no challenge-response checklist (flow only). Items: FLAPS RETRACTED, SPOILERS DISARMED, RADAR OFF/STBY, PREDICTIVE WINDSHEAR SYSTEM OFF, APU AS RQRD (older checklist version). **[MED]**

**Parking**
- APU BLEED ... ON
- ENGINES ... OFF
- SEAT BELTS ... OFF
- EXT LT ... AS RQRD
- FUEL PUMPS ... OFF
- PARK BRK and CHOCKS ... AS RQRD

(Older versions: "consider HEAVY RAIN" note. Beacon OFF is a flow item after engine shutdown.)

**Securing the aircraft**
- ADIRS ... OFF
- OXYGEN ... OFF
- APU BLEED ... OFF
- EMER EXIT LT ... OFF
- SIGNS ... OFF
- APU and BAT ... OFF
- ATC MODE ... AUTO (F.O.)   [seen in one operator's version only, **[LOW]**]

Who responds: in the operator handbook, "(BOTH)" items need both pilots; everything else the non-reading pilot confirms. Standard calls around checklists: "CHECKED", "HOLD CHECKLIST AT ___", "RESUME CHECKLIST AT ___", "___ CHECKLIST COMPLETE", "DOWN TO THE LINE", "BELOW THE LINE".

### Variable responses to implement
- FUEL QUANTITY (read value from aircraft)
- BARO REF ... (QNH/STD value, BOTH)
- MINIMUM ... (value, BOTH)
- FLAP SETTING ... CONF 1+F / 2 / 3 (BOTH)
- V1/VR/V2 and FLX TEMP (BOTH)
- TAKEOFF RWY ... (runway designator, BOTH)
- PITCH TRIM ... (value)
- AUTOBRAKE ... (LO/MED/MAX)
- A/THR ... SPEED or OFF
- ANTI ICE, PACKS, ENG MODE SEL ... AS RQRD

---

## 3. Standard callouts

Sources are in agreement on most takeoff/landing calls (**[HIGH]** where marked). FMA announcements are the PM's (for takeoff) or the PF's (in other phases, with the PM replying "CHECKED"), per operator **[MED]**.

### Checklist/FCU

- Setting an FCU value: PF "SET" (knob turned), PM answers per SOP. "MANAGE" for managed (push), "PULL" for selected (pull), "ARM" for armed modes. **[MED]**
- "ONE THOUSAND TO GO" (1000 ft before the cleared altitude). **[MED]**
- Set standard: PF "SET STANDARD"; PM "STANDARD SET, CROSSCHECKED, PASSING FL__"; PF "CHECKED". **[MED]**
- Autopilot/FD/A-THR: "AP 1 ON", "A/THR OFF" etc.
- Control transfer: "YOU HAVE CONTROL" / "I HAVE CONTROL". **[HIGH]**

### Taxi

- CM1 "LEFT SIDE CLEAR"; CM2 "RIGHT SIDE CLEAR" (before taxi, the engine start areas, and when needed: "CLEAR LEFT/RIGHT"). **[HIGH]**
- Brake check: PF "BRAKE CHECK"; PM "PRESSURE ZERO". **[MED]**
- Flight control check: see section 5.

### Takeoff (PF/PM), **[HIGH]** for sequence

| Trigger | Caller | Wording |
|---|---|---|
| Thrust levers set | PF | "TAKEOFF" (PF announces); PM: "THRUST SET" at about 80 kt after checking N1 (some airlines: "THRUST SET" PM at 80 kt, "CHECKED" PF) |
| Initial FMA | PM | e.g. "MAN FLEX 58, SRS, RUNWAY, A/THR blue" / "MAN TOGA SRS RWY". PF "CHECKED". **[MED]**; exact form airline-specific (easyJet-style: "TAKEOFF TOGA / MAN FLEX __ SRS RWY AUTOTHRUST BLUE THRUST SET") |
| 100 kt | PM | "ONE HUNDRED KNOTS"; PF "CHECKED" |
| V1 | PM | "V1" (callout at V1; some operators have PM call "V1" about 5 kt before, ignore) |
| VR | PM | "ROTATE" |
| Positive climb (rate and altitude increasing) | PM | "POSITIVE CLIMB"; PF "GEAR UP" (AAIB report confirms) |
| Gear retracted | PM | "GEAR UP" confirmation is sometimes the PM; in a few airlines PF orders "GEAR UP" and PM selects |
| Thrust reduction altitude | PF | "THRUST LEVERS CLIMB" or PM calls "LVR CLB" flashing message |
| Acceleration altitude | PM | FMA changes: "CLIMB" / "OP CLB"/"NAV" |
| F speed | PF | "FLAPS ONE"; PM selects and confirms "FLAPS ONE" |
| S speed | PF | "FLAPS ZERO" (after 'spoilers disarm' checks); PM "FLAPS ZERO" |
| AP engagement | PF | "AUTOPILOT ONE" (if PF requests), PM engages unless the PF does it |

### Climb and descent

- 10,000 ft: "TEN THOUSAND FEET CHECKS" (lights, belts, EFIS). **[MED]**
- Transition altitude: "STANDARD SET, PASSING FL ..." as above.
- Descent/approach FMA calls: PF announces changes (e.g. "ALT STAR", "GS CAPTURED", "FINAL APP"), PM "CHECKED".

### Approach and landing

| Trigger | Caller | Wording |
|---|---|---|
| Flap changes | PF orders, PM selects/checks | "FLAPS ONE/TWO/THREE/FULL" |
| Gear down | PF | "GEAR DOWN"; PM replies after checking (3 greens) |
| 1000 ft AAL (RA) | PM | "ONE THOUSAND" / stabilised check: "STABILISED" (PF: "CHECKED") **[MED]** |
| 100 ft above DH/MDA | PM | "ONE HUNDRED ABOVE" **[HIGH]** |
| Minimum | Aircraft auto call "MINIMUM" (RA-based at DH). PM (non-auto, barometric MDA) calls "MINIMUM". PF: "CONTINUE" (visual) or "GO AROUND, FLAPS" **[HIGH]** |
| Touchdown | PM | "SPOILERS" (or "NO SPOILERS"), "REVERSE GREEN" (or "NO REVERSE"), "DECEL" (or "NO DECEL") **[HIGH]** |
| 70 kt | PM (or PF in some operators) | "SEVENTY KNOTS" **[HIGH]** |

### Go-around

- PF: "GO AROUND, FLAPS" (TOGA, then retract one flap step); PM selects flaps one step, announces FMA ("MAN TOGA, SRS, GO AROUND TRACK"); positive climb: PM "POSITIVE CLIMB", PF "GEAR UP"; at go-around altitude and acceleration altitude: PF/PM cleanup per SOP. **[HIGH]**

### Deviation calls (PM to PF; the PM calls out when a parameter is exceeded)

Wording per FCOM/FCTM "flight parameter deviation" principle (**[MED]**: I did not find a source listing the exact wording; the standard Airbus list is typically):
- Speed: "SPEED" when more than 10 kt below (or above) target on approach, or approaching VLS/VMAX
- Sink rate: "SINK RATE" when descent rate above 1000 fpm below 1000 ft (not stabilised, or above 1000 fpm on the final approach)
- Bank: "BANK" when more than 7 degrees below 100 ft RA / more than 15 degrees in the approach (typical limits)
- Pitch: "PITCH" for exceedance of normal pitch limits (+10/-3 on approach etc.)
- Path/localizer: "LOCALIZER", "GLIDE", "CROSSTRACK" (airline specific)

Flag as **[LOW/UNSURE]**: thresholds quoted from memory of general Airbus practice, not from a source.

### Automatic callouts by the aircraft (virtual crew must NOT duplicate)

- Radio altimeter callouts in the A320 family (the exact set depends on the airframe and Fenix model): "TWENTY FIVE HUNDRED" (2500, optional), "ONE THOUSAND", "FIVE HUNDRED", "FOUR HUNDRED", "THREE HUNDRED", "TWO HUNDRED", "ONE HUNDRED", "FIFTY", "FORTY", "THIRTY", "TWENTY", "TEN", "MINIMUM", "RETARD" (at 20 ft, repeated), "DECISION HEIGHT"/"HUNDRED ABOVE" (the "hundred above" is an optional aural alert on some aircraft). **[MED]**: the set is configuration/airline dependent. Fenix reproduces the Airbus auto callouts; the exact set to confirm in-sim (suggest a sim test listening for them, then keep the virtual crew silent on those and only speak the non-automatic ones).
- GPWS: "SINK RATE", "PULL UP", "TERRAIN", "TOO LOW GEAR", "TOO LOW FLAPS", "GLIDESLOPE", "WINDSHEAR".
- Auto call "AUTO LAND" etc. are not part of the SOP callouts.
- The aircraft does NOT announce "V1" automatically in standard Airbus configuration (there is an auto V1 callout on some A320 with the FWC option; Fenix: unconfirmed; **[LOW]**).
- "100 ABOVE" vs "ONE HUNDRED ABOVE": airline-specific.

---

## 4. Briefings

### Departure/takeoff briefing (PF, at the gate before engine start, **[HIGH]** for timing)

TEM style. Contents (from the SOP flow source; consistent with the Airbus Safety First article):
1. FMS data crosscheck: aircraft and engine type, navdata cycle, fuel on board and extra fuel/time, takeoff weight and landing weight, takeoff performance.
2. Airport briefing: weather, NOTAMs, abnormal airport procedures, frequencies; pushback needed and direction; engine start procedure; taxi route and hotspots.
3. Takeoff: runway and intersection, dimensions, RTO stop margin, runway condition; takeoff configuration (e.g. CONF 1+F, CONF 2), FLEX/TOGA, V1/VR/V2, packs and anti-ice on/off, PM/PF roles for RTO.
4. Airborne: normal SID, initial altitude, thrust reduction/acceleration altitudes, transition altitude, engine-out SID/procedure and return, NADP (noise abatement), vicinity weather and terrain, minimum safe altitude.
5. Threats and mitigations, plus the "deviations from normal" (e.g. MEL items).

Suggested form fields: runway, intersection, SID, initial altitude, transition altitude, config (1+F/2/3), FLEX temp or TOGA, V1/VR/V2, thrust reduction/acceleration altitudes, packs state, anti-ice state, engine-out procedure (standard/specific), RTO responsibilities, NADP, MEL/threat notes, taxi route hotspots, pushback direction, start sequence.

### Arrival briefing (before TOD; "Approach" checklist item "BRIEFING ... CONFIRMED")

Items (SOP flow source):
1. MORA/MSA
2. STAR, VIA, approach type, vectors expected
3. Minimum (DA/DH or MDA)
4. Go-around procedure (missed approach, altitude)
5. Extra fuel and time (ECAM FUEL PRED), diversion
6. Approach guidance (LOC, GS etc., ILS ident and frequency)
7. Manual or automatic landing and where AP disconnects
8. Flaps setting for landing (CONF 3/FULL)
9. Stop margin / runway length and condition
10. Reverse and autobrake setting (LO/MED/MAX)
11. Planned runway exit
12. Speed restrictions on approach

Form fields: STAR, runway, approach type, ILS freq/course, minimum, MSA, go-around (altitude and routing), landing flaps, autobrake, reverse policy, exit, vapp/ wind, extra fuel, threats (terrain, weather, NOTAMs).

---

## 5. Flight control check (Airbus)

Done during taxi, before arming autobrake, after parking brake release, when taxi speed is low and area clear (can be before taxi start). **[HIGH]** for PF doing it and PM checking on ECAM F/CTL.

Sequence (handbook wording, **[MED]**):
1. PM selects F/CTL page on the lower ECAM (or already there). PF holds the sidestick.
2. Elevators: PF applies "FULL UP" then "FULL DOWN" then "NEUTRAL" (PF announces each, PM verifies ECAM movement and calls "CHECKED"/confirms).
3. Ailerons and spoilers: "FULL LEFT", "FULL RIGHT", "NEUTRAL".
4. Rudder: "RUDDER FULL LEFT", "RUDDER FULL RIGHT", "NEUTRAL" (PM follows the pedal movement with feet).
5. PM: confirms ECAM shows full range for each (spoilers extend with aileron input, elevators full range, rudder travel). After the check both announce "FLIGHT CONTROLS CHECKED" (later answered in the Before Takeoff checklist: "FLIGHT CONTROLS ... CHECKED (BOTH)").
6. Ground crew's check, if applicable: "FLIGHT CONTROLS ... CHECKED (BOTH)".

Which pilot announces differs per airline: some have PF announce, PM confirm; others the PM calls. Plan: virtual crew checks the F/CTL ECAM and listens for the user's inputs; report "checked" when full deflection has been seen for each axis. Need Fenix variables for sidestick axes/ECAM F/CTL page (unknown).

---

## 6. Engine start

Automatic start (FADEC), **[HIGH]** for aircraft behaviour:

Pre-conditions: thrust levers IDLE (checked), parking brake ON or pushback (NWS bypass pin in/out), beacon ON, area clear ("CLEAR TO START ENGINES" per ground), APU bleed ON/packs auto-off on start.

Sequence:
1. Check thrust levers idle, ENG MODE SEL to IGN/START (packs close, lower ECAM shows ENG page).
2. "ENGINE 2 START" announce (PF/PM per airline, in the handbook the PF says "CLEAR TO START ?" and PNF replies "CLEAR TO START"; then "STARTING ENG(S)"). **[MED]**
3. ENG 2 MASTER ON (A320 convention is engine 2 first on most airlines, then engine 1; some airlines start engine 1 first, e.g. the SOP flow site starts 1 then 2; the Fenix/SimTuts tutorial uses 1 then 2 while noting airlines starting 2 first; **both appear; default: 2 then 1, configurable**.)
4. Monitor: N2 rising, start valve open, oil pressure rising, at N2 16% igniter on (ignition light), at ~22% fuel flow starts, EGT and N1 rise within 15 s of fuel, at 50% N2 start valve closes and ignition goes off (50 to 56%), engine stabilises at idle.
5. Idle values (ISA sea level): N1 about 19 to 20%, N2 about 60 to 68%, EGT about 400 to 520 degrees C, fuel flow about 290 to 300 kg/h per engine. **[HIGH]**
6. Repeat for the other engine. Abort criteria: no EGT rise within 15 s (master off), hot start, etc. (FADEC auto-abort or manual master OFF).
7. When both stable: after start flow.

Callouts during start (standard): few formal ones. **[MED]**:
- PF: "CLEAR TO START ?" / PM: "CLEAR TO START" (ground contact confirmation), PM "STARTING ENGINE TWO" (announce), then "ENGINE TWO STABLE" / "ENGINE ONE STABLE", sometimes "N2 ... AVAIL". No standard "start valve open"/"ignition" calls in SOP; those are monitoring items (I could not find an official callout list for those; do not invent "start valve open" as a call).
- On pushback: ground "clear to disconnect, hand signal on the left/right" then "bypass pin sighted" (CM2 call "HAND SIGNAL / BY PASS PIN SIGHTED").
- Manual start (not normal): ENG MAN START ON, at N2 22% (min 20%) master ON, etc.: used after aborted start, dry crank, hot/high, tailwind; read-and-do. Out of scope for MVP.

After start: chrono start for engine warm-up (about 2 minutes idle before high thrust; taxi at idle counts).

---

## 7. A319 / A320 / A321 differences affecting procedures

- Procedure structure identical. Differences are numbers: VFE (A319/320: 230/215/200/185/177 for 1/1+F/2/3/FULL; A321: 235/225/215/195/190) (**[MED]**, third-party AOM table).
- S/F/green dot speeds are weight-dependent, computed by the MCDU from ZFW; A321 values higher.
- Takeoff flap: A320/A319 normally CONF 1+F or 2; A321 often CONF 2 or 3 for long sectors, CONF 1+F for light weights.
- Landing flaps: CONF 3 is common on A319/A320 (fuel saving); on A321 FULL is more common because of tailstrike geometry (tail strike pitch 11.5 degrees A320 vs 9.5 degrees A321 per a forum thread, **[LOW]**).
- Pitch for rotation: 15 degrees (12.5 degrees on engine failure) on A320 (SOP flow site); A321 slightly different (rotation rate lower, sidestick pull stops at pitch limit). **[LOW]**
- A321 has the pitch/AOA considerations for tail strike, and different gear (twin-wheel main, same), heavier brake energy.
- Fenix family: A320 (CFM and IAE engine variants), A319, A321 planned/available (**[UNSURE]**, check current product line). Engine type (CFM56 vs V2500, or neo LEAP/PW1100G) changes idle parameters and start behaviour: do not hard-code N1/N2 numbers; use "AVAIL" and stability.
- A321neo/A320neo: same SOP with "AUTOTHRUST" instead of "A/THR" wording in some airlines; the neo LEAP engines have a slightly different start timing (APU bleed use).

---

## 8. Spanish airlines

- No documented source found for Iberia, Vueling or Air Europa SOP language. From general knowledge (not sourced, **[LOW/UNSURE]**): Spanish airlines flying Airbus use English for checklists and standard callouts (Airbus SOP wording is English by design), ATC in Spanish/English, and cabin communication in Spanish. Spanish-language checklists exist only for some regional or training contexts. The Airbus SOP phraseology is language-neutral; the virtual crew should default to English callouts even if the UI/voice language is Spanish, or offer a "callouts in English" option (consistent with how the existing Boeing crew was designed).
- To verify: ask the user (who flies/knows Spanish operators) or search "Vueling A320 SOP callouts" forums.

---

## 9. Design implications for Virtual Crew (suggestions, not requirements)

1. Seat model: Airbus ground phases are CM1/CM2 seat-based (CM1 captain left seat does preliminary prep and the load sheet; CM2 does walkaround and radio). In flight, PF/PM. Since the user is always PF, map: virtual crew = PM in flight, and in ground phases = the other seat.
2. Checklist split: before start (two parts: down to the line, below the line) and before takeoff (two parts) need two triggers each; PRIMARY button advances: "down to the line", then "below the line". After landing is a silent flow (no checklist), parking and securing exist.
3. Auto callouts: RA, MINIMUM, RETARD, GPWS are aircraft-made; the virtual crew must be silent and only add: "ONE HUNDRED ABOVE" (if not automatic in Fenix; verify), 100 knots, V1/ROTATE (verify whether Fenix auto-calls "V1"; the A320 has no automatic V1 call by default), POSITIVE CLIMB, SPOILERS/REVERSE GREEN/DECEL/70 KNOTS, FMA callouts and deviation calls.
4. Engine start: automatic; virtual crew should announce and then verify N2/EGT/AVAIL stable via SimVars, not a panel-driven sequence. Order 2 then 1 as default.
5. Data to read from Fenix (needs checking with the Fenix SDK/L:vars): FMA modes, ECAM memo (T.O no blue, LDG no blue), F/CTL page positions, accumulator pressure, brake pressure, flap lever, spoilers armed, autobrake, TCAS mode, ENG MODE sel, APU avail/bleed.
6. Fenix specifics: EFB shows ground services (GPU, chocks, doors, pushback) and the Fenix EFB checklist is not fully documented; the SimTuts guide shows the EFB steps (ground services, mass and balance, landing performance) which the crew could prompt for. Fenix also has a built-in "pushback" in the EFB.

## 10. Open questions / to verify

- Exact current Airbus normal checklist wording (post-2020) and the above/below-the-line split. Need the actual airline QRH or the Fenix EFB screenshot. Suggest the user opens the Fenix EFB checklist and shares screenshots; that gives the ground truth for what the sim ships.
- Whether Fenix produces the auto callouts "V1", "HUNDRED ABOVE", and which RA calls (2500/1000/etc.) it plays.
- Engine start order the PM/PF operate (who touches the master).
- Deviation callout thresholds (SPEED/SINK RATE/BANK/PITCH) as per Airbus FCTM: obtain from FCTM or training material.
- Single vs multiple "Cabin report" interactions: "CABIN READY" is an item in some checklists (via interphone or "cabin secure" PA); the Boeing crew handles this in its own way.

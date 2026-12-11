# A320 Normal Procedures: notes from the user's reference PDF (internal design notes, not for publication)

Source text: Drive file 10Z3qtRht6bGkRZALhF1vWrkkTjTxgEvv, read through the Drive connector's text extraction (saved locally in the session scratchpad only). The extraction flattens the two-column PF/PM tables, so column attribution (PF vs PM) was reconstructed from item order and from the callout wording; items where the column is not certain are marked (?). Flow-pattern pages (panel diagrams) and the Normal Checklist cards are images/not in the extracted text (see section 3).

## 1. Document identity

"A320 NORMAL PROCEDURES", last updated 07 Jan 2025, TheAirlinePilots.com, 44 pages. It is the author's personal training notes based on Airbus FCOM PRO-NOR-SOP / FCTM with an airline flavour (references to company bulletins, PIA OM, GACA, MSN-specific Collins WXR-1200 notes). Its own disclaimer says it does not replace a company SOP. So: a good SOP skeleton, but airline-specific details (e.g. NADP1, TCAS ALL cruise, "Line Captain to land if ...") are not universal Airbus.

Order of sections in the PDF: Safety exterior inspection, Preliminary cockpit prep, Exterior walkaround, Before boarding clearance, Cockpit prep, Departure briefing, Emergency briefing, Rejected takeoff, Before push & start clearance, At push & start clearance, Engine start manual, Engine start automatic, After start, Taxi, Departure change, Before takeoff, Takeoff, After takeoff, Low-vis takeoff & turbulence, Climb, Top of climb, Cruise, Descent preparation, Arrival briefing, Descent, Approach, Types of approach, Standard ILS, Autoland warning, Go-around, RNAV (GNSS) FINAL APP, RNAV FPA, RNP APCH, VOR, Circling, Visual, Landing, After landing, Parking, Securing, Post-flight exterior inspection.

## 2. Phases

Seat labels: the document uses CM1/CM2 for ground phases that are seat based (preliminary prep, securing) and PF/PM columns for everything else. In the PF/PM tables below "PF" = left column, "PM" = right column. The document does not give a ground-phase "who" beyond these headers; in "Before push" and "At push" the headers are PF and PM.

### 2.1 Safety exterior inspection (CM2)
| Who | Action |
|---|---|
| CM2 | Wheel chocks (check), landing gear doors (check), APU area (check) |

### 2.2 Preliminary cockpit preparation (overview mnemonic and expanded)
Overview: 1 Aircraft setup (WX radar, engines, landing gear, wipers); 2 Elec power (battery check and external power); 3 APU (RMP setting, fire test, start) by CM2; 4 ADIRS alignment; L Lights (CM1+CM2); E EFB (CM1+CM2); A Acceptance (recall warnings and acceptance, CM1; tech log, MEL/CDL, QRH A/C config summary, OEB, CM1+CM2); P Performance (preliminary takeoff performance, CM1+CM2). Then "Before walkaround" by PM.

| Who | Action / position | Callout | Trigger / condition |
|---|---|---|---|
| (unspecified; flow) | WX radar: Radar OFF; Windshear/PWS OFF; Gain AUTO/CAL; Mode selector as required | - | Only step required in transit checks |
| | ENGINE MASTER 1 and 2 OFF; Engine mode selector NORM | - | |
| | LANDING GEAR lever DOWN | - | |
| | WIPERS both selectors OFF | - | |
| | Electrics: if aircraft not electrically supplied > 6 h: check battery voltage with BAT pb OFF. Above 25.5 V: BAT 1,2 AUTO. At or below 25.5 V: charge 20 min (BAT AUTO + EXT PWR ON, check on ELEC page that contactor closed) and re-check. If supplied < 6 h: BAT 1,2 AUTO | - | |
| | EXT PWR ON if AVAIL light on | - | |
| | RMP: power ON; NAV light OFF; SEL light OFF; FREQ tune comm frequencies | - | |
| CM2 | APU FIRE test perform (do not hold > 3 s); APU START perform (wait 3 s after master); APU BLEED ON (temperature as required) | - | Do not use APU bleed with LP/HP ground air connected. If APU to start on batteries: start within 30 min of BAT AUTO |
| | ADIRS: all IR mode selectors to NAV | - | Complete alignment: first flight of day, crew change, airport between 2N and 2S, no GPS and poor navaid cover, no GPS and flight > 3 h. Fast alignment if complete not needed and IRS/FMGC position diff >= 5 NM |
| CM1+CM2 | Lights (cockpit lights) as required | - | |
| CM1+CM2 | EFB: check version and initialise; Jeppesen FD Pro and FlySmart updated (QRH revision date); Digital Crew App: manuals, circulars, EO SID updated | - | |
| CM1 (+CM2) | Acceptance: Certificate of Airworthiness; RCL pressed 3 s to recall cleared/cancelled warnings; technical log check; MEL/CDL check and activate in performance app; QRH OEB and OPS > A/C CONFIG SUMMARY check; A/C acceptance perform | - | In icing with OAT <= +3 C check previous taxi-in time for ice-shedding |
| CM1+CM2 | Preliminary performance: obtain airfield data; compare OPT vs CONF 2 (if TFLEX diff < 3 C choose the higher flap config; short/badly paved runway higher flaps; better climb gradient lower flaps); prepare nav charts | - | |
| PM | Before walkaround (seated): ECAM ENG page check oil quantity; HYD check fluid level; DOOR check oxygen pressure | - | Oil > 9.5 qt + consumption |
| | FCTL: flap position agrees with handle; speed brake retracted and disarmed | - | |
| | Brakes: ACC pressure green; parking brake handle ON; brake pressure indicator normal; alternate brake check (first flight of day): yellow elec pump OFF, chocks ON, parking brake OFF, press pedals and check pressure on indicator (2000 to 2700 PSI full deflection), release pedals, parking brake ON | - | |
| | Standing: emergency equipment check (life jackets, smoke hoods, gloves, axe, portable extinguisher, oxygen masks with goggles, escape ropes); CB panels overhead 49 VU and rear 121-125 VU; landing gear pins onboard and stowed | - | |

### 2.3 Exterior walkaround
Complete walkaround before each flight: general condition, no structure damage, no fuel/oil/hydraulic leak, all ground access doors closed; parking brake ON to check brake wear indicators.

### 2.4 Before boarding clearance
Cabin crew briefing with the "A B C D E" mnemonic: Air travel (taxi and flight time, routing, FL, WX); Baggage (CG-related); Communication (intercom, discrete code, cockpit door); Documents (valid crew docs); Emergencies (evacuation, emergency descent). Aircraft onboard documents check (certificates list, tech status, SAFA checklist etc.) and environment (weather, cabin status).

### 2.5 Cockpit preparation
The PDF gives only notes here (the panel flow is a picture): fast IRS alignment rule (5 NM); pack flow LO if occupants < 141, HI in very hot/humid; BAT pb OFF then ON to start charging cycle, after 10 s charging current < 60 A and decreasing; centre tank < 200 kg: FUEL MODE SEL MAN and CTR TK PUMPS OFF if affected by LO PR cautions; third ACP PA knob on RECEPT, volume above medium; no ISIS bugs; clock in INT/GPS; insert weights in FMGC last; thrust reduction altitude 1000 ft AAL, acceleration altitude 3000 ft AAL; cost index per flight plan; check tropopause; do not engage A/THR on ground; note QNH on CFP. Max altimeter differences: PFD vs PFD 20 ft, PFD vs elevation 75 ft, PFD vs ISIS 100 ft. Oxygen mask test: warn ground, afterwards no REGUL LO PR on DOOR/OXY page. Check CAB PRESS LDG ELEV AUTO; STS page INOP SYS compatible with MEL; IRS vs FMS position < 5 NM on POSITION MONITOR; confirm position on ND. Park brake may be released to avoid heat on structures unless slippery.

### 2.6 Departure briefing
See section 5. Emergency briefing and rejected takeoff: section 5.3.

### 2.7 Before pushback and start clearance
| PF | PM | Callout | Notes |
|---|---|---|---|
| Seat position adjust | Seat position adjust | - | |
| Fuel: cross check on 2 screens (ECAM FOB + SD) and 2 documents (flight plan + load sheet) | same | - | Last FOB + uplift = current FOB; tolerance 400 kg (<= 6 t), 500 kg (6-12 t), 600 kg (> 12 t) |
| Load sheet: check/revise | Check/cross check | CM2 announces ZFW, ZFWCG, TOCG, TO FUEL; CM1 announces TOW from FMS; CM2 confirms vs load sheet | ZFW > estimated by 2000 kg needs new flight plan |
| FMS takeoff data: final performance recompute, revise | Final performance recompute, cross check | - | |
| EFB/MCDU green dot compare | | - | Difference indicates TOW mismatch |
| MCDU FMS PERF TO page / F-PLN page | | - | |
| External power: check AVAIL - disconnection request | | - | EXT PWR pb disconnection with pb ON can injure ground engineer |
| Air conditioning: disconnection request | | - | |

### 2.8 At pushback and start clearance
| PF | PM | Callout | Trigger |
|---|---|---|---|
| Push/start clearance from ATC and ground | | - | Confirm ground ready, communicate start sequence and ATC push clearance |
| Beacon ON | | - | |
| ATC transponder as required | | - | |
| Windows/doors check closed | Windows/doors check closed | - | Sliding window: red indicator on handle; doors and slides on lower ECAM |
| | PA announcement | "Cabin crew prepare for departure, arm the door slides and cross check" | |
| | Slides check armed | - | |
| Thrust levers idle | | - | |
| ACCU pressure indicator check | | - | |
| Pushback required: NWS STRG DISC memo displayed | | - | If memo not displayed but bypass pin in towing position: do not start engines during pushback |
| Before Start checklist | | - | See section 3 (items not in extracted text) |
| Parking brake OFF | | - | When asked by ground crew |
| Announce OFF-blocks time; note time; clock start | | - | |
| Pushback completed: parking brake ON, brake pressure check, tow bar disconnect | | - | |
| Pushback not required: parking brake ON, brake pressure check, Before Start checklist | | - | |

Memo check before push: PARK BRK, NW STRG DISC, TCAS (as required), APU (reminder to disconnect GPU and AC van).

### 2.9 Engine start - automatic (normal)
| PF | PM | Callout | Trigger |
|---|---|---|---|
| Thrust levers idle | | - | Engines start regardless of lever position |
| Engine mode selector IGN/START | | - | |
| | | Announce: "Engine 2 Start" | Engine 2 usually first (yellow hyd pressurises park brake) |
| Engine 2 master switch ON | | - | ON when all amber crosses and messages gone from engine parameters and bleed pressure available |
| Monitor sequence (see below) | Monitor | - | |

Who operates ENG MODE and masters: the document's table has "Engine Mode Selector" and "Master Switch" in the PF/PM header layout but the extraction does not preserve the column; the table reads as PF operating (our design decision: PF user operates, PM monitors, consistent with the document's header "PF PM" and "Monitor" in the right-hand column).
Sequence of events to monitor: N2 increases, start valve in line, bleed pressure green, oil pressure rises; N2 16% ignitor A or B indication; N2 22% FF increases (around 200 kg/h); EGT and N1 increase within 15 s max after fuel ON; N2 50% start valve closure starts, igniter indication off. Idle approximately (ISA SL): N1 20%, N2 60%, EGT 400 C, FF 300 kg/h. Grey background on N2 disappears when stable. Engine 1 start: same as engine 2. Pack valves both reopen with 30 s delay after second engine N2 > 50%.
Notes: manual start (CM2 reads and CM1 acts) recommended after start abort (stall, EGT over limit, low start air pressure), when expecting abort (hot and high degraded bleed, high residual EGT, marginal ext pneumatic, intermittent ENG IGN FAULT first start), or dry crank. In case of electrical failure during start (loss of ECAM DUs) abort and 30 s dry crank. Fuel leak from drain mast: idle 5 min. PTU FAULT if last engine started within 40 s after cargo doors operation (reset by yellow ELEC pump ON then OFF).

### 2.10 Engine start - manual (read and do supplementary procedure)
Before start: packs both OFF; APU and ENG bleeds all OFF; X BLEED OPEN. ENG 2: ENG MAN START pb ON; at N2 22% (or max motoring, min 20%) ENG MASTER ON; EGT check increasing within 15 s; N2 50% check start valve closure (50-56%); ENG MAN START pb OFF. After ENG 2: EXT POWER deselect to AVAIL and disconnect; ext pneumatic remove; packs both ON; ENG BLEED 2 ON. ENG 1: area clear; ENG 2 thrust adjust (30 psi); ENG 1 start (normal auto). After: thrust idle; X BLEED AUTO; ENG BLEED 1 ON.

### 2.11 After start
| PF | PM | Callout |
|---|---|---|
| | Engine mode selector NORMAL | - |
| | APU bleed OFF | - |
| | Engine anti-ice as required (ON in icing: OAT/TAT < 10 C with visible moisture; ice-shedding if OAT <= +3 C) | - |
| | Wing anti-ice as required (not with APU bleed) | - |
| | APU master switch OFF (if not required) | - |
| | Ground spoilers ARM | - |
| | Rudder trim neutral | - |
| | Flaps takeoff position (icing with rain/slush/snow: keep flaps retracted until takeoff point) | - |
| | Pitch trim handwheel set | - |
| | Status reminder check not displayed (else check ECAM status) | - |
| | N/W STEER DISC memo check not displayed | - |
| Ground crew announces | | "Clear to disconnect"; "Hand signal on the left/right" |
| CM1/CM2 call | | "HAND SIGNAL RECEIVED AND BYPASS PIN SIGHTED"; then CM1 asks "AFTER START CHECKLIST" |

Note: the flow-pattern picture is not in the text; the PM column attribution of the flow items is (?), the document header is "PF PM" and the items appear in the PM-flow order typical for Airbus. Engine warm-up: at least 2 min at or near idle before high power (taxi time counts).

### 2.12 Taxi
| PF | PM | Callout | Trigger |
|---|---|---|---|
| Flight controls check (before or during taxi) | Check flight controls | (no wording given) | |
| Obtain taxi clearance | | - | |
| | Taxi / turn-off light ON | - | PF may request PM to set exterior lights |
| | | PF "Clear left side"; PM "Clear right side" | Area clearance before moving |
| Parking brake OFF | Brake pressure zero | - | |
| Brake pedals press, call | | PF "BRAKE CHECK"; PM "PRESSURE ZERO" | Slight residual pressure possible; triple gauge no pressure |
| ATC clearance confirm | | - | |
| FMS F-PLN (SID, TRANS), initial climb speed and speed limit, FCU cleared HDG preset, altitude | | - | |
| FD both ON; PFD/ND check (airspeeds, altitude, heading, FMA, SID) | | - | |
| Departure briefing confirm | | - | |
| "SIMETIO D" mnemonic area: Auto brakes AUTO BRK MAX ON; ATC code/mode confirm/set; engine mode selector as required (IGN in heavy rain, standing water, severe turbulence expected); weather radar ON/ALL; predictive windshear AUTO/ON; terrain on ND as required (radar on PF side, terrain on PM side) | | - | |
| Final check: TO config test; TO memo check no blue; "CABIN SECURED FOR TAKEOFF" report receive | | - | |
| Taxi checklist | | - | |
Taxi speeds: 20 kt straight, < 10 kt for turns 90 degrees or more; accelerate to 30 kt then one smooth brake application to 10 kt.

### 2.13 Departure change (by ATC or weather)
| PF | PM |
|---|---|
| Final T/O performance recompute | recompute |
| FMS takeoff data cross check | FMS revise |
| EFB/MCDU green dot compare | |
| Flap lever as appropriate | |
| F-PLN SID, TRANS check; initial climb speed check; speed limit check | |
| Re-briefing complete; Departure Change checklist | |

### 2.14 Before takeoff
| PF | PM | Notes |
|---|---|---|
| | Brake fans check | If arc above brake temp on WHEEL page set fans ON; fans OFF if temp with fans < 150 C else delay; fans not used for takeoff; fans-off limit for takeoff 300 C |
| Lineup clearance obtain | | |
| TCAS TA or TA/RA | | |
| Takeoff runway confirm | | |
| Approach path clear of traffic (visually and TCAS) | | |
| Exterior lights: strobe ON | | PF can ask PM to set |
| Packs as required | | Consider packs OFF or APU bleed ON if wing A/I OFF |
| Sliding table stowed | | |
| Cabin crew advise | | PA: "Cabin Crew Take Your Stations for Takeoff" |
| Checklist | | |

### 2.15 Takeoff
| PF | PM | Callout | Trigger / condition |
|---|---|---|---|
| Takeoff clearance; weather and terrain around departure path obtain | | - | |
| Fuel check before takeoff | | - | |
| Exterior lights NOSE, TURN OFF and LAND ON | | - | |
| Thrust setting | | PF announces "TAKEOFF" | |
| Standard (crosswind < 20 kt, no tailwind): thrust N1 50% (1.05 EPR); release brakes; thrust FLX/TOGA; sidestick 1/2 forward up to 80 kt, neutral by 100 kt; chrono start | | | Captain's hand on thrust levers until V1; rolling takeoff also permitted |
| Crosswind > 20 kt or tailwind: N1 50%; release brakes; thrust N1 70% then FLX/TOGA (rapidly to 70% then progressively to takeoff thrust by 40 kt GS); sidestick full forward up to 80 kt, neutral by 100 | | | |
| PFD/ND | | PM announces FMA; monitors FMA and FMS position on ND | FMA: MAN TOGA (FLX), SRS, RWY / blank, A/THR (blue) |
| | Below 80 kt: check takeoff N1 (EPR) | "THRUST SET" | |
| | 100 kt cross check | "1 HUNDRED KNOTS" (document spelling "1 HUNDRED KNOTS") | |
| | V1 and VR | "V1" and "ROTATE" | |
| Positive climb: order "L/G UP" | | PM announces "POSITIVE CLIMB" | |
| Thrust reduction altitude: thrust levers CL | Packs ON (if applicable) | - | NADP1: thrust reduction at 800 ft min, acceleration at 3000 ft; Pack 2 ON 10 s after Pack 1 |
| Acceleration altitude: check target speed, monitor FMA | | - | |
| F speed: order "Flaps 1" | Flaps 1 select | "FLAPS 1" (order) | In CONF 1+F no F speed |
| S speed: order "Flaps 0" | Flaps 0 select; spoilers disarm; ext lights set (nose and turnoff OFF, others as required) | "FLAPS 0" (order) | |
Notes: Captain takes takeoff in contaminated runway, crosswind > 15 kt, RVR/V < 800 m or TOGW > 90% of max TOGW. Above 80 kt EGT over limit does not trigger ECAM; do not reject above 100 kt; ECAM actions after liftoff, at least 400 ft AGL. Min visibility 125 m.

### 2.16 After takeoff
No checklist ("just glance at the memo page"). PF/PM: TCAS TA/RA; engine mode as required; APU bleed and master switch as required; engine anti-ice as required (ON when icing exists or anticipated, except climb/cruise when SAT < -40 C); wing anti-ice as required.

### 2.17 Low-visibility takeoff and turbulence (supplement)
Low vis: LVP in force if RVR/VIS < 400 m; takeoff alternate required if vis below landing minima; no contaminated takeoff if RVR < 200 m; A/THR and autobrake serviceable if RVR < 200 m; max taxi speed 10 kt; checklist actions only stationary with parking brake ON; double check runway direction after lineup; if visual references lost below 100 kt takeoff may be rejected (keep landing lights on after stopping); above 100 kt continue. Turbulence: wait target speed +20 kt (limited VFE-5) before retracting flaps; moderate: AP and A/THR ON managed; severe: AP ON, thrust to turbulence N1, A/THR OFF (A/THR recommended on approach for GS mini); CONF FULL better handling, CONF 3 more energy less drag.

### 2.18 Climb
| PF | PM | Callout | Trigger |
|---|---|---|---|
| MCDU PERF CLB, F-PLN | | - | |
| Set standard | | PF "SET STANDARD"; PM "STANDARD SET, CROSS CHECKED, PASSING FL__"; PF "CHECKED" | Transition altitude |
| | | PF "TEN THOUSAND FEET CHECKS"; PM "TEN THOUSAND FEET" | 10,000 ft |
| EFIS CSTR/ARPT; landing lights retract | Seat belts as required; EFIS ARPT; ECAM memo / pressurisation review; clear manually tuned VORs; SEC F-PLN copy active; OPT/MAX ALT check | - | |
| Tilt/terrain | WX radar adjust tilt; terrain OFF and WX radar on ND | - | |
| 20,000 ft (or at 10,000 ft or highest MSA whichever later) | WX radar adjust gain | - | |
| Speeds: ECON managed; best L/D green dot; best ROC; turbulence: 250 up to FL200, 275/.76 above | | | |

### 2.19 Top of climb
PF: rate of climb adjust (reduce ROC to <= 1500 fpm in last 1000 ft when aware of nearby traffic; 500 to 1000 fpm in RVSM when approaching level). PM: TOC fuel/time note. RVSM mnemonic "ADR, DMC, PFD dual; FCU, AP, FWC, transponder single".

### 2.20 Cruise ("ABCDEFGHI" scan)
A altimeter: note hourly readings (RVSM). B boundaries: FIR entry/exit time. C collision avoidance: TCAS set to ALL. D documentation: flight plan, logbook, debrief complete. E ECAM memo and SD pages review; enroute alternates/ETP. F fuel score every 30 min. G gain and tilt WX radar check. H high altitude winds: wind data entries check (diff 30 deg/30 kt, 5 C). I inflight performance: UP: step flight level; DOWN (FMGS failure): green dot speed, single engine ceiling, waypoint track and distance, NAV accuracy. Cruise briefing (PF): engine failure drift-down, pressurisation failure, operational threats, special procedures. Green dot manual: (2 x tons) + 85 below FL200, +1 per 1000 ft above.

### 2.21 Descent preparation
| PF | PM |
|---|---|
| Weather and landing info check (obtain about 15 min before TOD); ECAM status check | |
| Nav charts prepare; landing conditions confirm | |
| Landing performance compute and cross check | |
| Autobrake as required (LO long runways, MED short/contaminated) | |
| GPWS LDG FLAP 3 as required | |
| Preparation: F-PLN A (DES winds, arrival), RAD NAV, PROG (BRG/DIST to RWY), PERF: CRUISE (cabin descent rate), DES (Mach/speed), APPR (QNH, temperature, destination wind, minimum, landing CONF), GO-AROUND (thrust reduction, acceleration altitude); fuel prediction; SEC F-PLN (alternate runway etc.); landing elevation mode and value | |
| Arrival briefing | |
| Descent clearance obtain from ATC; cleared altitude set on FCU | |
| TCAS set to BELOW | (just before TOD cycle seat belt sign twice to cue cabin crew) |

### 2.22 Descent
| PF | PM | Callout | Trigger |
|---|---|---|---|
| MCDU PROG/PERF DES, F-PLN; speeds managed else 0.78/300 to FL100, 250 below | | | ROD: reduce to <= 1000 fpm approaching level; 500 fpm for changes <= 1000 ft; max 2000 fpm below 5000 ft AGL and 1000 fpm below 2000 ft AGL |
| 20,000 ft: WX radar gain adjust | | | |
| Tilt adjust; terrain ON ND (at 10,000 ft or MSA whichever higher; not if NAV ACCURACY LOW) | | | |
| 10,000 ft: | | PF "TEN THOUSAND FEET CHECKS"; PM "TEN THOUSAND FEET" | |
| EFIS CSTR; LS as required; NAV accuracy check; landing lights set; seat belts ON | EFIS CSTR; LS as required; RAD NAV selected/identified; ENG MODE as required | | |
| Transition level: set QNH | | (QNH callout pattern as for STD) | Approaching TL and cleared for an altitude |
Checklist: "Descent/Approach checklist" is referenced as "Checklist" but items not in the text.

### 2.23 Approach (general) and approach types
Four "think" items: speed control (green dot), arming approach (APPR pb), configuration points, go-around altitude on FCU.
- Decelerated approach: 1000 ft in landing configuration at VAPP; typically CONF 1 and S speed at FAF; recommended for ILS and FINAL APP.
- Early stabilised: landing configuration at VAPP at FAF; recommended for non-precision (LOC FPA, NAV FPA, TRK FPA); insert VAPP as speed constraint at FAF.
- Discontinued approach: at or above FCU altitude either go around or: announce "CANCEL APPROACH", disarm APPR/LOC pb, select NAV/HDG, VS/level off, select speed. Below FCU altitude: go around.

### 2.24 Standard ILS approach
| PF | PM | Callout | Trigger |
|---|---|---|---|
| F-PLN sequencing adjust; approach phase activate or set green dot speed; NAV accuracy check | | | |
| Intercept heading; APPR press; AP engage both | | | |
| | Cabin crew advise | PA "Cabin Crew at your Stations for Landing" | |
| LOC/GS check armed/captured | | | |
| 3 NM from FDP: FLAPS 1 at S speed | | | For DECEL approach; Flaps 1 at least 3 NM before FDP; established with Flaps 1 and S speed at/above 2000 ft AGL |
| At GS*: GO-AROUND ALTITUDE set | | | |
| At 2000 ft AGL (min): FLAPS 2 at F speed | | | If intercepting < 2000 ft, flaps 2 one dot below path |
| When Flaps 2: L/G down order | L/G down select; autobrake confirm/change mode; lights: nose TO, turnoff ON; ground spoilers ARM | "GEAR DOWN" order (?) | |
| When L/G down: Flaps 3 order | Flaps 3 select; ECAM WHEEL page check; triple indicator check residual pressure | | |
| When Flaps 3: FLAPS FULL (target speed) | Landing memo check no blue; cabin report receive; A/THR speed mode or OFF; wing anti-ice OFF | | Retract speed brakes before FULL; flaps at VFE-15 if possible; LDG memo appears < 2000 ft AGL |
| Landing checklist | | | |
| At 1000 ft | | PF "CHECKED" (stabilisation); PM "ONE THOUSAND" monitor/announce | Stabilisation height 1000 ft CAT I, 1500 ft CAT II/III |
| At minimum + 100 | | PM "ONE HUNDRED ABOVE" | |
| At minimum | | PM "MINIMUM"; PF announces "CONTINUE" or "GO AROUND" | |
Stabilised criteria (footnote 13): speed +10/-5 kt (tailwind > 10 kt: decelerated approach not permitted); pitch +10/-2.5; bank 7; sink rate 1000 fpm; LOC/glide 1/2 dot; hands on thrust levers and sidestick with thrust not below required minimum; all briefings and checklists complete.
Glide interception from above: APPR pb, FCU ALT above, V/S 1500-2000 fpm; at GS* set missed approach altitude; gear down and flaps 2 give best descent rate; speed brakes not recommended below 2000 ft.
Autoland warning (red AUTO LAND flashes): below 200 ft, AP in LAND/FLARE, and AP disengages, long flare, LOC deviation > 1/4 dot (above 15 ft) or loss, glide deviation > 1 dot or loss (above 100 ft), RA disagree > 15 ft.

### 2.25 Non-precision approaches (calls and configuration points)
- RNAV (GNSS) with FINAL APP: descent prep checks (equipment, GPS primary, F-PLN A compare with chart, go-around review, OAT/QNH); 10,000 ft: GPS primary, NAV accuracy, baro ref set (max altimeter discrepancy 100 ft); cleared for approach: APPR press, check APP NAV armed/engaged, FINAL armed, configure decelerated or early stabilised; at FDP: FINAL APP engaged, go-around altitude set, monitor flight parameters; minimum + 100 "ONE HUNDRED ABOVE" (PM); at minimum announce continue (AP/FD as required) or go around, PM "MINIMUM". XTK <= 0.1 nm (discontinue > 0.3); LNAV/VNAV VDEV <= 1/2 dot (discontinue > 3/4 dot). Min AP use height 250 ft AGL for FINAL APP/VS/FPA. Add 50 ft margin to MDA for all NPA (not LNAV/VNAV).
- RNAV with FPA, VOR TRK/FPA: on final intercept HDG set lateral guidance (NAV/LOC), call for Flaps 1, TRK/FPA select, intercept; then fixed points before FDP: 5 NM Flaps 2; 4 NM L/G down; 3 NM Flaps 3; 2 NM Flaps FULL; 1 NM FPA set; 0.3 NM FPA engage and GA altitude set (when below GA altitude). Alternative: start configuring 2 minutes before FDP. After FDP monitor parameters; minimum +100 "ONE HUNDRED ABOVE"; at minimum: continue: AP and FD OFF, runway track check set; go-around: PM "MINIMUM". Set VAPP at FDP.
- Circling: minima = higher of published and MDH 600 ft / 2400 m; F speed; L/G down, CONF 3, spoilers armed; at MDA level off, set GA altitude, TRK FPA, downwind (45 deg for 30 s); activate SEC F-PLN at downwind; abeam threshold time 3 s/100 ft; AP/FD OFF before descending to runway; landing checklist complete.
- Visual approach criteria: vis > 5 km, ground contact, 2000 ft below cloud, traffic in sight, day only. Pattern: 1500 ft circuit, Flaps 1, approach activated, FDs OFF bird ON, abeam check time 45 s, end of downwind Flaps 2, base: gear down then Flaps 3, descend 300-400 fpm and Flaps FULL, landing checklist, stabilise by 500 ft.

### 2.26 Landing
| PF | PM | Callout | Trigger |
|---|---|---|---|
| About 30 ft: flare perform; thrust idle | Monitor attitude | PM "PITCH, PITCH" at pitch 10; "BANK, BANK" at bank 7 | Automatic "RETARD" at 20 ft (manual landing). Tailstrike > 13.5 (11.5 gear compressed); roll > 20 (16) |
| Touchdown: de-rotation initiate; reverse idle or max | Spoilers check | "SPOILERS" / "NO SPOILERS" | |
| | Reversers check | "REVERSE GREEN" / "NO REVERSE" | |
| Brakes as required | Deceleration check | "DECEL" / "NO DECEL" | |
| 70 kt: thrust levers reverse idle | | "70 KNOTS" | |
| Taxi speed: reversers stow | | | Snow: stow at 25 kt |
| Before 20 kt: autobrake disengage | | | |
Footnotes: Line Captain lands if crosswind > 15 kt, contaminated/slippery runway, any abnormality, cloud base < 1000 ft (NPA) or < 500 ft (precision). If FO is PF, he transfers control to the Captain and assumes PM duties (after 70 kt). No landing immediately after a high bounce. If no spoilers: both levers idle/reverse detent, max reverse and full pedals. Autobrake not activated if ground spoilers not activated.

### 2.27 Go-around
| PF | PM | Callout |
|---|---|---|
| Thrust levers TOGA (briefly in TOGA detent minimum); rotation perform (pitch 15 all engines, 12.5 one engine, then SRS) | | PF "GO AROUND, FLAPS" |
| | Verify safely established | PM "PITCH AND POWER" (verifies) |
| | FMA announce | PM announces FMA: MAN TOGA, SRS, GA TRK, A/THR blue |
| | Flaps 1 notch up (full to 3, 3 to 2) | |
| Positive climb: L/G UP | | PM "POSITIVE CLIMB"; PF L/G UP order (document shows "Positive Climb  L/G UP") |
| FCU NAV/HDG as required (min 100 ft); AP as required | | |
| Go-around altitude check | | |
| Thrust reduction altitude: thrust levers CL | | |
| Acceleration altitude: target speed green dot; F speed: Flaps 1 order; S speed: Flaps 0 order | Flaps 1 select (no stopping at flaps 2); Flaps 0 select; ground spoilers disarm; lights nose/turnoff OFF | |
| Plan of action: divert enable alternate; second approach activate approach phase | | |
Footnotes: AP2 can be kept (engaging any other mode disengages AP2); if speed does not increase check and pull ALT knob.

### 2.28 After landing
| PF | PM | Callout |
|---|---|---|
| Ground spoilers disarm | Cue to start the procedure | (PF initiates) |
| | Exterior lights set (strobe AUTO after vacating, landing lights retract) | |
| | Radar OFF; PWS OFF; engine mode selector NORM; flaps retract (cold: 0 unless icing/contaminated; hot > 30 C keep slats 1); TCAS standby; ATC as required; APU start (delay as long as possible); anti-ice as required; brake temperature check | |
| PF checks on pedestal radar and PWS OFF | | PF announces "OFF" |
| After Landing checklist | | |
Brake fans delay at least 5 min after landing unless temp > 500 C expected.

### 2.29 Parking
| PF | PM | Callout / condition |
|---|---|---|
| Parked at gate (taxi <= 5 kt on apron, taxi lights OFF on final turn) | | |
| Anti-ice OFF | | |
| APU available: APU bleed ON (just before engine shutdown); else EXT PWR ON | | |
| Engines: master switch both OFF (>= 3 min after high thrust) | Engine parameters monitor | |
| Misc do items: ACCU pressure check; parking brakes ON; brake pressure indicator check; wing and beacon OFF (after engines spooled down); other ext lights as required; cabin crew advise on PA; slides check disarmed; seat belts OFF; fuel pumps OFF; ATC standby; brake fan as required; ground contact confirm chocks in place; parking brake as required | | PA: "Cabin Crew Prepare for Arrival, Disarm Door Slides and Cross Check" |
| Parking checklist | | |
| Performance monitoring "I F E": IRS check performance (POSITION MONITOR); fuel quantity check (FOB + FU = departure fuel); ECAM check status; display units dim; report severe icing; EFB as required | | |
Release parking brake after chocks if one brake > 300 C (150 with fans); do not press pedals before releasing the parking brake.

### 2.30 Securing the aircraft (read and do, aircraft unattended)
| CM1 | CM2 | Action |
|---|---|---|
| | | Oxygen crew supply OFF; exterior lights OFF; maintenance bus as required; APU bleed and master switch OFF (after GPU/AC van connected); emergency exit lights and signs OFF; external power as required; battery 1 and 2 OFF (wait until APU flap closed, about 2 min after AVAIL goes out) |
| | EFB application close and EFB OFF | CM2 |
Before this: slats/flaps retracted before ADIRS OFF; ADIRS all IR selectors OFF then wait 10 s before electrical shutdown (post-flight: parking brake check ON, ADIRS OFF). Keep yellow hydraulic pump per footnote 2 ("keep it on to reduce hydraulic leak rate" refers to the parking-brake item). Checklist is "Read and Do".

## 3. Normal checklists

IMPORTANT FINDING: the document does NOT print the content of the Normal Checklists in the extracted text. Each checklist is only marked by the word "Checklist" in the procedure tables: Before Start, After Start, Taxi, Departure Change, Before Takeoff, Descent/Approach (labelled "Checklist" in the Descent table), Landing, After Landing, Parking, Securing (stated as "Read and Do"). No item/response lists, no "down to the line / below the line" split, no variable responses are in the text. Either they are images in the PDF or omitted. The only checklist-related facts present:
- Before Start checklist is run after the "At push and start clearance" actions (before parking brake release); item data not given.
- After Start: after "HAND SIGNAL RECEIVED AND BYPASS PIN SIGHTED", CM1 asks "AFTER START CHECKLIST".
- Securing: "Read and Do".
- After takeoff: explicitly NO checklist.
- Memo-based items: TO memo no blue (Taxi), LDG memo no blue (Approach, appears below 2000 ft), status reminder (After start).
Action: if exact checklists are needed, open the PDF in the viewer and read pages ~13-18, 20, 32, 41-44 for image content, or get the user's screenshots. Use section 7 of the public research for the item wording until then.

## 4. Standard callouts (as printed in the document)

| Phase | Caller | Wording | Trigger |
|---|---|---|---|
| Taxi | PF / PM | "CLEAR LEFT SIDE" / "CLEAR RIGHT SIDE" | Before moving |
| Taxi | PF / PM | "BRAKE CHECK" / "PRESSURE ZERO" | Brake check after parking brake off |
| Pushback | PM | "Cabin crew prepare for departure, arm the door slides and cross check" (PA) | Before start |
| Start | PF | "Engine 2 Start" | Before master ON |
| After start | CM1/CM2 | "HAND SIGNAL RECEIVED AND BYPASS PIN SIGHTED"; CM1 "AFTER START CHECKLIST" | Hand signal from ground |
| Takeoff | PF | "TAKEOFF" | Thrust set |
| Takeoff | PM | FMA announce | After thrust set |
| Takeoff | PM | "THRUST SET" | Below 80 kt after N1/EPR check |
| Takeoff | PM | "1 HUNDRED KNOTS" | 100 kt |
| Takeoff | PM | "V1", "ROTATE" | V1, VR |
| Takeoff | PM | "POSITIVE CLIMB" | Positive climb |
| Takeoff | PF | "L/G UP" (order) | After positive climb |
| Climb | PF | "FLAPS 1" / "FLAPS 0" orders (at F / S speed) | F speed, S speed |
| Climb | PF/PM | "SET STANDARD" / "STANDARD SET CROSS CHECKED, PASSING FL__" / "CHECKED" | Transition altitude |
| Climb/Descent | PF/PM | "TEN THOUSAND FEET CHECKS" / "TEN THOUSAND FEET" | 10,000 ft |
| Approach | PF | "CANCEL APPROACH" (discontinued approach) | |
| Approach | PM (to cabin) | PA "Cabin Crew at your Stations for Landing" | |
| Approach | PM | "ONE THOUSAND" (monitor/announce), PF "CHECKED" | 1000 ft |
| Approach | PM | "ONE HUNDRED ABOVE" | Minimum + 100 |
| Approach | PM | "MINIMUM"; PF "CONTINUE" or "GO AROUND" | Minimum |
| Landing | aircraft | "RETARD" | 20 ft RA, manual landing |
| Landing | PM | "PITCH, PITCH" / "BANK, BANK" | Pitch 10 / bank 7 |
| Landing | PM | "SPOILERS" / "NO SPOILERS"; "REVERSE GREEN" / "NO REVERSE"; "DECEL" / "NO DECEL" | After touchdown |
| Landing | PM | "70 KNOTS" | 70 kt |
| Go-around | PF | "GO AROUND, FLAPS" | |
| Go-around | PM | "PITCH AND POWER" (verifies), FMA announce, "POSITIVE CLIMB" | |
| After landing | PF | "OFF" (radar and PWS off) | |
| Parking | PM | PA "Cabin Crew Prepare for Arrival, Disarm Door Slides and Cross Check" | |
| Rejected takeoff | PF | "STOP" / "GO" (on PM malfunction callout, captain decides); then PF "ATTENTION CREW AT STATION" after parking brake | |
Flight parameter deviation calls actually printed: "PITCH, PITCH" (pitch 10 deg) and "BANK, BANK" (bank 7 deg) at landing. Stabilisation limits (footnote 13): speed +10/-5, pitch +10/-2.5, bank 7, sink rate 1000 fpm, LOC/glide 1/2 dot. No "SPEED", "SINK RATE" PM deviation callouts are printed.
Automatic aircraft callouts mentioned: "RETARD" (20 ft), autoland warning light, GPWS not listed. The document does not list the RA callout set and does not say the aircraft calls V1.

## 5. Briefings

### 5.1 Departure briefing (interactive; TEM style: threats, deviations from routine, agreed mitigations)
AIRCRAFT: FMS DATA page (A/C and engine type, APD and navdata date); FMS INIT B (block fuel = FOB on EWD, TOW and LW, extra fuel/time at destination); PERF TAKEOFF (runway, config, FLX/TOGA, V1 VR V2, transition altitude, thrust reduction/acceleration altitude); F-PLN and PROG (route waypoints, time/distance/fuel, secondary F-PLN strategy). WEATHER and NOTAMS: airfield weather and procedures, applicable NOTAMs. STARTUP and TAXI: ATC push/start procedures, aircraft procedures (engine start), routing to expected runway. RUNWAY: dimensions (length, width, stopway), surface, lighting, packs/anti-ice on or off for takeoff. DEPARTURE: normal SID routing and constraints, engine-out SID, navaid frequencies (RAD NAV), MSA. SPECIAL PROCEDURES: NADP, vicinity weather, terrain, failures (communication, technical), contingencies (DGR, EO, memo items).

### 5.2 Emergency (takeoff) briefing, spoken text
"This will be left/right hand seat takeoff." Failure before 100 kt or V1: call out the malfunction clearly and I will call STOP or GO. If STOP: I apply rejected takeoff procedure and bring the aircraft to a stop, set the parking brake and call "ATTENTION CREW AT STATION". You monitor REV GREEN and DECEL, silence any aural warning, inform ATC; then ECAM actions on my command; if evacuation required, Emergency Evacuation checklist. Failure after V1: takeoff continued, no action before 400 ft AGL except silencing aural warning and gear up; at 400 ft ECAM actions on my command; engine failure/damage/fire when engine secured: stop ECAM, at 1500 ft AGL push VS to level off, accelerate and clean up; if engine not secured continue climbing but accelerate at max engine-out acceleration altitude; at green dot OPEN CLB select MCT; continue ECAM, check STATUS, consider relight; follow (a) EO routing (b) radar vectors (c) immediate turn back.

### 5.3 Rejected takeoff guidance
Below 100 kt: less serious, abort at captain's discretion, any ECAM warning/caution. 100 kt to V1: more serious, be go-minded except: severe damage, fire warning, sudden loss of thrust, conditions indicating aircraft will not fly, any ECAM triggered (as listed), tyre failure within 20 kt of V1 (continue unless engine parameter fluctuation), windshear. Exceeding EGT red line or nose gear vibration should not cause abort above 100 kt.

### 5.4 Arrival briefing
AIRCRAFT: technical status and landing performance. AIRFIELD (destination and alternate): weather, terminal information, NOTAMs, fuel/extra holding. STAR: routing and constraints, transition level, MSA, radio communication failure. APPROACH: nav frequencies, approach and minima, obstacles, restricted/prohibited areas. GO-AROUND: ATC procedure, aircraft procedure. RUNWAY: dimensions (length, width, distance beyond G/S), surface condition, lighting. TAXI: routing and parking. SPECIAL: weather avoidance, terrain clearance, failures management. (Printed order differs from the public research list: no explicit autobrake/reverser/exit items; those are in Descent preparation: autobrake as required, GPWS LDG FLAP 3, landing CONF.)

### 5.5 Cruise briefing
Engine failure drift-down strategy, pressurisation failure, operational threats (terrain, weather), special procedures (airspace rules, comm failure).

## 6. Flight control check wording and sequence

The document only states "Flight Controls: Check flight controls before or during taxi" (PF) with PM "Check flight controls"; the Before Takeoff checklist item and the PM ECAM F/CTL page check are not detailed. No "FULL UP / FULL DOWN / FULL LEFT / FULL RIGHT" wording, no rudder sequence, no PM confirmation wording appear. Therefore the public-research sequence in section 5 of airbus-a320-sop.md remains the only wording; flag as still unconfirmed.

## 7. Differences vs docs/research/airbus-a320-sop.md

Settled or corrected by this document:
- Engine start: engine 2 first is the document's rule ("Engine 2 is usually started first", reason: yellow hydraulics pressurises park brake). Public research was "both appear, default 2 then 1": confirmed for the default. The announcement is "Engine 2 Start" by PF (not the "CLEAR TO START" exchange). ENG MODE to IGN/START and master ON by the same pilot; PM monitors the sequence (matches our decision).
- Idle values: N1 20%, N2 60%, EGT 400 C, FF 300 kg/h (document); research ranges consistent. N2 16% igniter, 22% fuel, 50% start valve close (matches). Pack valves reopen 30 s after second engine > 50% N2 (new).
- Takeoff callouts: "TAKEOFF" (PF), "THRUST SET" (PM below 80 kt), "1 HUNDRED KNOTS", "V1", "ROTATE", "POSITIVE CLIMB" (PM) then L/G UP order (PF). The document does NOT show an explicit "CHECKED" response to 100 kt, and no PF "GEAR UP" call is printed beyond the order "L/G UP". The FMA is announced by the PM, items "MAN TOGA(FLX), SRS/RWY/blank, A/THR blue".
- Flaps retraction calls: F speed "Flaps 1", S speed "Flaps 0" (orders from PF, PM selects). Thrust reduction: thrust levers CL (no "LVR CLB" call), packs ON by PM (new).
- After start: the flow items are listed (ENG MODE NORM, APU BLEED OFF, anti-ice, APU master OFF, ground spoilers ARM, rudder trim neutral, flaps TO, pitch trim set, status reminder, N/W STEER DISC memo). Research's note that this was a PF flow: document has the items in a PM-flow position (?). The "HAND SIGNAL RECEIVED AND BYPASS PIN SIGHTED" wording confirmed (research had "HAND SIGNAL / BY PASS PIN SIGHTED").
- Taxi: "CLEAR LEFT SIDE" (PF)/"CLEAR RIGHT SIDE" (PM) and "BRAKE CHECK"/"PRESSURE ZERO" confirmed. Autobrake MAX set during taxi (SIMETIO D area). No "taxi flow" for engine mode beyond IGN in heavy rain.
- Before takeoff: items listed in the document's table differ from the research checklist (brake fans, TCAS, strobes, packs, sliding table, cabin crew advise). Cabin crew PA wording "Cabin Crew Take Your Stations for Takeoff" added.
- Transition: "SET STANDARD" / "STANDARD SET CROSS CHECKED, PASSING FL__" / "CHECKED" confirmed. 10,000 ft calls confirmed: PF "TEN THOUSAND FEET CHECKS", PM "TEN THOUSAND FEET" (research said only one call).
- Approach/landing: "ONE THOUSAND" (PM at 1000 ft), PF "CHECKED"; "ONE HUNDRED ABOVE"; "MINIMUM" PM monitor/announce and PF "CONTINUE"/"GO AROUND"; landing "SPOILERS/NO SPOILERS", "REVERSE GREEN/NO REVERSE", "DECEL/NO DECEL", "70 KNOTS" confirmed. "RETARD" at 20 ft is an aircraft call in manual landing. In document "MINIMUM" is monitored/announced by PM (no explicit statement that the aircraft says it).
- Go-around: "GO AROUND, FLAPS" (PF), PM verifies "PITCH AND POWER" (new), announces FMA, flaps one notch up, positive climb, gear up; "no stopping at flaps 2" when cleaning up (new).
- Deviation calls: the document prints only "PITCH, PITCH" (10 deg) and "BANK, BANK" (7 deg) in landing; research's "SPEED / SINK RATE / LOCALIZER / GLIDE" calls are NOT in the document. Stabilisation thresholds are given (speed +10/-5, pitch +10/-2.5, bank 7, sink 1000, LOC/GS 1/2 dot).
- After landing: PM does the flow after the PF disarms the ground spoilers (cue); PF checks radar and PWS OFF and announces "OFF"; this confirms silent flow; APU start delayed as long as possible; research list consistent. No flaps/strobe differences: strobe AUTO, landing lights retract.
- Parking: sequence differs from research: engine masters OFF by PF (>= 3 min after high thrust), APU bleed ON just before shutdown, wing and beacon lights OFF after engines have spooled down, PA "Cabin Crew Prepare for Arrival, Disarm Door Slides and Cross Check", slides check disarmed, then "I F E" performance monitoring items (IRS, fuel, ECAM status), these were missing in research.
- Securing: read-and-do; items: oxygen crew supply OFF, ext lights OFF, maint bus, APU bleed and master OFF, emergency exit lights/signs OFF, ext power, battery 1 and 2 OFF (wait for APU flap closed), EFB closed (CM2), post-flight ADIRS OFF after flaps retracted; wait 10 s.
- Briefings: departure briefing structure (aircraft, weather/NOTAMs, startup/taxi, runway, departure, special) and arrival briefing structure differ from the research list; new emergency (takeoff) briefing spoken text and rejected takeoff rules.
- Not settled: the Normal Checklist items/responses and above/below the line split (not printed in extractable text); flight control check wording; automatic RA callouts; engine start "CLEAR TO START" exchange (not present, so research is probably wrong or airline-specific).

## 8. Implementation notes

PM actions vs PF:
- PM (virtual crew) performs in flight: flaps lever on PF order, gear lever on "L/G UP"/"L/G DOWN" order, spoilers disarm, packs ON after thrust reduction altitude, autobrake confirm, nose/turnoff lights, ground spoilers arm, ECAM WHEEL page check, ext lights, landing memo check, cabin crew PA statements (as announcements), After landing flow (radar/PWS OFF, ENG MODE NORM, flaps retract, TCAS STBY, APU start, anti-ice) and securing items.
- PF (user) only: thrust levers, TOGA, engine mode selector and masters (decision taken), AP/FCU, parking brake release (PF), taxi, flight controls check inputs.
- Ground flows are seat-based: preliminary cockpit prep and CM2 items; the virtual crew in the left seat (user as captain) is the other seat, so "PM" actions in the Before push / At push tables map to the PM seat.

Aircraft state we may be unable to read (verify with Fenix L-vars): ECAM memo state (TO NO BLUE, LDG NO BLUE, NW STRG DISC, STATUS), ECAM WHEEL page / brake temperature arc, triple pressure gauge value, accumulator pressure, window/door/slide status from the ECAM, FMA modes (MAN TOGA/FLX, SRS, RWY, A/THR blue, GA TRK), RA for "RETARD"/"1000"/"MINIMUM" (aircraft calls vs ours), thrust lever detent (CL/TOGA/IDLE/REV), engine N2/EGT/AVAIL for start monitoring, ENG MODE selector, EXT PWR AVAIL, PTU fault, APU avail/bleed, autobrake mode, spoilers armed, flap lever position, TCAS mode, strobe/landing light switch state, ADIRS align state, brake fans, fuel quantity/FOB, FCU altitude vs cleared altitude.

Timing/conditions to encode:
- "THRUST SET" before 80 kt; "1 HUNDRED KNOTS" at 100 kt; "V1" and "ROTATE" at V1/VR (need V1/VR from MCDU or Fenix performance data; the document does not say whether the aircraft calls V1).
- "POSITIVE CLIMB" when climbing (VS positive and altitude increasing).
- Thrust reduction at 1000 ft AAL (NADP1: 800 ft minimum per footnote, document's cockpit prep note says 1000 ft AAL), acceleration 3000 ft AAL (document-specific).
- F and S speed from the MCDU/Fenix (S/F/GD speeds).
- Transition altitude/level: STD / QNH callouts.
- 10,000 ft checks in climb and descent (PF calls "TEN THOUSAND FEET CHECKS"; if the user is PF the PM answers "TEN THOUSAND FEET" and performs the PM items listed).
- 1000 ft and "ONE HUNDRED ABOVE" depend on selected minimum; "MINIMUM" at minimum.
- Landing: "SPOILERS" etc. immediately after touchdown; "70 KNOTS" at 70 kt GS/IAS.
- Parking: engine shutdown after >= 3 min cool-down; beacon OFF after N2 spooled down.
- Engine warm-up: 2 minutes at idle before high power; ENGINE masters ON only after all amber crosses/bleed available.
- Because the document does not print the checklist content, the checklist module must use the public research wording until the user supplies the actual card text.

## 9. SOP checklist structure implemented in the Fenix module (after a real flight)

The module follows the Airbus SOP list of normal checklists of the operator (item names only; the wording of the private documents is not copied):

| Checklist | Trigger in the phase machine / PRIMARY | Items |
|---|---|---|
| COCKPIT PREPARATION | Phase Before start | aircraft acceptance, fuel quantity (kg, balanced), seat belts, ADIRS, baro ref QNH |
| BEFORE START | Before start flow done (it follows the captain switching the BEACON on) | parking brake, T.O. data, windows, PED, doors, beacon |
| AFTER START | After start flow done | anti ice, ECAM status, pitch trim, rudder trim |
| TAXI | After the brake check and the flight control check | flight controls, flaps setting, FMA, radar and predictive windshear, ECAM memo, EFB |
| LINE-UP | Line-up flow done | cabin, takeoff runway, TCAS, packs |
| APPROACH | Descent / arrival briefing done | baro ref, seat belts, minimum, autobrake, EFB |
| LANDING | Gear down and landing CONF | cabin, go around altitude, ECAM memo |
| AFTER LANDING | After landing flow done (single item: radar and predictive windshear OFF) | radar and PWS |
| PARKING | Engines off, beacon off, Shutdown flow done | radar and PWS, parking brake, engines, exterior lights, fuel pumps, Y elec pump, PED |
| SECURING THE AIRCRAFT | Secure flow done (last flight) | ADIRS, oxygen, emergency exit lights, EFB, batteries |

Notes:
- There is no AFTER TAKEOFF checklist: the climb phase starts when the clean configuration flow is done.
- Items that depend on the configuration are answered with the actual configuration (never "as required"). The PM announces "<name> checklist complete".
- Decisions: the FO never touches the beacon (the Before start flow follows the captain switching it on); the fuel pumps are the captain's call in the preparation and are switched off by the FO only in the Shutdown flow, which waits for the engines off and the beacon off; the APU is started after landing with the master and, 20 s later, a START click; the APU bleed comes on with the parking brake when the APU is available; the taxi lights are switched off on the captain's request ("Taxi lights off") after the AFTER LANDING checklist.
- Wing lights: never switched off on the ground at night (useful at the stand and during the taxi); the only switch-offs are the climb through 10000 ft and the Secure flow.
- SSR policy (transponder only): VATSIM: ALT RPTG ON and XPDR ON (not AUTO) in the Before start flow, XPDR STBY in the Shutdown flow. IVAO: the same at the line-up and STBY after landing. TCAS, whatever the policy: TA/RA in the line-up flow, STBY in the after landing flow.
- Brake check: the PF says "Brake check" when the taxi starts; the PM answers "Pressure zero" once both pedals have been pressed at least 30 percent. The pedal variables are unverified (A:BRAKE LEFT/RIGHT POSITION and L:N_FC_BRAKE_LEFT/RIGHT_CAPT).
- Flight control check: pitch (sidestick/elevator full up, full down, neutral), roll (full left, full right, neutral) and rudder (full left, full right, neutral). Elevator and sidestick signs and scales are unverified.
- Unverified variables introduced: brake pedals, sidestick pitch/roll, APU AVAIL lamp (L:I_OH_ELEC_APU_START_U), yellow electric pump, anti-ice switches, wing tank fuel quantities, pitch trim readback (CG percent).

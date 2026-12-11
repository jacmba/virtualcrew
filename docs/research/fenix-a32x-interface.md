# Fenix A32X (A319/A320/A321) - external interface research

Research date: 2026-12-10. Method: web research only (no simulator access). Everything below is marked with a confidence level:

- **C** = confirmed by at least one concrete source that uses/lists the name (cited).
- **C-meaning** = the name is confirmed, the value meaning comes from a source that measured it in the sim.
- **I** = inferred (from naming pattern, a label, or a single weak source). Must be verified by a live dump.
- **G** = guess. Not seen in any source.

There is **no official Fenix SDK or variable list**. All names come from community tools that use them (see section 8). Names are facts, but see licence notes in section 7.

---

## 0. Executive summary

1. **Version reality check.** Fenix released **V3 on 2026-10-21** (free update, MSFS 2020 and MSFS 2024, A320 plus A319/A321 expansion). Source: [msfsaddons](https://msfsaddons.com/2026/10/21/fenix-a320-version-3-is-out-now-with-rebuilt-vnav-ecam-and-a-virtual-cabin-crew/), Fenix blog [V3 post](https://fenixsim.com/blog/entries/2026-10-21_v3_update/) (page did not render for my fetcher; headline only). The Fenix warns that mods built on the A320 will probably break. The best-documented external-tool project (msfs-blind-assist) states "Fenix 2.x is no longer supported" and targets V3 builds 3.0.0.74xx-8283. So the target should be **V3**; "V2 / Block 2" naming from the brief is outdated. Most L-var names are unchanged between V2 and V3 (that project says V3 kept `S_CDU*_KEY_*`, FCU conventions, COM standby, and most battery/bus names; a few renames exist, see 9).
2. **Mechanism.** The Fenix cockpit is driven almost entirely by **L-vars** (hundreds of them, ~2,300+ HubHop presets, ~250 circuit breakers). The naming convention is `<type>_<panel>_<function>`:
   - `S_` switch/button/knob (input, but also readable state)
   - `I_` indicator/lamp (read-only; most come in `_U` upper and `_L` lower half variants)
   - `N_` numeric readout (display value)
   - `A_` analog knob (0.0-1.0 float for lighting etc.)
   - `E_` encoder counter (rotary knob, incremented/decremented)
   - `B_` boolean/flag output (dashed, powered, config)
   - `CB_` circuit breakers
3. **Reading** works from an external SimConnect client by requesting `L:<name>` in a data definition (this is what Virtual Captain, msfs-blind-assist, BetterBravoLights, YourControls do). Caveat: a name that has never been written reads as 0 (see 6). The V3 aircraft has to be loaded and fully initialised first (FSUIPC users report L-vars appearing with a delay after load).
4. **Writing** the `S_` L-vars does move the switch. Fenix's own support article tells users to bind hardware by writing 0/1 to e.g. `S_OH_EXT_LT_BEACON` ([Fenix support](https://support.fenixsim.com/hc/en-us/articles/12466468901135-Example-of-How-to-Bind-Switches-Knobs-and-Buttons-on-FenixSim-Aircraft-to-External-Hardware), summarised by search snippet; page itself returned 403 to my fetcher). Three behavioural classes matter (details in 2):
   - **Position switches/knobs** (`S_OH_ELEC_BAT1`, `S_OH_EXT_LT_*`, ...): write the target position value directly.
   - **Momentary buttons**: need a full **0 -> 1 -> 0 pulse**. The system latches on the 0->1 edge. A button left at 1 stays "held".
   - **Counters** (`E_FCU_*` encoders, `S_FCU_HEADING/SPEED/ALTITUDE/VERTICAL_SPEED` push/pull, baro STD, ISFD baro): the variable is a running counter, not a state. Increment/decrement **relative to the sim's current value**, do not write an absolute value you computed yourself.
5. **How the best open-source Fenix tool writes**: through the **MobiFlight WASM calculator channel** (`ExecuteCalculatorCodeUnique`), not through plain SimConnect L-var data-definition writes. Our app "can execute calculator code", which is the same mechanism class; confirm which path we have (see open questions).
6. **MCDU and displays**: the Fenix runs a local **GraphQL gateway on 127.0.0.1:8083** (HTTP POST `/graphql`, WebSocket `ws://127.0.0.1:8083/graphql` using `graphql-transport-ws`). It carries MCDU screen text (subscriptions `aircraft.mcdu1.display` / `aircraft.mcdu2.display`) and accepts MCDU key presses (write `system.switches.S_CDU{n}_KEY_<key>` = 1 then 0). It is community-reverse-engineered, undocumented by Fenix, and the schema should not be introspected per that project's rules. A separate local **gRPC channel on 127.0.0.1:18083** streams PFD (including FMA), ND, E/WD, SD, ISIS and DCDU data, but its field numbers are private reverse engineering that must be re-verified per Fenix build and is not published. **Treat 18083 as out of scope.**
7. **FMA, V-speeds, flex**: no documented L-var for FMA text. V1/VR/V2 are readable as L-vars (`N_MISC_PERF_TO_V1/VR/V2`, confirmed by msfs-blind-assist doc, V3). Flex temp and flaps config: no L-var found; they are MCDU page data, so read via the MCDU display subscription (parse PERF page) or not at all (open question).
8. **Fenix gives no support for third-party tooling** and its EULA 6.5 restricts the software to non-commercial home use (relevant to our GPL/free positioning: fine).

---

## 1. Mechanism in detail

### 1.1 L-var conventions (confirmed)

| Prefix | Meaning | Typical value |
|---|---|---|
| `S_` | Switch / pushbutton / knob / selector position (input) | integer position, or counter, or 0/1 momentary |
| `I_` | Lamp / annunciator. Most have `_U` (upper half) and `_L` (lower half) | 0/1 (some 0/1/2) |
| `N_` | Numeric display value (FCU digits, baro, frequencies in kHz, battery volts) | float/int |
| `A_` | Analogue knob (lighting, brightness, tilt, gain, speedbrake lever state, throttle input) | 0.0-1.0 float, or lever detent number |
| `E_` | Encoder counter for rotary knobs | monotonic integer counter |
| `B_` | Boolean/flag (dashed digits, powered, config, motor power) | 0/1 |
| `CB_` | Circuit breaker, `CB_<grid>_<function>` | 0/1 |
| `_Cover` suffix | Guard cover of a guarded switch | 0 closed, 1 open |
| `_READOUT` suffix | On-request twin of a continuously-updated var (used by msfs-blind-assist to get a fresh read) | same as original |
| `B:FNX320_Input_...` | Fenix B-vars (input events); example in the msfs-blind-assist notes: `1 (>B:FNX320_Input_Knob_PushPull_A_ASP_<ch>_VOLUME_Toggle_Set)`. Used for cockpit-click equivalents on audio panel | calculator only |
| `FNX320_*` / `FNX32_*` | HubHop preset **names** (not variables) | n/a |

Sources: [YourControls Fenix config (5270 lines of names)](https://github.com/D1ngtalk/Yourcontrols-config-for-Fenixsim-A320/blob/main/Fenix%20Simulations%20-%20Airbus%20A320.yaml), [HubHop Fenix A320](https://hubhop.mobiflight.com/aircraft/msfs/fenixsim/a320/), [msfs-blind-assist](https://github.com/oasis1701/msfs-blind-assist) (`FenixA320Definition*.cs`, `docs/a32nx.md`).

### 1.2 Does writing an L-var move the switch?

- **Yes for `S_` position variables** (confirmed by Fenix's own support article and every tool above).
- Pulse requirement for momentary buttons (msfs-blind-assist rule A320-3/A320-4: 0 -> ~200 ms -> 1 -> hold (>=50 ms registers, 20 ms was missed) -> 0. Press-only leaves the button held for the session, which caused a stuck TO CONFIG / ECAM STATUS bug). "~150 Fenix buttons" latch on the 0->1 edge into a separate indicator var.
- Spring-loaded 3-position switches (e.g. clock ET RST, cargo discharge, DCDU DIM/BRT): write the end position, then return to the middle (1) after ~200 ms.
- Counters: the HubHop presets use `(L:E_FCU_ALTITUDE) ++ (>L:E_FCU_ALTITUDE)` (dec uses `--`); push/pull of the knob is `(L:S_FCU_ALTITUDE) ++ ...` for pull and `-- ...` for push; `S_FCU_ALTITUDE` toggle form for hardware. In msfs-blind-assist a +1 once moved FCU speed by -2, so always step from the sim's own current value in a single calculator expression (rule FNX-5), and cap each write (rule FNX-20: <= 20 counts per write when encoder acceleration is on; an unbounded -80 hit the 100 ft floor; rapid 46 ms writes ran a knob to 30600).
- Fenix "encoder acceleration" is a Fenix EFB setting that changes how counts translate to FCU change.

### 1.3 SimConnect read/write route

- SimConnect data definitions with `L:name` can read (and, since MSFS 2020 SU12, in principle write) global L-vars. See [forum](https://forums.flightsimulator.com/t/demo-lvar-write-access-for-any-aircraft-control/353443?page=2). Scoped `L:1:` variables are problematic ([devsupport](https://devsupport.flightsimulator.com/t/how-to-access-scoped-lvars-l-with-simconnect/12540)). No source says whether Fenix uses scoped vars; evidence (FSUIPC, AAO, MobiFlight all work with plain names) suggests it does not.
- msfs-blind-assist's rule A320-7 (for FlyByWire A32NX, not Fenix): "writes through data-def SetLVar are unreliable, use the MobiFlight calculator path". For Fenix its docs say writes go through `SetLVar` which "routes to the MobiFlight calculator channel (`ExecuteCalculatorCodeUnique`)" and "requires the MobiFlight WASM module". The doc also notes "since 2026-11-19 the Fenix registers a calculator-path probe" (unmeasured). Treat "plain SimConnect L-var write works on Fenix V3 in MSFS 2024" as **unverified**.
- Standard SimConnect K: events do not operate the Fenix. A simFlight thread on radio tuning found none of the standard COM events work with the Fenix A320 ([simFlight](https://forum.simflight.com/topic/99774-accessing-fenix-a320-radio-frequencies-via-external-script-lvars-hvars-simconnect), search snippet; page now returns HTTP 410). The Fenix gear lever, flaps, etc. therefore must be operated via L-vars. Some default SimVars are still driven by the Fenix (e.g. `AUTOPILOT ALTITUDE LOCK VAR`, `KOHLSMAN SETTING MB`, `FUEL TOTAL QUANTITY WEIGHT`, `AIRSPEED INDICATED`, `SIM ON GROUND`) and are fine for reading; many other stock simvars (N1, EGT, throttle lever position) report a generic model and differ from the Fenix systems (msfs-blind-assist FNX-16: e.g. stock N1 30.9% vs Fenix 22.4% at idle). Prefer Fenix names for engine data (see 4.x, open question: engine N1/EGT L-var names are not documented in the sources I could read).
- HubHop events: Fenix presets are pure L-var calculator code ("(L:...)", "(>L:...)", `++`, `--`, `!`). No H: or K: events were found in the Fenix lists (except `FENIX_LIGHTS_LANDING_TOGGLE` and `XPNDR_SET`, which are exceptions).

---

## 2. Variable tables by panel

Value columns use these labels: R = read, W = write (S_ position write), P = pulse (0->1->0), C = counter (relative step). **Confidence** is per the legend at the top. Unless stated, name sources are [YourControls yaml](https://github.com/D1ngtalk/Yourcontrols-config-for-Fenixsim-A320/blob/main/Fenix%20Simulations%20-%20Airbus%20A320.yaml) (names only; V1-era tool, may be stale) and [msfs-blind-assist definition files](https://github.com/oasis1701/msfs-blind-assist/tree/HEAD/MSFSBlindAssist/Aircraft) (value meanings; V3-era). "V3-era" = source updated 2026-10..11.

### 2.1 Overhead - ELEC

| Variable | Type | Values | Mode | Conf |
|---|---|---|---|---|
| `S_OH_ELEC_BAT1`, `S_OH_ELEC_BAT2` | switch | 0 OFF, 1 ON (also used by Fenix doc example as "1 = ON") | R/W | C |
| `S_OH_ELEC_EXT_PWR` | pushbutton | momentary. Lamp `I_OH_ELEC_EXT_PWR_U/_L` (AVAIL upper / ON lower) | P | C |
| `S_OH_ELEC_GEN1`, `S_OH_ELEC_GEN2` | switch | 0 OFF, 1 ON | R/W | C |
| `S_OH_ELEC_APU_GENERATOR` (msfs-blind-assist key `S_OH_ELEC_APU_GEN` writes this) | switch | 0 OFF, 1 ON. Lamps `I_OH_ELEC_APU_GENERATOR_U/_L` | R/W | C |
| `S_OH_ELEC_BUSTIE` | pushbutton | momentary toggle; lamp `I_OH_ELEC_BUSTIE_L`: 0 AUTO (dark), 1/2 OFF lit | P | C (V3-era) |
| `S_OH_ELEC_AC_ESS_FEED` | switch | OffOn (0 NORM, 1 ALTN inferred) | R/W | C name, I meaning |
| `S_OH_ELEC_COMMERCIAL`, `S_OH_ELEC_GALY` | switch | OffOn | R/W | C |
| `S_OH_ELEC_IDG1`, `S_OH_ELEC_IDG2` (+ `_Cover`) | guarded button | OffOn | R/W | C |
| `S_OH_ELEC_GEN1_LINE` | switch | OffOn | R/W | C |
| `S_OH_ELEC_EMER_GEN_TEST`, `S_OH_ELEC_EMER_GEN_MAN_ON` (+ `_Cover`) | guarded | OffOn | R/W | C |
| `N_ELECT_VOLT_BAT_1`, `N_ELECT_VOLT_BAT_2` | numeric | battery volts (from a user mapping, <24 = low) | R | C (V1-era BetterBravoLights) |
| `B_ELEC_BUS_POWER_*` | flags | bus powered flags; e.g. `B_ELEC_BUS_POWER_DC_SERVICE` (V3 spelling, renamed from `..._SERIVICE`). Other suffixes are not enumerated in my sources | R | C partial |
| `I_OH_ELEC_BAT1_U/_L`, `I_OH_ELEC_BAT2_U/_L`, `I_OH_ELEC_GEN1_U/_L`, `..GEN2..`, `I_OH_ELEC_IDG1_U`, `I_OH_ELEC_IDG2_U`, `I_OH_ELEC_GALY_U/_L`, `I_OH_ELEC_AC_ESS_FEED_U/_L`, `I_OH_ELEC_COMMERCIAL_L` | lamps | 0/1 (U = FAULT, L = OFF legend mostly; do not assume, FNX-7) | R | C name, I meaning |

Note: a forum post reported `I_OH_ELEC_BAT1_L` reading 0 via WASM in a V1-era build; indicator reliability must be verified.

### 2.2 Overhead - APU

| Variable | Values | Mode | Conf |
|---|---|---|---|
| `S_OH_ELEC_APU_MASTER` | 0 OFF, 1 ON; lamps `I_OH_ELEC_APU_MASTER_U/_L` | R/W | C |
| `S_OH_ELEC_APU_START` | pushbutton (momentary); lamp `I_OH_ELEC_APU_START_U` (AVAIL), `_L` (ON) | P | C |
| `S_OH_PNEUMATIC_APU_BLEED` | switch OffOn; lamps `I_OH_PNEUMATIC_APU_BLEED_U/_L` | R/W | C |
| `S_OH_FIRE_APU_BUTTON` (+`_Cover`), `S_OH_FIRE_APU_TEST`, `S_OH_FIRE_APU_AGENT` | fire panel | P/W | C |
| `S_OH_APU_AUTOEXTING_TEST/RESET` | buttons | P | C name |
| `I_ECAM_APU` | ECAM APU page key lamp | R | C |
| APU N / EGT / avail | not found as L-var in sources. Use ECAM SD only via gRPC (out of scope). Could use stock `APU PCT RPM` (G, unverified; Fenix may not drive it) | | G |

### 2.3 Overhead - ADIRS

| Variable | Values | Mode | Conf |
|---|---|---|---|
| `S_OH_NAV_IR1_MODE`, `S_OH_NAV_IR2_MODE`, `S_OH_NAV_IR3_MODE` | 0 OFF, 1 NAV, 2 ATT | R/W | C (V3-era) |
| `S_OH_NAV_IR1_SWITCH` / `2` / `3`, `S_OH_NAV_ADR1/2/3` | ON/OFF pushbuttons (momentary); lamps `I_OH_NAV_IRn_SWITCH_U/_L`, `I_OH_NAV_ADRn_U/_L` (lower: 0 ON, 1/2 OFF legend) | P | C |
| `S_OH_NAV_DATA_DISP` | 0 WIND, 1 PPOS, 2 HDG, 3 STS, 4 TK/GS, 5 TEST | R/W | C |
| `S_OH_NAV_SYS_DISP` | 0 OFF, 1 IR1, 2 IR3, 3 IR2 | R/W | C |
| `S_OH_ADIRS_KEY_0..9`, `S_OH_ADIRS_KEY_ENT`, `S_OH_ADIRS_KEY_CLR` | keypad | P | C |
| `I_OH_NAV_ADIRS_ON_BAT` | lamp | R | C |
| Alignment progress / aligned | no L-var found. Indirect: PFD/ND show flags; ECAM memo "IRS IN ALIGN". Option: read FMGC/MCDU INIT/PROG page (not verified) | | open |

### 2.4 Overhead - FUEL

| Variable | Values | Mode | Conf |
|---|---|---|---|
| `S_OH_FUEL_LEFT_1`, `S_OH_FUEL_LEFT_2`, `S_OH_FUEL_RIGHT_1`, `S_OH_FUEL_RIGHT_2`, `S_OH_FUEL_CENTER_1`, `S_OH_FUEL_CENTER_2` | pump switches 0 OFF, 1 ON | R/W | C |
| `S_OH_FUEL_XFEED` | 0 CLOSED, 1 OPEN | R/W | C |
| `S_OH_FUEL_MODE_SEL` | OffOn (0 MAN, 1 AUTO inferred. Note: in the FBW A32NX docs the junction index is 1-based; not applicable here) | R/W | C name, I meaning |
| `S_OH_FUEL_ACT` | ACT pump (A321 ACT option) | R/W | C (V3-era) |
| Lamps: `I_OH_FUEL_LEFT_1_U/_L` ... `I_OH_FUEL_XFEED_U/_L`, `I_OH_FUEL_MODE_SEL_U/_L` | | R | C name |
| Fuel quantity | stock simvar `FUEL TOTAL QUANTITY WEIGHT` (lb) works (C, msfs-blind-assist). GraphQL: `aircraft.fuel.total.amount.kg` | R | C |

### 2.5 Overhead - HYD

| Variable | Values | Mode | Conf |
|---|---|---|---|
| `S_OH_HYD_ENG_1_PUMP` (GREEN), `S_OH_HYD_ENG_2_PUMP` (YELLOW) | 0 OFF, 1 ON | R/W | C |
| `S_OH_HYD_BLUE_ELEC_PUMP` | OffOn | R/W | C |
| `S_OH_HYD_YELLOW_ELEC_PUMP` | momentary pushbutton (not a switch), lamp `I_OH_HYD_YELLOW_ELEC_PUMP_L` | P | C (V3-era) |
| `S_OH_HYD_PTU` | OffOn (0 OFF, 1 AUTO inferred) | R/W | C |
| `S_OH_HYD_RAT_MAN_ON` (+`_Cover`), `S_OH_HYD_BLUE_PUMP_OVERRIDE` (+`_Cover`), `S_OH_HYD_LMV_GREEN/BLUE/YELLOW` (+`_Cover`) | guarded | R/W | C |
| Lamps `I_OH_HYD_PTU_U/_L`, `I_OH_HYD_ENG_1_PUMP_U/_L`, ... | | R | C name |

### 2.6 Overhead - AIR COND / PNEUMATIC / PRESSURISATION

| Variable | Values | Mode | Conf |
|---|---|---|---|
| `S_OH_PNEUMATIC_PACK_1`, `S_OH_PNEUMATIC_PACK_2` | pack pushbuttons (OffOn; lamps `I_OH_PNEUMATIC_PACK_n_U/_L`) | R/W | C name |
| `S_OH_PNEUMATIC_ENG1_BLEED`, `S_OH_PNEUMATIC_ENG2_BLEED` | OffOn | R/W | C |
| `S_OH_PNEUMATIC_APU_BLEED` | OffOn | R/W | C |
| `S_OH_PNEUMATIC_PACK_FLOW` | selector. Positions LO/NORM/HI, likely 0/1/2 (I) | R/W | C name, I values |
| `S_OH_PNEUMATIC_XBLEED_SELECTOR` | SHUT/AUTO/OPEN, likely 0/1/2 (I) | R/W | C name, I values |
| `S_OH_PNEUMATIC_HOT_AIR` | OffOn | R/W | C |
| `S_OH_PNEUMATIC_RAM_AIR` (+`_Cover`) | | R/W | C |
| `S_OH_PNEUMATIC_PRESS_MODE` | OffOn (AUTO/MAN) | R/W | C |
| `S_OH_PNEUMATIC_PRESS_MAN` | 0 DOWN, 1 MID, 2 UP (held; valve moves while held) | R/W | C |
| `S_OH_PNEUMATIC_DITCHING` (+`_Cover`), `S_OH_PNEUMATIC_BLOWER`, `_EXTRACT`, `_CAB_FANS`, `S_OH_PNEUMATIC_ECON_FLOW` | | R/W | C name |
| `A_OH_PNEUMATIC_COCKPIT_TEMP`, `A_OH_PNEUMATIC_FWD_TEMP`, `A_OH_PNEUMATIC_AFT_TEMP`, `A_OH_PNEUMATIC_LDG_ELEV`, `A_OH_PNEUMATIC_CARGO_AFT_TEMP` | knobs 0.0-1.0 | R/W | C name, I values |
| Lamps: `I_OH_PNEUMATIC_ENG1_BLEED_U/_L`, `..PRESS_MODE_U/_L` (fires when manual), etc. | | R | C |

### 2.7 Overhead - ANTI-ICE / PROBE

| Variable | Values | Mode | Conf |
|---|---|---|---|
| `S_OH_PNEUMATIC_WING_ANTI_ICE`, `S_OH_PNEUMATIC_ENG1_ANTI_ICE`, `S_OH_PNEUMATIC_ENG2_ANTI_ICE` | OffOn | R/W | C |
| `S_OH_PROBE_HEAT` | OffOn (a mapping uses < 1 = off, so AUTO=0 vs ON=1: in the real aircraft the switch is AUTO/ON; the semantics of 0 vs 1 are **unverified**) | R/W | C name, I semantics |
| Lamps `I_OH_PNEUMATIC_WING_ANTI_ICE_U/_L`, `I_OH_PROBE_HEAT_U/_L`, ... | | R | C |

### 2.8 Overhead - EXTERIOR LIGHTS (all confirmed with values by [HubHop lights page](https://hubhop.mobiflight.com/aircraft/msfs/fenixsim/a320/lights/))

| Variable | Values | Conf |
|---|---|---|
| `S_OH_EXT_LT_STROBE` | 0 OFF, 1 AUTO, 2 ON | C |
| `S_OH_EXT_LT_BEACON` | 0 OFF, 1 ON | C |
| `S_OH_EXT_LT_WING` | 0 OFF, 1 ON | C |
| `S_OH_EXT_LT_NAV_LOGO` | 0 OFF, 1 position 1, 2 position 2 (real NAV&LOGO 1/2) | C |
| `S_OH_EXT_LT_RWY_TURNOFF` | 0 OFF, 1 ON | C |
| `S_OH_EXT_LT_LANDING_L`, `S_OH_EXT_LT_LANDING_R` | 0 RETRACT, 1 OFF, 2 ON (`_BOTH` is a combined var; HubHop writes the same value to L/R/BOTH) | C |
| `S_OH_EXT_LT_NOSE` | 0 OFF, 1 TAXI, 2 T.O. | C |
| Event `FENIX_LIGHTS_LANDING_TOGGLE` | HubHop lists this as the only non-L-var; not needed | C |

### 2.9 Overhead - INTERIOR LIGHTS, SIGNS, MISC

| Variable | Values | Mode | Conf |
|---|---|---|---|
| `S_OH_INT_LT_DOME` | 0 OFF, 1 DIM, 2 BRT | R/W | C |
| `S_OH_IN_LT_ANN_LT` | 0 DIM, 1 BRT, 2 TEST | R/W | C |
| `S_OH_IN_LT_ICE` | 0/1 (ice indicator & ... light) | R/W | C |
| `S_OH_INT_LT_EMER` | EMER EXIT LT: 0 OFF, 1 ARM, 2 ON (from a V3-era label list: Off/Arm/On; numeric order **I**). Lamp `I_OH_INT_LT_EMER_OFF` | R/W | C name, I order |
| `S_OH_SIGNS` | SEAT BELTS sw: 0/1. State readback: `B_INT_CFSBLT` 0/1 | R/W | C |
| `S_OH_SIGNS_SMOKING` (write) / `S_OH_SIGNS_SMOKING_STATE`; HubHop output also lists `S_OH_SIGNS_NO_SMOKING` | NO SMOKING / portable devices: 3-pos 0 OFF, 1 AUTO, 2 ON (V3-era measured) | R/W | C (names differ between sources; verify which is write vs state) |
| `A_OH_LIGHTING_OVD` | overhead integral 0-1 | R/W | C |
| `A_OH_LIGHTING_READING_CAPT/_FO` | 0-1 | R/W | C |
| `A_MIP_LIGHTING_FLOOD_MAIN`, `A_MIP_LIGHTING_FLOOD_PEDESTAL`, `A_MIP_LIGHTING_MAP_L/R`, `A_PED_LIGHTING_PEDESTAL`, `A_FCU_LIGHTING`, `A_FCU_LIGHTING_TEXT`, `A_DISPLAY_BRIGHTNESS_{CO,FO,CI,FI,CI_OUTER,FI_OUTER,ECAM_U,ECAM_L}` | brightness 0-1 (HubHop uses 0.05 steps) | R/W | C |
| `S_MIP_LIGHT_CONSOLEFLOOR_CAPT/_FO` | 0 OFF, 1 DIM, 2 BRT | R/W | C |
| `S_OH_CALLS_MECH/_ALL/_FWD/_AFT`, `S_OH_CALLS_EMER` (+`_Cover`) | buttons (momentary) | P | C |
| `S_OH_RCRD_GND_CTL` (CVR GND CTL, lamp `I_OH_RCRD_GND_CTL_L`), `S_OH_RCRD_ERASE`, `S_OH_RCRD_TEST` | | R/W/P | C name |
| `S_OH_GPWS_SYS`, `S_OH_GPWS_TERR`, `S_OH_GPWS_LDG_FLAP3`, `S_OH_GPWS_GS_MODE`, `S_OH_GPWS_FLAP_MODE` | switches (lamps `I_OH_GPWS_*_U/_L`) | R/W | C |
| `S_OH_OXYGEN_CREW_OXYGEN` (lamp `I_OH_OXYGEN_CREW_OXYGEN_L`), `S_OH_OXYGEN_HIGH_ALT` (+Cover), `S_OH_OXYGEN_MASK_MAN_ON` (+Cover), `S_OH_OXYGEN_TMR_RESET` | | R/W | C |
| `S_OH_EVAC_COMMAND` (+Cover), `S_OH_EVAC_HORN_SHUTOFF`, `S_OH_EVAC_CAPT_PURSER` | | R/W | C name |
| `S_OH_COCKPIT_DOOR_VIDEO`, `S_PED_COCKPIT_DOOR_VIDEO`, `S_PED_COCKPIT_DOOR` (lock selector, not built in the reference tool) | | | C name |
| `S_COCKPIT_DOOR` | 0 closed, 1 open (physical door) | R/W | C |
| `S_OH_ENG_MANSTART_1/_2` (+`_Cover`), `S_OH_ENG_N1_MODE_1/_2` (+`_Cover`) | MAN START, N1 MODE (IAE only) | R/W | C |
| `S_OH_FIRE_ENG1_BUTTON/_ENG2_BUTTON` (+`_Cover`), `S_OH_FIRE_ENGn_TEST`, `S_OH_FIRE_ENGn_AGENT1/2` | fire panel | P | C |

### 2.10 Engines (pedestal)

| Variable | Values | Conf |
|---|---|---|
| `S_ENG_MASTER_1`, `S_ENG_MASTER_2` | 0 OFF, 1 ON (sw) | C name, I values |
| `S_ENG_MODE` | CRANK / NORM / IGN-START. A user mapping says "2 = starter engaged (IGN/START)"; so 0 CRANK, 1 NORM, 2 IGN START is the likely order | C name, I order (partly supported) |
| `I_ENG_FIRE_1`, `I_ENG_FIRE_2`, `I_ENG_FAULT_1`, `I_ENG_FAULT_2` | lamps | C |
| Thrust levers: `A_FC_THROTTLE_LEFT_INPUT`, `A_FC_THROTTLE_RIGHT_INPUT`, `A_FC_THROTTLE_BOTH_INPUT` (writes both) | detent state: **1 REVERSE, 2 IDLE, 3 CLB, 4 FLX/MCT, 5 TOGA** (V3-era, measured; reads discrete detent; precise intermediate positions may exist as continuous) | C-meaning |
| `S_FC_THR_INST_DISCONNECT1/2` | A/THR instinctive disconnect | P | C |
| Engine N1/N2/EGT/FF (Fenix model) | exist (GraphQL `aircraft.engines.{1,2}.*`, `ff.kg`) but **L-var names not in my sources**. Stock simvars are a generic model. | open |

### 2.11 Pedestal / MIP controls

| Variable | Values | Mode | Conf |
|---|---|---|---|
| `S_MIP_PARKING_BRAKE` | 0 OFF, 1 SET (also state) | R/W | C |
| `S_FC_FLAPS_LEVER` | detents 0 UP, 1 (CONF 1), 2, 3, 4 FULL. It writes `S_FC_FLAPS` (indicator of the lever position) | W / R via `S_FC_FLAPS` | C (V3-era). YourControls (V1-era) lists only `S_FC_FLAPS` and `S_FC_FLAPS_LATCH` |
| `A_FC_SPEEDBRAKE` | **as reported by msfs-blind-assist: 0 ARMED, 1 retracted/disarmed, 2 half, 3 full.** Verify: this ordering is surprising | R/W | C name, I values |
| `S_MIP_GEAR` | gear lever, Up/Down (0/1 order unverified) | R/W | C name, I order |
| `S_HYD_GRAVITY_GEAR_EXTEND` | 0 stowed, up to 3 extended (crank, 0.05 steps) | R/W | C |
| `S_MIP_AUTOBRAKE_LO`, `_MED`, `_MAX` | momentary buttons; lamps `I_MIP_AUTOBRAKE_LO_U/_L`, `..MED..`, `..MAX..` (L = ON light, U = DECEL) | P / R | C |
| `S_MIP_BRAKE_FAN` | OffOn (lamp `I_MIP_BRAKE_FAN_U/_L`) | R/W | C |
| `S_FC_MIP_ANTI_SKID` | NWS/anti-skid sw | R/W | C |
| Gear lights: `I_MIP_GEAR_1_L/_U`, `I_MIP_GEAR_2_...`, `I_MIP_GEAR_3_...`, `I_MIP_GEAR_RED` | **`_L` = green DOWN-AND-LOCKED (measured), `_U` = red UNLK (inferred)** | R | C |
| Stock `GEAR HANDLE POSITION`/`GEAR POSITION` may not follow Fenix | open | | G |
| `S_XPDR_MODE` (STBY/TA/TA-RA), `S_XPDR_OPERATION` (STBY/AUTO/ON), `S_XPDR_ATC` (ATC1/2), `S_XPDR_ALTREPORTING`, `S_XPDR_IDENT`, `S_TCAS_RANGE` (THRT/ALL/ABV/BLW), `S_TCAS_HORIZONTAL_RANGE` | transponder panel. Value order for XPDR_MODE: label order STBY/TA/TA-RA, so 0/1/2 (I) | R/W | C name, I values |
| `N_FREQ_XPDR_SELECTED`, `N_FREQ_STANDBY_XPDR_SELECTED` (squawk, 4 digits) | read. Event `XPNDR_SET` also used | R | C |
| `S_PED_ATC_0..9`, `S_PED_ATC_CLR` | keypad | P | C |
| `S_WR_SYS` (1/OFF/2), `S_WR_PRED_WS` (OFF/AUTO), `S_WR_MODE` (0 WX, 1 WX+T, 2 TURB, 3 MAP), `S_WR_MULTISCAN`, `S_WR_GCS`, `A_WR_TILT` (-15..+15), `A_WR_GAIN` (-5..+4) | weather radar | R/W | C name, C values for MODE |
| `S_FC_RUDDER_TRIM` (0 left, 1 centre, 2 right; spring) , `S_FC_RUDDER_TRIM_RESET` | | P | C |
| Elevator trim: raw L-var read back as `MON_ElevatorTrim` (thousandths of a degree); name of writable var not in sources. `A_FC_ELEVATOR_TRIM`, `N_FC_ELEVATOR_TRIM`, `B_FC_ELEVATOR_TRIM_MOTOR_POWER` exist in YourControls | | | C names |
| `S_FC_CAPT_INST_DISCONNECT`, `S_FC_FO_INST_DISCONNECT` | AP disconnect buttons | P | C |
| `N_FC_BRAKE_LEFT_CAPT`..., `N_FC_SIDESTICK_*`, `N_FC_CAPT_TILLER` | analog inputs | R | C name |
| ECAM control panel: `S_ECAM_TO` (T.O. CONFIG, level-triggered, release afterwards), `S_ECAM_EMER_CANCEL` (+Cover), `S_ECAM_ENGINE/BLEED/CAB_PRESS/ELEC/HYD/FUEL/APU/COND/DOOR/WHEEL/FCTL`, `S_ECAM_ALL`, `S_ECAM_CLR_LEFT`, `S_ECAM_CLR_RIGHT`, `S_ECAM_STATUS`, `S_ECAM_RCL` | pushbuttons | P | C |
| ECAM key lamps: `I_ECAM_ENGINE`, ... `I_ECAM_STATUS`, `I_ECAM_CLR_LEFT/RIGHT`, `I_ECAM_EMER_CANCEL` (an indicator even though labelled button) | | R | C |

### 2.12 Glareshield - FCU / EFIS

| Variable | Meaning | Mode | Conf |
|---|---|---|---|
| `S_FCU_AP1`, `S_FCU_AP2` | AP buttons (pulse). HubHop code `(L:S_FCU_AP1) ++ (>L:S_FCU_AP1)` shows counter style | P | C |
| `S_FCU_ATHR`, `S_FCU_LOC`, `S_FCU_APPR`, `S_FCU_EXPED` | buttons | P | C |
| `S_FCU_SPD_MACH`, `S_FCU_HDGVS_TRKFPA`, `S_FCU_METRIC_ALT` | | P | C |
| `S_FCU_SPEED`, `S_FCU_HEADING`, `S_FCU_ALTITUDE`, `S_FCU_VERTICAL_SPEED` | knob push/pull. **Pull = counter +1, Push = counter -1** per HubHop. msfs-blind-assist uses `..._PUSH` / `..._PULL` names (those are its keys, not necessarily L-vars) | C | |
| `E_FCU_SPEED`, `E_FCU_HEADING`, `E_FCU_ALTITUDE`, `E_FCU_VS` | rotary encoder counters (+1/-1 per detent) | C | |
| `S_FCU_ALTITUDE_SCALE` | 0 = 100 ft, 1 = 1000 ft (HubHop has "scale 100/1000/toggle") | W | C |
| `I_FCU_AP1`, `I_FCU_AP2`, `I_FCU_ATHR`, `I_FCU_LOC`, `I_FCU_APPR`, `I_FCU_EXPED` | lamps >0.5 = on | R | C |
| `I_FCU_SPEED_MANAGED`, `I_FCU_HEADING_MANAGED`, `I_FCU_ALTITUDE_MANAGED` | 0 selected, 1 managed (the dot) | R | C |
| `I_FCU_MACH_MODE` / `B_FCU_SPEED_MACH` | 0 speed, 1 mach | R | C |
| `I_FCU_TRACK_FPA_MODE` / `B_FCU_TRACK_FPA_MODE` | 0 HDG/VS, 1 TRK/FPA | R | C |
| `N_FCU_SPEED`, `N_FCU_HEADING`, `N_FCU_ALTITUDE`, `N_FCU_VS` | displayed values. Some Fenix variables for AP values are reported "inaccessible" in early (V1) AAO threads; V3-era HubHop and msfs-blind-assist read them successfully. Use `_READOUT` twins if fresh read matters | R | C |
| `B_FCU_SPEED_DASHED`, `B_FCU_HEADING_DASHED`, `B_FCU_VERTICALSPEED_DASHED` | 1 = dashes (managed). For VS: 1 = V/S managed/not selected | R | C |
| `B_FCU_POWER` | FCU powered | R | C |
| `S_FCU_EFIS1_*` / `S_FCU_EFIS2_*` (1 = captain/left, 2 = FO/right): `_FD`, `_LS`, `_CSTR`, `_WPT`, `_VORD`, `_NDB`, `_ARPT`, `_ND_MODE` (0 LS,1 VOR,2 NAV,3 ARC,4 PLAN), `_ND_ZOOM` (range steps 10..320), `_NAV1`, `_NAV2`, `_BARO_MODE` (0 inHg, 1 hPa), `_BARO_STD` (counter) , `E_FCU_EFISn_BARO` (knob counter) | | P / W / C | C |
| Baro STD/QNH: counter `S_FCU_EFISn_BARO_STD`; **PULL = STD (+1), PUSH = QNH (-1)**; read state from `I_FCU_EFISn_QNH` (0 = STD, 1 = QNH). Do not read the counter | | | C |
| `N_FCU_EFISn_BARO_HPA`, `N_FCU_EFISn_BARO_INCH` | baro readout | R | C |
| `I_FCU_EFIS1_FD`, `I_FCU_EFIS1_LS` (button on-lights, not faults), `I_FCU_EFISn_WPT/VORD/NDB/CSTR/ARPT` | | R | C |
| After landing cleanup of the EFIS panels (used by the A32x flow, all UNVERIFIED live): buttons `S_FCU_EFISn_FD/LS/CSTR/WPT/VORD/NDB/ARPT` are press counters (one click = +2, state from the lamp `I_FCU_EFISn_<same>`, lit > 0.5); `I_FCU_EFIS2_FD/LS` names follow the EFIS 1 pattern. ADF/VOR selectors `S_FCU_EFISn_NAV1/NAV2`: 3 positions VOR / OFF / ADF as on the real panel; the flow writes the middle value (1) for OFF, the real values are to be probed | | P / R | U |
| `S_MIP_AUTOLAND_CAPT/FO` + `I_MIP_AUTOLAND_CAPT/FO` | AUTOLAND lamp | P/R | C |
| `S_MIP_MASTER_WARNING_CAPT/FO`, `S_MIP_MASTER_CAUTION_CAPT/FO` (pushbuttons), lamps `I_MIP_MASTER_WARNING_CAPT/FO` (0 off, **lit reads 2 on V3**; accept any non-zero), `I_MIP_MASTER_CAUTION_CAPT/FO` (lit reads 1) | | P/R | C |
| `S_MIP_CHRONO_CAPT/FO`, clock: `S_MIP_CLOCK_CHR/RST/ET/UTC/SET`, `E_MIP_CLOCK_SET`, `N_MIP_CLOCK_CHRONO`, `N_MIP_CLOCK_ELAPSED` | | | C name |
| ISFD: `S_MIP_ISFD_PLUS/MINUS/BUGS/LS/RST`, `E_MIP_ISFD_BARO`, `N_MIP_ISFD_*`, `B_MIP_ISFD_*` | | | C name |

### 2.13 Radios, audio, misc

| Variable | Notes | Conf |
|---|---|---|
| `S_PED_RMP{1,2,3}_{VHF1,VHF2,VHF3,HF1,HF2,AM,NAV,VOR,ILS,MLS,ADF,BFO,POWER,XFER}`, `E_PED_RMPn_OUTER`/`_INNER` (MHz / kHz knobs, counters) | RMP. HubHop reports ~481 radio presets | C |
| `N_PED_RMP1_ACTIVE`, `N_PED_RMP1_STDBY` (RMP1-3) | **frequency in kHz**, e.g. 132475 = 132.475 MHz | C |
| ACP: `S_ASP_*` (ASP1), `S_ASP2_*`, `S_ASP3_*`: `_VHF_1/2/3_SEND`, `_HF_1/2_SEND`, `_INT_SEND`, `_CAB_SEND`, `_PA_SEND`, `_REC_LATCH`, `A_ASP_*_VOLUME` | the data service lists only CAB and PA ACP datarefs, lights must be read via SimConnect | C |
| One user warning: `FNX320_INPUT_KNOB_PUSHPULL_E_PED_RMP1_INNER_KNOB` appears to be a FCU HDG/SPD push-pull state, not an RMP var | I-level, from [AVSIM](https://www.avsim.com/forums/topic/700472-frequency-tuning-aao-fenix/) snippet |
| `COM RECEIVE:3` follows VHF2 latch (stock simvar) | C |
| `S_EFB_VISIBLE_CAPT/FO`, `S_EFB_CHARGING_CABLE_*` | | C |
| Config/variant L-vars: `N_CONFIG_AIRCRAFT_TYPE` (**1 A318, 2 A319, 3 A320, 4 A321**), `N_CONFIG_ENGINETYPE`, `N_CONFIG_ACT_COUNT`, `B_CONFIG_STDBY`, `B_CONFIG_DCDU`, `B_CONFIG_IS_NEO`, `B_CONFIG_ADIRS`, `B_CONFIG_CARGOMEAT` | airframe detection. An unwritten L-var reads 0, which is real for most, so treat type==0 as "not yet initialised" | C |
| Doors (L-var): `A320_door_0` .. `A320_door_3` | passenger door state (V1-era BetterBravoLights). Cargo doors not exposed | C (old) |
| Doors (GraphQL V3): `doors.control.<key>` e.g. `doors.control.d1l` | **Armed 0, Disarmed 1, Open 2** (doors refuse to move above 100 ft AGL). Renamed in V3 from `doors.entry.*` | C |
| Circuit breakers: ~250 `CB_*` L-vars | | C (names in YourControls) |

---

## 3. ECAM, warnings, FMA, speeds - what is readable

| Need | Finding | Conf |
|---|---|---|
| Master warning / caution | L-vars `I_MIP_MASTER_WARNING_CAPT/FO`, `I_MIP_MASTER_CAUTION_CAPT/FO` (non-zero = lit). | C |
| "T.O. CONFIG NORMAL" | **No dedicated status variable.** Reference tool presses `S_ECAM_TO` (pulse 2-5 s, level-triggered, release afterwards) and judges the result from fresh reads of the master warning and caution lamps: both dark after a delay = normal (delay ~ V3-measured plus 1 s). Rule FNX-4: never use cached 1 Hz lamp values or pre-press baselines. Fenix V3 rebuilt the FWC; timing after updates is flagged "unverified" by that tool. | C (method) |
| ECAM memos / warnings list | Not in L-vars. Only via the gRPC channel (E/WD "entries" stream) which is private/unstable. Keys `I_ECAM_*` show page-key lamps only (e.g. lit STATUS key = status page available, CLR lamp = something to clear). | C |
| ECAM status page lamp | `I_ECAM_STATUS` | C |
| FMA modes | **No L-var for FMA text found.** msfs-blind-assist reads FMA from the gRPC PFD stream (16 slots; columns Thrust, Vertical, Lateral, Approach, Engagement); not usable by us without reverse engineering. **Proxy states available**: `I_FCU_AP1/AP2/ATHR/LOC/APPR/EXPED` lamps, managed dots, `A_FC_THROTTLE_*_INPUT` (lever detent), `S_FC_FLAPS`, stock simvars `AUTOPILOT MASTER`, `AUTOPILOT FLIGHT DIRECTOR ACTIVE`, `AUTOPILOT AIRSPEED HOLD`, `AUTOPILOT ALTITUDE LOCK`, `AUTOPILOT NAV1 LOCK`, `AUTOPILOT APPROACH ACTIVE` (G: whether Fenix drives these is unverified), `SIM ON GROUND`, `RADIO HEIGHT`. Callouts such as "SRS/RWY/MAN FLX" cannot be read directly. | C that none found |
| V1 / VR / V2 | `N_MISC_PERF_TO_V1`, `N_MISC_PERF_TO_VR`, `N_MISC_PERF_TO_V2` (V3-era docs, "take-off speeds"). 0 when not entered (I). An older route is FenixQuartz (memory reads, **not fed by V3**). | C name |
| Flex temp, TO flaps/THS, CG | Not found as L-vars. They exist on the MCDU PERF page; read through the MCDU display subscription (see 4) | I |
| VAPP, green dot, S/F speeds, VLS | Only on PFD speed tape (gRPC channel fields shown by msfs-blind-assist: speed tape rows, speed target field 113.4/113.9). No L-var found. Compute ourselves from weight (we do this for 737) or read the MCDU APPR page | C that none found |
| Flap position | `S_FC_FLAPS` (indicator of lever detent). Actual surface position not an L-var found (stock `TRAILING EDGE FLAPS LEFT PERCENT` is G) | C/G |
| Spoilers armed | `A_FC_SPEEDBRAKE` (see warning above) | I |
| ECAM engine page data | not in L-vars found | open |

---

## 4. MCDU - read and operate

**Keys (write)**. Two working routes exist:
1. L-var writes `S_CDU1_KEY_<key>` / `S_CDU2_KEY_<key>` (pulse 1 then 0). Names are in the YourControls list and HubHop (313 MCDU presets). Keys: `LSK1L..LSK6L`, `LSK1R..LSK6R`, `DIR`, `PROG`, `PERF`, `INIT`, `DATA`, `FPLN`, `RAD_NAV`, `FUEL_PRED`, `SEC_FPLN`, `ATC_COM`, `MENU`, `AIRPORT`, `OVFLY`, `CLEAR`, `ARROW_LEFT/RIGHT/UP/DOWN`, `KEY_0..KEY_9`, `KEY_A..KEY_Z`, `KEY_DOT`, `KEY_MINUS`, `KEY_SLASH`, `KEY_SPACE`, `BRIGHTNESS_UP/DOWN`, plus `N_CDU1_BRIGHTNESS`. (`S_CDU1_KEY_CLEAR_LINE` appears commented out in the old yaml; PGUP/PGDN are DCDU-only in the sources, MCDU uses arrows.) Confidence C.
2. GraphQL write to `system.switches.S_CDU{n}_KEY_<key>`: value 1, then 0 after ~50 ms (msfs-blind-assist, V3). Confidence C. Use `127.0.0.1`, not `localhost` (service is IPv4-only, `::1` refusal costs ~2 s per new connection). Pooled HTTP key connection drops after ~1 minute idle.

**Screen (read)**:
- WebSocket `ws://127.0.0.1:8083/graphql`, protocol `graphql-transport-ws`. One subscription carrying `aircraft.mcdu1.display` and `aircraft.mcdu2.display`. Both screens are delivered on subscribe and then only on change. The server pings every 15 s, the client must reply `pong`. Payload is an XML-ish text with colour/size codes (cyan + large = selected option, `*` marker logic; "unknown format code makes the display untrusted"). No separate failure dataref. Confidence C for the existence/mechanism (two independent mentions: [PR #296](https://github.com/oasis1701/msfs-blind-assist/pull/296), [AVSIM thread via search](https://www.avsim.com/forums/topic/692786-flight-pad-fmc-server/)), **the exact query text and the XML schema are not in any source I could fetch.** Must be captured live.
- Fenix also offers a built-in **web MCDU** at `http://localhost:8083/` available via the external EFB ([Fenix support](https://support.fenixsim.com/hc/en-us/articles/12458461738255-How-to-change-the-EFB-background-image-and-access-the-WEB-MCDU), page 403 to my fetcher, title/search snippet only). Reading that page's network traffic (WS frames) in a browser's dev tools is the easiest way to learn the schema.
- Also: MCDU fault lamps `I_CDU1_FAIL`, `I_CDU2_FAIL` (V3 doc), `I_CDU1_FM/FM1/FM2/IND/MCDU_MENU/RDY` (commented out in old yaml).
- Reading **V1/VR/V2** should not need the MCDU: use `N_MISC_PERF_TO_V1/VR/V2`. Flex temp/THS/FLAPS config: parse the PERF TAKE OFF page text from the display subscription after navigating there (we would have to press `S_CDU1_KEY_PERF` - this changes what the pilot sees; flag to user) - or ask the human to read it out. This is a design decision.

Other known third-party MCDU approaches (all read the same GraphQL feed or L-vars): [FenixQuartz](https://github.com/Fragtality/FenixQuartz) (memory reads of displays, MSFS 2020 era, link 404 at research time, said to be "not fed" by V3 per msfs-blind-assist), remote MCDU apps on [flightsim.to](https://flightsim.to/file/53052/remote-mcdu-for-the-fenix-a320) and WinWing/SimAppPro MCDU support.

---

## 5. Ground equipment (GPU, chocks, doors, pushback)

- No L-var found for GPU/chocks/pushback. The Fenix EFB (web app at `http://127.0.0.1:8083/?target=external#/efb`) handles ground services through the same GraphQL gateway. The EXT PWR **availability** is the `I_OH_ELEC_EXT_PWR_U` lamp (AVAIL): a GPU connected via EFB/GSX makes that light come on (I, not measured).
- Doors in V3: `doors.control.<key>` datarefs (0/1/2 as above); cargo doors Bool, gated by `fenix.doors.cargo.{fwd,aft}.movement`. Names of keys beyond `d1l` are not in my sources (open).
- Stock `SIM ON GROUND`, `GROUND VELOCITY`, `BRAKE PARKING POSITION` available (G for Fenix coupling; the Fenix parking brake is `S_MIP_PARKING_BRAKE`).
- Cabin crew in V3: FAP (flight attendant panel) via GraphQL `fap { pram { ... } }` and `aircraft.communication.cids.cabinReady` (writes only valid when `cabinReady.available` is true). Useful for a "cabin ready" integration but undocumented.

---

## 6. MSFS 2024 specifics and things that break external tools

| Item | Detail | Source |
|---|---|---|
| V3 supports MSFS 2024 | Yes, same release. (V2 also ran on 2024 since ~Nov 2024 per a Fenix blog, page not readable) | [msfsaddons](https://msfsaddons.com/2026/10/21/fenix-a320-version-3-is-out-now-with-rebuilt-vnav-ecam-and-a-virtual-cabin-crew/) |
| Unwritten L-var reads 0 | A SimConnect read of a not-yet-set L-var returns 0. Don't assume 0 = off before the aircraft has initialised. Wait until `N_CONFIG_AIRCRAFT_TYPE` is 1..4. | msfs-blind-assist docs |
| Delayed L-var availability | FSUIPC users: LVARs appear with a delay after aircraft load; Fenix has thousands (FSUIPC's old 2044 limit was exceeded). In a SimConnect client, request vars on demand | [simFlight](https://forum.simflight.com/topic/97132-missing-lvar-after-3066-lvars-loaded-) snippet |
| Some COM L-vars read 0.000000 in 2024 (user report) | unspecific, V1-era | search snippet [AVSIM](https://www.avsim.com/forums/topic/622609-fenix-a320-support-not-working-for-me/) |
| WASM required for calculator writes | MobiFlight WASM module (or our own WASM) | msfs-blind-assist |
| V3 changes: renamed GraphQL datarefs (`doors.entry.*` -> `doors.control.*`; `system.config.Units.Weight` removed; use settings API `weight_unit`), `FNX2PLD_*` L-vars removed, `aircraft.engines.{1,2}.vibration.n1` empty, `S_HYD_GRAVITY_GEAR_EXTEND_ROTATION` removed, `LDC_GEAR` memo renamed. `B_ELEC_BUS_POWER_DC_SERVICE` spelling fixed. | msfs-blind-assist docs |
| V3 patch cadence | builds 3.0.0.7426 -> 7613 -> 7852 -> 8283 in ~2 months. Field-number-based gRPC reading breaks on each; L-vars proved stable | msfs-blind-assist |
| Fenix camera/view indices changed v2 -> v3 (cockpit view list) | only matters for screenshot-based tools | msfs-blind-assist |
| GraphQL `dataRefs` subscription does not stream every value | e.g. `aircraft.engines.n.n2` sent once; poll with a batched query at ~1 Hz | msfs-blind-assist FNX-10 |
| Settings write lag | `setSetting` read-back can return old value for ~2 s | FNX-13 |
| Standard events don't work | see 1.3 | |
| Keybinds | Fenix: "not every control binding affects the A32X due to its externalised architecture" | Fenix support snippet |
| EULA 6.5 | software is for non-commercial home use; no statement about third-party tools; Fenix gives no support for AAO/SPAD.next etc. | [MSFS forum](https://forums.flightsimulator.com/t/fenix-a320-read-t-cs-before-buying-may-not-work-with-many-third-party-hardware-accessories/519672?page=2), Fenix support snippet |

---

## 7. Open-source tools / lists and licences

| Resource | What it gives | Licence / caveat |
|---|---|---|
| [HubHop (MobiFlight) - FenixSim A320](https://hubhop.mobiflight.com/aircraft/msfs/fenixsim/a320/) | 2,287 presets in 31 categories (ADIRS 72, Air Cond 39, Anti-ice 14, APU 3, Autopilot 74, ECAM 52, EFIS 119, Electrical 364, Engines 33, Fuel 25, Gear 40, Hydraulic 19, Lights 124, MCDU 313, Radio 481, ...). Inputs (calculator code) and Outputs (read code). Sub-pages `/lights/`, `/autopilot/`, etc. Presets also downloadable through the MobiFlight Connector. | Page states no licence; credits individual contributors; Terms of Service linked but not summarised. Names/values are facts; copying large preset text wholesale is not advisable. Use as a **reference to verify names**, then write our own table. |
| [YourControls config for Fenix A320](https://github.com/D1ngtalk/Yourcontrols-config-for-Fenixsim-A320) | Exhaustive name list (5270-line yaml, 250 CBs). V1-era, so names may be stale. | No licence seen in fetched view (assume all rights reserved). Use for name cross-checking only. |
| [msfs-blind-assist](https://github.com/oasis1701/msfs-blind-assist) (C#, **GPL-3.0**) | V3-era definitions `MSFSBlindAssist/Aircraft/FenixA320Definition*.cs`, `docs/a32nx.md`, `.claude/rules/*.md`. Best source of value meanings and quirks. Same licence as ours (GPL-3.0), so reading and adapting code is licence-compatible; still attribute and do not copy blindly. | GPL-3.0 |
| [Virtual Captain](https://github.com/andrearossinisolutions/virtual-captain) | Read-only SimConnect, Fenix A320 callouts and checklist. Source is private (releases only). | Non-commercial use only without modification. No help for us. |
| [BetterBravoLights issues #73/#48](https://github.com/RoystonS/BetterBravoLights/issues/73) | Annunciator mapping suggestions using `I_MIP_*`, `I_FCU_*`, `I_OH_FIRE_*`, `S_MIP_PARKING_BRAKE`, `L:S_ENG_MODE`, battery volts | repo licence not checked |
| [FenixQuartz](https://github.com/Fragtality/FenixQuartz) | Memory reader exporting display values (FCU, XPDR, RMP, baro, V-speeds) to FSUIPC/L-vars. Risky (process memory), V3 does not feed it | link returned 404 at research time |
| [FSUIPC offsets thread](https://forums.flightsimulator.com/t/fsuipc-offsets-for-fenix-a320/629175) | Fenix support cannot provide an FSUIPC offset list | n/a |
| AAO / SPAD.neXt / MobiFlight profiles on flightsim.to (`affiliation/fenix-simulations-a320`) | Ready-made scripts, e.g. [FCU and lighting RPN scripts](https://flightsim.to/file/33912/fenix-a320-fcu-and-lighting-rpn-scripts) (403 to my fetcher), Stream Deck packs | per-pack licence |
| Fenix support: [Example of How to Bind Switches...](https://support.fenixsim.com/hc/en-us/articles/12466468901135-Example-of-How-to-Bind-Switches-Knobs-and-Buttons-on-FenixSim-Aircraft-to-External-Hardware) | Official statement that L-vars can be used. Mentions an XML file shipped with the aircraft (forum post names `fnx320_interior.xml`) that lists L-var names. **Best authoritative name source for us: grep the installed package.** | support page returned 403 to my fetcher |
| Fenix "SDK"/official API | **None found.** Gateway on 8083 and gRPC on 18083 are internal. | |

Reuse position: variable names are facts; we write our own mapping table, citing sources in comments, and validate every name via a live dump (the one thing no source can replace). msfs-blind-assist being GPL-3.0 like us makes reading its code safe.

---

## 8. Recommended approach for Virtual Crew (suggestion only)

1. Read state with SimConnect `L:` data definitions, polled by name on demand (avoid subscribing to all 2,000+). Gate on `N_CONFIG_AIRCRAFT_TYPE` in 1..4, then `S_OH_ELEC_BAT1` etc.
2. Write with a **single calculator string per action** through whatever calculator path we already have (same class as MobiFlight WASM), using the patterns: absolute `N (>L:S_xxx)` for position switches; pulse for momentary buttons (two calculator calls 200 ms apart; a same-frame `1 (>L:X) 0 (>L:X)` does not register); relative `(L:E_xxx) ++ (>L:E_xxx)` for counters. Verify by read-back and treat the read-back as truth.
3. For T.O. CONFIG, press `S_ECAM_TO`, wait, check master warning/caution lamps, release.
4. For MCDU data/keys use the 8083 GraphQL gateway (127.0.0.1), after capturing the exact query via browser dev tools on the web MCDU. Treat as optional/enhanced feature.
5. Avoid the 18083 gRPC channel (undocumented, per-build field numbers).
6. Add a "Fenix profile version" check: log build and warn when unknown (V3 builds change monthly).

---

## 9. Open questions (only a live dump can answer)

1. Does a plain SimConnect `L:` data-definition write (no WASM) move Fenix V3 switches in MSFS 2024? Does it require the calculator path? Does the Fenix WASM expose its own execute-calculator hook (the "calculator-path probe" since 2026-11-19)?
2. Exact value order of: `S_ENG_MODE`, `S_ENG_MASTER_n`, `S_MIP_GEAR`, `S_OH_PNEUMATIC_PACK_FLOW`, `S_OH_PNEUMATIC_XBLEED_SELECTOR`, `S_OH_FUEL_MODE_SEL`, `S_OH_ELEC_AC_ESS_FEED`, `S_OH_HYD_PTU`, `S_OH_PROBE_HEAT`, `S_OH_INT_LT_EMER`, `S_XPDR_MODE`, `S_OH_SIGNS` / `S_OH_SIGNS_SMOKING` (write vs `_STATE` naming), `A_FC_SPEEDBRAKE` (0 = armed?), `S_FC_FLAPS_LEVER` vs `S_FC_FLAPS`.
3. Do `I_OH_*_U` / `_L` map as U = FAULT / L = OFF/ON legend on each panel? (FNX-7 says do not assume.)
4. Which Fenix engine N1/N2/EGT/FF L-vars exist (names)? Is stock `GENERAL ENG COMBUSTION`/`TURB ENG N1` usable for "engine running"? What about `APU PCT RPM`?
5. Is there any L-var for: ADIRS alignment state, FMA text, ECAM memo lines, T.O. CONFIG state, GPU connected, chocks, pushback, flex temp, VAPP, green-dot speed? (Search found none.)
6. Do `N_MISC_PERF_TO_V1/VR/V2` read 0 until entered, and do they update from the MCDU PERF page or only after takeoff data is committed?
7. GraphQL: exact subscription document for MCDU display, payload format (XML? colour codes), key write mutation names (`writeInt` kind), how to authenticate (none seen), whether it listens only while the EFB is open. Capture from the Fenix web MCDU at `http://localhost:8083/`.
8. Which stock simvars does the Fenix keep in sync (AP master, FD, throttle, flaps %, gear position, spoilers, parking brake, autobrake, transponder code, COM frequencies, `KOHLSMAN SETTING MB`, `AUTOPILOT ALTITUDE LOCK VAR`) and which are stale?
9. L-var list stability between V2 and V3 and between 3.0.0.x builds; list of V3 renames beyond those in section 6.
10. Does `fnx320_interior.xml` (or similar) in the Fenix package give the authoritative list? Path inside `Community`/`fenix-aircraft-a320` package to be checked on disk; also run a tool like AAO "Read LVars from sim" or MobiFlight "Settings > Show L-vars" on a cold/loaded Fenix to dump all names.
11. EXT PWR: does `I_OH_ELEC_EXT_PWR_U` light with a GPU connected via the EFB; what GraphQL datarefs control GPU/chocks/stairs?
12. Behaviour with GSX / pushback: are brake/pushback flags exposed?

---

## 10. Source list

Primary / most useful:
- [msfs-blind-assist repo (GPL-3.0)](https://github.com/oasis1701/msfs-blind-assist) - `MSFSBlindAssist/Aircraft/FenixA320Definition*.cs`; docs: `docs/a32nx.md`; rules: `.claude/rules/fenix-data.md`, `a32nx-fenix.md`, `fenix-channel.md` (raw.githubusercontent.com/oasis1701/msfs-blind-assist/HEAD/...)
- [PR #296 (MCDU/FCU, port 8083)](https://github.com/oasis1701/msfs-blind-assist/pull/296), [PR #343 (gRPC 18083 display channel)](https://github.com/oasis1701/msfs-blind-assist/pull/343)
- [YourControls Fenix A320 config](https://github.com/D1ngtalk/Yourcontrols-config-for-Fenixsim-A320/blob/main/Fenix%20Simulations%20-%20Airbus%20A320.yaml)
- [HubHop - Fenix A320 index](https://hubhop.mobiflight.com/aircraft/msfs/fenixsim/a320/), [lights](https://hubhop.mobiflight.com/aircraft/msfs/fenixsim/a320/lights/), [autopilot](https://hubhop.mobiflight.com/aircraft/msfs/fenixsim/a320/autopilot/)
- [Fenix support: binding switches to external hardware](https://support.fenixsim.com/hc/en-us/articles/12466468901135-Example-of-How-to-Bind-Switches-Knobs-and-Buttons-on-FenixSim-Aircraft-to-External-Hardware) (search snippet only)
- [Fenix support: web MCDU](https://support.fenixsim.com/hc/en-us/articles/12458461738255-How-to-change-the-EFB-background-image-and-access-the-WEB-MCDU) (snippet only)
- [Fenix V3 release blog](https://fenixsim.com/blog/entries/2026-10-21_v3_update/) (not readable), [msfsaddons V3 article](https://msfsaddons.com/2026/10/21/fenix-a320-version-3-is-out-now-with-rebuilt-vnav-ecam-and-a-virtual-cabin-crew/)
- [BetterBravoLights issue #73](https://github.com/RoystonS/BetterBravoLights/issues/73), [#48](https://github.com/RoystonS/BetterBravoLights/issues/48)
- [MSFS forum: Honeycomb/MobiFlight FCU push-pull (S_FCU_HEADING, E_FCU_ALTITUDE, FNX320_FCU_HEADING_KNOB_PUSH/PULL)](https://forums.flightsimulator.com/t/honeycomb-bravo-mobiflight-fenix-a320-fcu-push-pull-toggle/522716)
- [MSFS forum: Fenix A320 lvars and Bravo (AAO, fnx320_interior.xml)](https://forums.flightsimulator.com/t/fenix-a320-lvars-and-honeycomb-bravo-ap-functionality/520815)
- [MSFS forum: FSUIPC offsets for Fenix A320 (FenixQuartz)](https://forums.flightsimulator.com/t/fsuipc-offsets-for-fenix-a320/629175)
- [MSFS forum: Fenix T&Cs / third-party hardware](https://forums.flightsimulator.com/t/fenix-a320-read-t-cs-before-buying-may-not-work-with-many-third-party-hardware-accessories/519672?page=2)
- [AVSIM: Flight Pad FMC server (Fenix MCDU subscription)](https://www.avsim.com/forums/topic/692786-flight-pad-fmc-server/) (search snippet)
- [AVSIM: frequency tuning AAO Fenix (E_PED_RMPn_OUTER/INNER)](https://www.avsim.com/forums/topic/700472-frequency-tuning-aao-fenix/) (search snippet; page 403)
- [simFlight: Fenix radio frequencies via external script](https://forum.simflight.com/topic/99774-accessing-fenix-a320-radio-frequencies-via-external-script-lvars-hvars-simconnect) (snippet; page now 410)
- [MSFS forum: LVAR write access via SimConnect](https://forums.flightsimulator.com/t/demo-lvar-write-access-for-any-aircraft-control/353443?page=2), [scoped L-vars issue](https://devsupport.flightsimulator.com/t/how-to-access-scoped-lvars-l-with-simconnect/12540)

Limitations of this research: WebFetch returned 403/410 for several forum and Fenix support pages, so some facts rest on search-engine summaries (marked "snippet"). Nothing was verified in a simulator. msfs-blind-assist content was summarised by an automated reader over very large files, so individual values should be re-checked against the raw source before hard-coding.

## Live probe results (2026-12-10, Fenix V3 "FenixA320 CFM SL", MSFS 2024, read only)

All 990 candidates were accepted by SimConnect (no rejected variable). `N_CONFIG_AIRCRAFT_TYPE` = 3 on the A320 CFM.

### Confirmed value meanings
| Variable | Values seen | Meaning |
|---|---|---|
| `S_OH_EXT_LT_LANDING_L/_R`, `_NOSE`, `_STROBE`, `_NAV_LOGO`, `S_OH_INT_LT_DOME`, `S_OH_INT_LT_EMER`, `S_OH_SIGNS_SMOKING` | 0, 1, 2 | 3-position switches, the order still to be mapped to the labels (e.g. NOSE OFF/TAXI/T.O.) |
| `S_OH_EXT_LT_BEACON`, `_WING`, `_RWY_TURNOFF`, `S_OH_SIGNS` (seat belts) | 0, 1 | 2-position switches |
| `S_ENG_MODE` | 0, 1, 2; initial 1 | 0 CRANK, 1 NORM, 2 IGN/START (order to confirm: 1 is NORM at cold & dark) |
| `S_ENG_MASTER_1/2` | 0, 1 | OFF / ON |
| `S_FC_FLAPS` | 0 … 4 | lever 0, 1, 2, 3, FULL |
| `A_FC_SPEEDBRAKE` | initial 1; 0; continuous 1 … 3 | 0 ARMED, 1 RET, >1 deployed up to 3 FULL (research was right) |
| `A_FC_THROTTLE_LEFT/RIGHT_INPUT` | initial 2; continuous, detents at 3, 4, 5 | 1 REV(?), 2 IDLE, 3 CL, 4 FLX/MCT, 5 TOGA |
| `S_XPDR_OPERATION` | 0, 1, 2 | 3-position (STBY/AUTO/ON, order to map) |
| `S_XPDR_MODE` | 0, 1, 2 | TCAS mode selector |
| `S_OH_NAV_IR1/2/3_MODE` | 0 → 1 | OFF → NAV (ATT position not seen) |
| `S_OH_ELEC_BAT2`, `S_OH_ELEC_APU_MASTER`, `S_OH_PNEUMATIC_APU_BLEED`, `S_OH_PNEUMATIC_ENG1/2_ANTI_ICE`, `S_OH_PNEUMATIC_WING_ANTI_ICE` | 0 → 1 | pushbuttons that latch |
| `E_FCU_SPEED/HEADING/ALTITUDE/VS`, `E_FCU_EFIS1_BARO` | counters | rotary encoders, +1 per detent; the selected value is `N_FCU_SPEED/HEADING/ALTITUDE/VS`, `N_FCU_EFIS1/2_BARO_HPA/INCH` |
| `S_FCU_SPEED/HEADING/ALTITUDE/VERTICAL_SPEED`, `S_FCU_EFIS1_BARO_STD` | counters going up and down | push / pull: one direction is push, the other pull (to map) |

### Momentary buttons are press counters
`S_ECAM_TO`, `S_ECAM_<page>`, `S_FCU_AP1/AP2/ATHR/LOC/APPR`, `S_FCU_EFIS1/2_FD`, `S_MIP_AUTOBRAKE_LO/MED/MAX`, `S_OH_ELEC_APU_START`, `S_OH_ELEC_EXT_PWR` go 0 → 1 → 2 → 3 …: each press adds 1, there is no return to 0. To press one we probably write current + 1 (to confirm in the write test). The state shows on the indicators: `I_FCU_AP1/AP2/ATHR`, `I_FCU_EFIS1/2_FD`, `I_ECAM_<page>`, `I_OH_ELEC_EXT_PWR_U/L`, `I_OH_ELEC_APU_START_U/L`, `I_MIP_MASTER_WARNING/CAUTION_CAPT/FO`.

### Standard simvars that do NOT follow the Fenix
- `A:LIGHT BEACON/STROBE/LANDING/TAXI/NAV/LOGO/WING` stay 0 while the switches move: read the `S_OH_EXT_LT_*` L-vars.
- `A:BRAKE PARKING POSITION` = 0 while `S_MIP_PARKING_BRAKE` = 1: read the L-var.
- `A:FLAPS HANDLE INDEX` changed only once (0 → 2 → 0) while the lever went through all positions: read `S_FC_FLAPS`.
- Useful as they are: `A:SIM ON GROUND`, altitudes, speeds, `A:GEAR POSITION:n`, fuel, weights, engine N1/N2/EGT/FF (engines not started in this probe).

### Not seen changing in this probe (not touched, or another name)
`S_OH_ELEC_BAT1`, the fuel pumps `S_OH_FUEL_*`, `S_OH_PNEUMATIC_PACK_1/2`, `S_MIP_GEAR`, `S_MIP_PARKING_BRAKE`. The indicators `I_OH_FUEL_*_L` and `I_OH_PNEUMATIC_PACK_1/2_U` did change.

### Write test (2026-12-10): plain SimConnect L-var writes WORK
Written with `SimConnect_SetDataOnSimObject` on an `L:` definition (no WASM module):
- `S_OH_INT_LT_DOME` = 2 (set): the dome switch moved.
- `S_FC_FLAPS` = 1 (set): the flap lever moved to 1.
- `S_ECAM_TO` current + 1 (step): the T.O CONFIG test ran.
- `S_FCU_AP1` current + 1 (step): AP1 engaged (its light came on).
- `E_FCU_SPEED` current + 1 (step): the FCU speed went up.

So: position switches are written with their target value; momentary buttons are pressed by writing their counter + 1; encoders by stepping their counter.

## Radar, transponder, baro, lights and cabin ready (0.7.x, from the documentation and other projects, NOT yet verified in the aircraft)

Written by the A32X module of Virtual Crew. Every variable marked UNVERIFIED must be confirmed with a live probe; the code keeps the markers in `A32xVariables.h`.

### Variable maps

| Function | Variable | Values |
| --- | --- | --- |
| Weather radar system | `L:S_WR_SYS` | 0 SYS 1, 1 OFF, 2 SYS 2 (UNVERIFIED) |
| Predictive windshear | `L:S_WR_PRED_WS` | 0 OFF, 1 AUTO (UNVERIFIED) |
| Multiscan | `L:S_WR_MULTISCAN` | 0 OFF, 1 AUTO (UNVERIFIED) |
| GCS | `L:S_WR_GCS` | written 1 only when it reads 0 (UNVERIFIED) |
| Transponder operation | `L:S_XPDR_OPERATION` | 0 STBY, 1 AUTO, 2 ON (UNVERIFIED) |
| ALT RPTG | `L:S_XPDR_ALTREPORTING` | 1 ON (guess, UNVERIFIED) |
| TCAS mode | `L:S_XPDR_MODE` | as before (STBY / TA / TA-RA) |
| TERRAIN ON ND (FO) | `L:S_MIP_GPWS_TERRAIN_ON_ND_FO`, lamp `L:I_MIP_GPWS_TERRAIN_ON_ND_FO_L` | press counter, lamp 1 = ON; pressed only when the lamp is off (UNVERIFIED) |
| AUTOBRAKE MAX | `L:S_MIP_AUTOBRAKE_MAX`, lamp `L:I_MIP_AUTOBRAKE_MAX_L` | lamp 1 = armed; no press when it is already armed |
| EFIS 2 baro STD | `L:S_FCU_EFIS2_BARO_STD` | counter +1 = pull (STD), -1 = push (QNH); lamp `L:I_FCU_EFIS2_QNH` 1 = QNH, 0 = STD (UNVERIFIED) |
| Baro readout | `L:N_FCU_EFIS2_BARO_HPA`, `L:N_FCU_EFIS1_BARO_HPA`, `L:N_FCU_EFIS1_BARO_INCH`, mode `L:S_FCU_EFIS1_BARO_MODE` (0 = inHg) | UNVERIFIED |
| Wing lights | `L:S_OH_EXT_LT_WING` | 0 OFF, 1 ON |
| Nose light | `L:S_OH_EXT_LT_NOSE` | 0 OFF, 1 TAXI, 2 T.O. |
| Landing lights | `L:S_OH_EXT_LT_LANDING_L/_R` | 0 RETRACT, 1 OFF, 2 ON |
| Ground spoilers | `L:A_FC_SPEEDBRAKE` | written 1 (lever retracted) = DISARM when it reads 0 |
| Time of day | `E:TIME OF DAY` | 2 or 3 = night |

### The +2 click pattern of the MIP buttons

One physical click on a MIP button (AUTOBRAKE, TERRAIN ON ND, T.O. CONFIG) adds +2 to its counter (press and release). The module writes current + 1 and, 250 ms later in the same gesture, current + 2. When the counter reads odd it writes only the +1. The lamp changes with the press. The overhead and FCU buttons (APU START, EXT PWR, AP1) count +1 per press.

### GraphQL gateway: cabin ready and virtual purser

The Fenix gateway answers at `http://127.0.0.1:8083/graphql` (headers: bare `application/json`). The formats come from msfs-blind-assist (GPL-3.0), which the adapter acknowledges in its header.

- Read: `query { dataRef { r0: dataRef(name: "aircraft.communication.cids.cabinReady") { value } r1: dataRef(name: "aircraft.communication.cids.cabinReady.available") { value } } }`
- Write: `mutation ($name: String!, $value: Boolean!) { dataRef { writeBool(name: $name, value: $value) } }` with variables `{name, value}`.
- Cabin ready is only writable while `.available` is true; the adapter retries every 3 s (up to 20 times). It is set when our flight attendant reports the cabin secure (takeoff and landing) and cleared after the takeoff and after the landing (our design, UNVERIFIED against the real aircraft).
- Virtual purser settings (wired: `VirtualPurserControl`, port `VirtualPurserPort`, adapter `FenixGateway`): read with the settings query of the EFB (`query { settings { softwareVersion state { settings { key category value possibleValues source type writable } } } }`, rows with `key`/`value`) and written with the EFB mutation `mutation SetSetting($setSetting: SetSettingInput!) { settings { setSetting(setSetting: $setSetting) { success } } }`, variables `{"setSetting": {"key", "value": "true"|"false" (always text), "persist": false}}` (msfs-blind-assist `FenixDataQueries.SettingsQuery`, `FenixOptionEdits.SetSettingDocument/Variables`; read-after-write can lag about 2 s there). Keys switched: `virtual_purser_announcements_enabled`, `virtual_purser_doors_arming_enabled`, `virtual_purser_fap_control_enabled`, `cabin_ready_call_enabled`. `virtual_purser_cabin_lights_control_enabled` is left alone on purpose (user decision 2026-12-11): Virtual Crew does not drive the cabin lights, the purser keeps dimming them. Switched off (only those that were on) while the cabin crew is on, restored exactly afterwards. Not verified against a running Fenix: the four keys being listed by the settings query.

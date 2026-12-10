# Virtual Crew – Architecture

A virtual crew for Microsoft Flight Simulator 2024: the user is the pilot flying (PF), the virtual crew member is the
pilot monitoring (PM). The PM performs the flows of the SOP, reads the checklists, makes the callouts and executes the
orders of the PF, given with a **primary** and a **secondary** button.

The application is generic: it detects the aircraft and activates its **aircraft module**. The first module is the
Asobo Boeing 737 MAX 8 (`B38M`), following the Boeing 737 MAX SOP. The behaviour reference is the FBW A380X virtual crew
(`fbw-a380x/src/systems/extras-host/modules/virtual_crew` of the FBW aircraft repository); the same concepts are kept
(phases, flows, checklists, procedures with callouts and orders, briefings, speech queue).

## Why an external application

* EFB apps and toolbar panels run in Coherent GT: no audio.
* WASM modules have no audio API.
* Custom Wwise sounds need the `sound.xml` of the aircraft, which is encrypted for the Asobo aircraft.

So the crew is a native Windows application (C++20, Qt 6) talking to the simulator with SimConnect, playing the voices
with Qt Multimedia. It starts with MSFS (`exe.xml`), stays in the system tray and is shown from a toolbar panel, like
FS2Crew. It can also be tested without the simulator (`testbench`).

## Repository layout

```
virtualcrew/
├─ CMakeLists.txt         # super build: app, testbench, tests
├─ CMakePresets.json      # MSVC + Ninja + Qt 6.8.1 msvc2022_64
├─ app/
│  ├─ src/
│  │  ├─ domain/          # vc_domain: pure C++20, no Qt, no SimConnect
│  │  ├─ application/     # vc_application: use cases, ports, aircraft registry (pure C++20)
│  │  ├─ aircraft/b38m/   # vc_b38m: the 737 MAX module (pure C++20)
│  │  ├─ aircraft/a32x/   # vc_a32x: the Fenix A320 family module (first slice, see below)
│  │  ├─ infrastructure/  # one library per adapter: <adapter>/ → vc_infra_<adapter> (simconnect, audio, persistence, web)
│  │  ├─ presentation/    # vc_presentation: Qt Widgets UI, tray icon
│  │  └─ main.cpp         # virtualcrew.exe composition root
│  ├─ testbench/          # virtualcrew-testbench.exe: same core, simulated aircraft with a manual control panel
│  ├─ tests/              # GoogleTest unit tests of domain, application and aircraft modules (vc_tests, no Qt)
│  └─ tests_qt/           # GoogleTest tests of the Qt adapters (vc_qt_tests)
├─ toolbar/               # MSFS Community package: toolbar panel (shows the app, iframe of the web panel)
├─ installer/             # distribution (later)
├─ voices/                # phrase catalogue and voice generation (Piper), reuses the A380 voice pack WAVs
└─ docs/
```

## Architectural style

Hexagonal architecture (ports and adapters), Domain-Driven Design, CQRS for the interaction with the crew, SOLID.

```
          driving adapters                                   driven adapters
  ┌──────────────────────────┐                        ┌────────────────────────────┐
  │ Qt UI (main + settings)  │                        │ SimConnect (SimulatorPort) │
  │ Web panel (toolbar)      │──► commands ──┐        │ Qt Multimedia (VoicePort)  │
  │ Buttons (InputSource)    │               ▼        │ JSON (SettingsRepository)  │
  │ Testbench control panel  │       ┌──────────────┐ │ Fake simulator (testbench) │
  └──────────────────────────┘       │ application  │─┤                            │
             ▲                       │  CrewSession │ └────────────────────────────┘
             └──── queries ◄──────── │  registry    │
                (CrewStatusView)     └──────┬───────┘
                                            ▼
                                     ┌──────────────┐     ┌──────────────────────┐
                                     │ domain: Crew │ ◄── │ aircraft/b38m: Sop,  │
                                     │ (aggregate)  │     │ checklists, controls │
                                     └──────────────┘     └──────────────────────┘
```

Dependency rule: `domain` ← `application` ← (`aircraft/*`, `infrastructure`, `presentation`) ← `main`/`testbench`.
`domain`, `application` and `aircraft/*` do not depend on Qt or SimConnect, and are unit tested.

### Bounded contexts

* **Crew** (`domain`): generic crew behaviour. Knows nothing about a specific aircraft.
* **Aircraft modules** (`aircraft/<icao>`): one per aircraft. Each provides the SOP of the aircraft (phases, flows,
  checklists, procedures, callout monitors), how the aircraft is detected and how its state is read and its controls
  operated. Adding an aircraft does not change the core (open/closed).
* **Session** (`application`): connection to the simulator, aircraft detection, settings, the speech queue, the read
  model for the UIs.

## Domain (`vc::domain`)

| Concept | Kind | Purpose |
|---|---|---|
| `FlightPhase` | value | Generic SOP phases (Idle, Preflight, BeforeStart, EngineStart, AfterStart, Taxi, BeforeTakeoff, Takeoff, AfterTakeoff, Climb, Cruise, Descent, Approach, Landing, GoAround, AfterLanding, Parking, Securing) |
| `CrewRole`, `Seat`, `CrewInput` | value | PF/PM, CAPT/FO, PRIMARY/SECONDARY |
| `VariableReader` | interface | Reads a simulator variable by name (`A:`, `L:`, `B:` and module specific names). The aircraft state as perceived by the crew |
| `CockpitAction` | value | A primitive action on the aircraft: set a variable, trigger a key event, trigger an input event |
| `Gesture` / `ActionPlan` | value | A gesture is one movement of the hand on one control (a switch; or cover open, switch, cover close): its primitives are 250 ms apart. The gestures of an item or an order follow each other after a human pause (400 to 700 ms, deterministic, or explicit, e.g. gear, flaps 1.5 s later, speedbrake 1 s later). `ActionPlan` schedules them in time |
| `Utterance` | value | A phrase (`PhraseId`) said by a role, with the gestures starting with it (e.g. the PM moves the gear lever when saying "gear up"); the speech queue plays the later gestures after their pause. `speaker` (`Crew`, `Attendant`, `Effect`) and `channel` (`Cockpit`, `Cabin`) tell who produces it and how it is heard: a pilot, the flight attendant on the interphone (`Cockpit`) or on the cabin PA (`Cabin`), a sound effect (door knock, chimes) |
| `CrewOutput` | value | Utterances and actions produced by an update or an input |
| `Procedure` / `ProcedureRunner` | entity | Sequence of callouts (PM, when a condition is met) and orders (PF, with the primary button) – takeoff, approach, go-around |
| `Flow` / `FlowRunner` | entity | Items performed by the PM at a human pace, e.g. after start flow. A flow starts 1.5 to 3 s after its trigger; an item performs its gestures at its start, then the rest of its duration (at least the time of its gestures) is the pause; nothing starts while somebody speaks (`Crew::update(..., speaking)`) |
| `Checklist` / `ChecklistRunner` | entity | Challenge (PM) and response (by the responder of the item: PF, PM, both), verification and discrepancy handling. The crew marks the checklist done only when its last phrase has been said |
| `InteractiveCheck` | interface | A check started by the PF and watched by the PM, e.g. flight control check |
| `CalloutMonitor` | interface | Callouts made in the background, e.g. engine start, "one thousand to go", rollout |
| `Sop` | interface (domain service) | The aircraft SOP: phase transitions, available primary action, flows and their triggers, checklists, procedures, monitors |
| `Crew` | aggregate root | Holds the flight state of the crew (phase, runners, done checklists and flows), handles the inputs and the updates, emits `CrewEvent`s |

The crew is deterministic: the time (`now`, milliseconds) and the aircraft state are inputs of `Crew::update`. It is
tested by replaying flights.

### Preflight countdown

`Sop::preflightDurationMs()` gives the duration of the cockpit preparation of the aircraft (737 MAX: 30 minutes) and
`Sop::preflightSchedule()` the flows of the pilot monitoring at their time (e.g. exterior inspection). The countdown
starts with the flight, runs in simulation time (it stops while paused) and can be accelerated ×30 between the flows
(`togglePreflightAcceleration`). `CrewState::isPreflightComplete()` tells the SOP when to leave the preflight.

### Values of the briefings

The values of a briefing performed are read by the SOP as variables: `VC:BRIEFING:TAKEOFF:<key>` /
`VC:BRIEFING:APPROACH:<key>` (numeric values, e.g. the takeoff flaps), and the checks done as `VC:CHECK_DONE:<id>`.

### Forcing the phase

`Crew::stepPhase(-1|+1)` moves the crew one phase back or forward in `Sop::phaseSequence()` (all phases but Idle by
default; the 737 has no TakeoffBriefing/GoAround). It cancels the checklist, flow or check in progress, enters the phase
like an automatic change (`onPhaseChanged`) and then calls `Sop::onPhaseForced`, where the SOP marks as done
(`CrewControl::completeChecklist/completeFlow/completeCheck`) what belongs to the phases skipped, or forgets what
belongs to the new phase and later ones. The automatic `nextPhase` rules keep running afterwards. Going back to the
preflight restarts its countdown. Exposed by the commands `previousPhase()`/`nextPhase()` (queued, "Cannot change the
phase now" when refused), `POST /api/phase/previous|next` and the two red buttons next to the phase label.

### The primary button

`Sop::primaryAction(context)` returns what the next press does (respond to the checklist, request a checklist, start a
flow or a check, give the next order of the active procedure). The policy is aircraft specific, the execution is
generic. The secondary button stops the checklist or check, rejects the takeoff before V1, or skips the pending order.

## Aircraft module A32X (`vc::a32x`, Fenix A320 family V3)

Detected by the title ("FenixA319/A320/A321 ..." : contains "Fenix" and the variant; the ATC strings alone are shared with
other A320s and are not enough). The Fenix is driven through L-vars written with plain SimConnect: position switches
with their target value, momentary push buttons as press counters (`CockpitAction::Kind::StepVariable`: the simulator
adapter writes the current value of the subscribed variable + 1). Unverified variables are marked in `A32xVariables.h`.
First slice: phases, flows of the pilot monitoring, provisional checklists (`checklists/A32xChecklists.cpp`), shared
cabin crew (`A32xCabinFacts`) and load sheet profile (typical limits). Pending: takeoff/landing/go-around callouts,
flight control check, briefings, engine start monitor, variant-specific load sheet limits.

## Aircraft module B38M (`vc::b38m`)

| File | Content |
|---|---|
| `B38mModule` | Detection (`ATC MODEL` B38M, or a title with 737 and MAX), variables, options (SSR policy), test actions |
| `B38mSop` | Phase transitions, primary button policy, reaction to phase changes |
| `B38mVariables.h` | Variables read (standard simulation variables until the input events of the Asobo 737 are mapped) |
| `B38mControls` | Cockpit controls of the pilot monitoring (single place to adapt when the input events are known) and states |
| `checklists/` | Normal checklists of the 737 MAX (Before start ... Secure) with responders and verifications |
| `flows/` | Flows of the pilot monitoring and the preflight schedule (30 min) |
| `procedures/` | Takeoff, approach and go-around (callouts and orders) |
| `checks/` | Flight control check |
| `monitors/` | Starter cutout, one thousand to go, localizer/glideslope alive, one thousand, rollout callouts; the shared `CabinMonitor` and `DispatcherMonitor` are not here: see "Cabin crew" |
| `briefing/` | Briefing fields and spoken briefings |

The phrases are listed in `voices/<lang>/phrases.json` (single source of the texts of a language) and composed with `domain/Phrases`
(numbers, runways, altitudes, frequencies, phonetic alphabet).

## Application (`vc::app`)

**Driving side (CQRS)**

* Commands (`CrewCommands`): `PressPrimary`, `PressSecondary`, `StartPreflight`, `CompleteBriefing`, `ResetFlight`,
  `UpdateSettings`, `PreviousPhase`/`NextPhase`. A command only changes the state; it returns success or a refusal reason.
* Queries (`CrewQueries`): `status()` returns `CrewStatusView` (connection, aircraft, active module, phase, next primary
  action, checklist being read, last utterances, event log), `settings()`. The view is a projection updated after each
  tick; the UIs observe it (`StatusObserver`).

**Driven ports**

| Port | Adapter (app) | Adapter (testbench) |
|---|---|---|
| `SimulatorPort` – connection, aircraft identity, variable subscriptions, snapshot, cockpit actions | SimConnect | Fake simulator (manual panel) |
| `VoicePort` – play a phrase with a voice, phrase duration | Qt Multimedia (WAV) | same, or silent |
| `SettingsRepository` | JSON file in `%APPDATA%/VirtualCrew` | in memory or same |
| `ButtonInputPort` – `bind(primary, secondary)` and `takeRequests()` for the buttons of kind Keyboard and Joystick | Win32 global hotkeys + WinMM joystick polling | same |
| `ControllerCapture` – `start/stop/takePressed()`: the controller button pressed by the user (settings UI) | WinMM | same |
| `Clock` | steady clock | steady clock, accelerable |
| `FlightPlanPort` – `fetchLatest(username, done)`: asynchronous fetch of the latest SimBrief OFP into a plain `domain::FlightPlan` (kg, no Qt); `done` is called once on the session thread, also on failure. Used by `CrewSession` (attached with `attachFlightPlan`, only if the setting "SimBrief username" is set): fetched when the flight starts, once more when the dispatcher is about to come without a plan, and the dispatcher's speech waits at most `FLIGHT_PLAN_WAIT_MS` (2.5 s) for a pending fetch. `application/crew/FlightPlanCheck` rejects a plan older than 24 h or of another aircraft family, `applyFlightPlan` (LoadSheetBuilder) fills trip fuel, landing weight, registration, airline and flight number (the plan first, the simulator as fallback) and recomputes the underload | `infrastructure/simbrief` (`SimBriefClient`: `QNetworkAccessManager`, GET `xml.fetcher.php?username=..&json=1`, 10 s timeout, only the username is sent; `SimBriefParser`: JSON → `FlightPlan`, pounds → kg) | none (not attached) |
| `ProbePort` / `ProbeLog` – diagnostic "Probe aircraft variables": reads any `L:`/`A:` variable of whatever aircraft is loaded (independent of `SimulatorPort::subscribe`), and the dedicated `probe-<date>.log`. `AircraftProbe` (application/probe) logs initial values and changes with the `PROBE` prefix and runs the write test through `SimulatorPort::execute`. Candidate lists: `tools/probe/*.txt` (shipped in `probe\`) | `SimConnectSimulator` (chunked data definitions, one per `A:` variable), `QtProbeLog` | `SimulatedAircraft` (unknown `L:` read 0) |

**Testbench timeline mode** (`app/testbench/TimelineMode.*`): `virtualcrew-testbench --timeline <file.md> [--night]
[--ssr vatsim|ivao] [--last-flight]` flies a whole flight with the real 737 MAX crew on `SimulatedAircraft` +
`FlightScenario`, offscreen and in simulated time: a manual `Clock` advanced by 100 ms steps (a flight of 45 minutes runs
in about two seconds), a `VoicePort` decorator that returns the real durations and texts of the recordings without
playing them, a temporary settings file. A scripted captain behaves like a human (answers the checklists 1.5 to 2.5 s
after the challenge, presses PRIMARY when the status offers a request or an order, never twice the same order within
10 s, does the briefings, the flight control check, the beacon, the engine start orders and "Clear on the left", the parking).
The engines start when the crew sets their start switch to GND (`FlightScenario::setEngineStartFollowsSwitches`).
`--aircraft b38m|a32x` chooses the simulated aircraft, in the timeline and in the interactive testbench (its panel aircraft
combo reloads it): with `a32x` the simulator is a cold and dark Fenix A320 (`FenixAircraft::initializeParkedFenix`, preset
"Fenix A320 (A32X)" of `SimulatedAircraft`, which also gives the L-var behaviour: gear lever to gear position, autobrake lamps) and
`FlightScenario` runs with `Airframe::A320` (engine start by ENG MODE + masters, thrust lever detents 2/3/4/5, speedbrake lever,
reversers, ground spoilers). The scripted captain then flies the Airbus way (flows, split checklists, flight control check with the
sidestick, FMA call, user-operated engine start). The B38M timeline stays byte-identical. The
scenario steps are driven by the captain (`FlightScenario::setHold`, `parkWithEnginesRunning`, `shutDownEngines`).
The output is a Markdown timeline: one table per phase (as the crew sees it) with `T+mm:ss.s | delta (s) | who | kind |
detail` rows (cockpit actions as executed by `SimulatedAircraft`, speech with its text and duration, flow and checklist
items, phases, orders, scenario changes), `⚡` on gestures less than 300 ms apart (same tick included; the
primitives of a guard sequence are one gesture, the repeats of a held switch do not count), `🗣` on first officer actions while he
speaks (not at the start of his phrase, where the actions of a phrase run), and a summary per phase (duration, actions,
bursts) with the total duration. The exit code is 0 when the flight reached its end (Idle after the shutdown, or after
the secure checklist with `--last-flight`), 1 when it got stuck (3 simulated hours, or 25 minutes without anything
happening): the timeline written so far and the crew status are in the file. Reading tips: a flow item row is written
when the item starts, its actions run when its duration is over (at the start of the next item).

**Aircraft registry**: `AircraftModule` (factory: `matches(identity)`, `variables()`, `createSop()`, `controls()`),
registered at start-up in the composition root. On connection, `CrewSession` detects the aircraft (`ATC MODEL`,
`TITLE`) and activates the matching module, or stays idle ("aircraft not supported").

**Speech**: `SpeechQueue` plays the utterances one after the other (duration of the phrase + pause), maps the role to a
seat and the seat to the voice set in the settings (male/female), executes the actions attached to an utterance when
it starts. The utterances of the `Cabin` channel (announcements to the passengers, with the PA chime) have a queue of
their own, played in parallel through `VoicePort::playCabin` at the cabin volume: they never count in `speaking`,
`pending` or `acting`, so they do not make the flows, checklists and callouts wait (`cabinBusy` tells that one is
playing). The flight attendant's interphone calls, the door knock and the interphone chime are `Cockpit` utterances in
the normal queue.

### Cabin crew

One flight attendant (the settings pick the voice: `attendant-female` or `attendant-male`), produced with ElevenLabs
(`voices/README.md`). `app::crew::CabinMonitor` (`application/crew/`, a `CalloutMonitor`, the same on every aircraft) emits the events of the flight, each once: boarding
request and announcement from the elapsed time of the preflight (`CrewState::preflightElapsedMs`), doors armed with the
pedestal flow done, safety demonstration at the first engine start (and the dimmed lights at night), cabin secure when
taxiing and the demonstration is over, seat belt advice, service, descent, "landing in two minutes" with the gear down,
welcome after landing. The monitor knows nothing about settings or audio: the session answers two variables of the
reader, `VC:SETTING:CABIN_CREW` (the setting "Cabin crew", off: no event, and the replies of the pilots are not said
either) and `VC:SPEECH:CABIN_BUSY` (the cabin channel is playing; `domain/SessionVariables.h`). A missing recording is
not an error: `QtVoicePlayer` logs it once, plays nothing and reports a duration estimated from the text (150 words per
minute; `voices/common/effects.json` gives the duration of an effect), so the timing is the same.

### Shared crew and what an aircraft implements

The flight attendant, the dispatcher and the load sheet live in `application/crew/` and know no aircraft: timings,
dialogue and load sheet logic are shared. An aircraft module only supplies the facts that trigger them:

- `app::crew::CabinFacts` (`CabinFacts.h`): `CabinSnapshot read(const SopContext&)` returns per tick
  `cockpitPreparationDone` (737: pedestal flow done), `anyDoorOpen`, `night`, `altitude`, `verticalSpeed`,
  `groundSpeed` (NaN when unknown), `gearDown`, `flapsUp`. The module passes it to `CabinMonitor(shared_ptr<const CabinFacts>)`
  in `Sop::createMonitors()` (737: `b38m::B38mCabinFacts`).
- `app::crew::LoadSheetProfile` (`LoadSheetBuilder.h`): type printed, MZFW/MLW/MTOW, plausible MTOW, passenger weight
  and an optional trim table; passed to `DispatcherMonitor(profile)` (737: `b38m::loadSheetProfile()`).
- `app::crew::loadSheetVariables()` (`CrewVariables.h`): the standard `A:` variables of the load sheet; the module
  appends them to its `variables()`.
- The cockpit actions (close doors `CLOSE_AIRCRAFT_DOORS`, jetway `TOGGLE_JETWAY`) are standard key events in
  `CabinControls.h`. The session settings (`CabinCrewEnabled`, `CabinBusy`, `DispatcherEnabled`) are shared variables.

Tests of the shared part use a fake `CabinFacts` and a profile (`tests/application/crew/`); the 737 tests check that
its facts give the same behaviour.

### Dispatcher and load sheet

`app::crew::DispatcherMonitor` fires once in Preflight at 15 min of `preflightElapsedMs` (setting `VC:SETTING:DISPATCHER`,
independent of the cabin crew): a door knock, `Speaker::Dispatcher` line and `CrewOutput::loadSheet`, a snapshot built by
`app::crew::buildLoadSheet` from the reader (SimConnect values only; unknown stays empty and is printed `----`; the
reader gained `text()` for string variables). The session keeps it as a `LoadSheetRecord` (signature, captain name),
exposes it at `GET /api/loadsheet`, accepts `POST /api/loadsheet/sign` and `/open`, and writes the counter
`L:VCREW_LOADSHEET_REQ`; the EFB app and the panel watch it and open the toolbar panel `PANEL_VIRTUAL_CREW_LOADSHEET`
(own `.spb`). 5 s after signing the session enqueues the thanks and the captain reply. Reset with the flight.

**Tick**: `CrewSession::tick()` (about 10 Hz) reads the snapshot, updates the crew, sends the actions, enqueues the
speech and updates the read model. Inputs (buttons, UI) are queued and handled at the next tick with a consistent
state.

## Infrastructure adapters

* **SimConnect**: variables `A:`/`L:` through data definitions, `B:` (input events) through
  `EnumerateInputEvents`/`SubscribeInputEvent`/`SetInputEvent`, key events through `MapClientEventToSimEvent`.
  Custom client event `VirtualCrew.SHOW` from the toolbar panel to show the window. A diagnostic command dumps the input
  events of the loaded aircraft (to build the controls of a module).
* **Audio**: Qt Multimedia `QSoundEffect`/`QMediaPlayer` with the WAVs of `voices/<lang>/<voice>/vcrew_<voice>_<phrase>.wav`,
  duration read from the WAV header; two channels (cockpit, cabin at "Cabin volume"); the sound effects are language
  independent (`voices/common/effects/vcrew_effect_<id>.wav`, voice `effects`; catalogue `voices/common/effects.json`). The language (setting "Voice language", default `en`, fallback `en`) is a folder
  of `voices/` with a `phrases.json`; `VoicePort::setLanguage` switches it without restart.
  With `"bilingualPa": true` in the catalogue (non-English), `QtVoicePlayer` plays each cabin PA in the language and then the English recording of the
  same line and voice; `durationMs` is the total, so the speech queue does not overlap anything. Voice recognition works in English and Spanish (`voiceRecognitionAvailable`; see Speech below).
* **Inputs** (`infrastructure/input`, `vc_infra_input`): `WindowsButtonInput` implements `ButtonInputPort`. Keyboard:
  global hotkeys (`RegisterHotKey` on the GUI thread, `WM_HOTKEY` caught by a `QAbstractNativeEventFilter`; the value is
  a portable `QKeySequence`, e.g. "Ctrl+Shift+F1"). Joystick: WinMM `joyGetPosEx` polled every 30 ms, value
  `"<product name>/<button>"` (button 1-based, `"<index>/<button>"` as fallback), a rising edge is a press.
  `JoystickCapture` implements `ControllerCapture`. The simulator buttons (SimConnect client event mapped to a joystick
  button in the MSFS controls, or a local variable) stay in the SimConnect adapter; the UI and the web panel are the
  other sources.
* **Speech** (`infrastructure/speech`, `vc_infra_speech`): `VoskRecognizer` implements `SpeechRecognizerPort`. The Vosk C API is loaded
  at run time with `QLibrary` (`VoskApi`), so the build and the application never need `libvosk.dll`; without the DLL or the
  model `available()` is false and says why. `VoskDecoder` wraps the model and a recognizer created with a grammar (JSON list of
  phrases + `[unk]`), 16 kHz mono, per-word confidence. `RecognizerWorker` captures with `QAudioSource` on its own thread,
  converts to 16 kHz (`Resampler`, windowed sinc) and decodes; soft mute drops the audio and resets the decoder, hard mute closes
  the microphone. `OfflineFeed` and `readWav` feed files to the same decoder (tests and `--listen-file`).
  `MultiDecoder` holds one `VoskDecoder` per language (`models/vosk/en`, `models/vosk/es`) fed the same audio: the grammars
  come per language (`SpeechRecognizerPort::setGrammars`), a language without phrases has no recognizer running, and the result
  is the one of the model that matched a phrase of its grammar (the higher confidence if several). A result waits up to 0.4 s of
  audio for the other models unless it is an exact match with confidence 0.9 or more, and a model is silently reset after each
  result. The Spanish voice pack says its checklists in English with a Spanish accent (`"recognize": "en"` in the catalogue,
  `VoicePort::recognitionLanguage`), so both models listen together; `application/voice/SpeechWords` holds the words of each
  language (global words, briefing phrases, number words, spellings of out-of-vocabulary words).
* **Hold observer** (`WindowsHoldObserver`, `HoldObserverPort`): passive observation of a key (`GetAsyncKeyState`, 20 ms) or a
  joystick button; nothing is registered or swallowed, so the push-to-talk of another program keeps working.
* **Diagnostic log** (`DiagnosticLog` port, `QtDiagnosticLog`): the recognitions go to the file log.
* **Web panel**: `QHttpServer` + WebSocket serving a compact panel for the toolbar iframe (Coherent GT: conservative
  HTML/CSS/JS).
* **Settings**: JSON.

### Voice recognition (`VoiceControl`)

Application service, standard library only. In voice mode `CrewSession::pressPrimary` toggles the hard mute and the voice triggers
the primary action (`pressPrimaryByVoice`, which does not play the captain's recorded line). `Crew::primarySpeech` gives the
phrases of the primary action now; the session turns them into text (`VoicePort::text`) and `VoiceControl` builds the grammar
(those phrases plus `say again`, `stand by`), applies the soft mute from `HoldObserverPort` and judges each `SpeechResult`
(muted, unknown words, low confidence, not a phrase of the grammar, no action, primary). The measured rejection of out-of-grammar
speech comes from Vosk's `[unk]`, not from the confidence threshold (0.6). Everything is tested with fakes
(`tests/fakes/VoiceFakes.h`); the real engine is tested in `tests_qt/speech` with our own recordings and is skipped without the model.

## Presentation

Qt Widgets. Main view: aircraft and connection, phase, next action, primary and secondary buttons, checklist being read,
crew log, briefings. A gear button opens the settings view (voices, user seat, buttons, SSR policy, volume, test of the
cockpit actions). The keyboard and controller buttons are bound by clicking a field (`BindingCaptureButton`) that
listens to the next key combination or controller button. Tray icon: show, hide, quit. Closing the window hides it.

## Toolbar package

Community package `virtualcrew-toolbar`: in-game panel (`InGamePanels/*.spb`, HTML/JS in `html_ui/InGamePanels`).
`toolbar/build.ps1` assembles it without the simulator from the compiled `.spb` kept in `toolbar/prebuilt`; only a
change of the panel definition XML needs the SDK package tool (`-CompilePanel`, which starts the simulator). Its
button triggers `K:VirtualCrew.SHOW` (shows the app window) and it embeds the web panel
(`http://localhost:<port>`, port published in `L:VCREW_WEB_PORT`).

The web panel offers the briefing expected now (`Sop::briefingAvailable`, read model `briefings.available`): its button
switches the page to a briefing form (`GET /api/briefing/<takeoff|approach>`, default values from the aircraft) that is
performed with `POST /api/briefing/<kind>`. The page talks to the toolbar panel with `postMessage`
(`{source: "virtualcrew", type: "minimize"}` and `type: "inputFocus"` so typed keys do not reach the sim bindings); the
minimize closes the panel (the simulator manages the window of an in-game panel).

## Building

`scripts/build.ps1 -Preset debug|release|core` configures, builds and tests inside the MSVC environment. The preset
`core` builds the pure layers and their tests without Qt. To build one target in a separate build folder:

```
cmake --preset debug -B build/<name>
cmake --build build/<name> --target <target>
```

## Conventions

* C++20, MSVC, CMake + Ninja (`CMakePresets.json`). Namespaces `vc::domain`, `vc::app`, `vc::b38m`, `vc::infra`,
  `vc::ui`.
* Code, comments and docs in English. One class per file, file named as the class.
* Pure layers use the standard library only; Qt types only in infrastructure and presentation.
* Interfaces are abstract classes named after the role (`VoicePort`, `Sop`), implementations after the technology
  (`QtVoicePlayer`, `SimConnectSimulator`).
* Unit tests with GoogleTest for domain, application and aircraft modules; a complete flight is replayed for each
  aircraft module.

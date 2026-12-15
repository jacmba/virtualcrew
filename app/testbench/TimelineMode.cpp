#include "TimelineMode.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>

#include <algorithm>
#include <array>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "FlightScenario.h"
#include "SimulatedAircraft.h"
#include "FenixAircraft.h"
#include "aircraft/a32x/A32xModule.h"
#include "aircraft/a32x/A32xVariables.h"
#include "aircraft/a32x/checklists/A32xChecklists.h"
#include "aircraft/a32x/checks/A32xBrakeCheck.h"
#include "aircraft/a32x/checks/A32xFlightControlCheck.h"
#include "aircraft/b38m/B38mModule.h"
#include "aircraft/b38m/B38mVariables.h"
#include "aircraft/b38m/checklists/B38mChecklists.h"
#include "application/AircraftRegistry.h"
#include "application/CrewSession.h"
#include "infrastructure/audio/QtVoicePlayer.h"
#include "infrastructure/persistence/JsonSettingsRepository.h"

namespace vc::testbench {

namespace {

using domain::FlightPhase;
using domain::TimeMs;
namespace var = b38m::var;

constexpr TimeMs STEP_MS = 100;
constexpr TimeMs TIME_LIMIT_MS = 3 * 60 * 60 * 1000;
/** Without any row for this long, the flight is stuck */
constexpr TimeMs QUIET_LIMIT_MS = 25 * 60 * 1000;
/** Gestures closer than this are a burst */
constexpr TimeMs BURST_GAP_MS = 300;
constexpr TimeMs TAIL_MS = 10000;
/** The initial climb goes on up to this radio altitude (above the ten thousand feet flow) before the cruise step */
constexpr double CLIMB_END_RA = 11000.0;
/** A human does not repeat an order before this time */
constexpr TimeMs ORDER_REPEAT_MS = 10000;

/** Rank of the rows of the same tick: the cause before the effect */
enum Rank { RankPilot = 0, RankPhase = 1, RankEvent = 2, RankItem = 3, RankOutput = 4 };

class ManualClock final : public app::Clock {
public:
    [[nodiscard]] TimeMs nowMs() const override { return now_; }
    void advance(TimeMs ms) { now_ += ms; }

private:
    TimeMs now_ = 0;
};

/** The real durations and texts of the recordings, nothing is played */
class TimingVoice final : public app::VoicePort {
public:
    using PlayCallback =
        std::function<void(const std::string& voice, const domain::PhraseId&, int durationMs, bool cabin)>;

    TimingVoice(app::VoicePort& inner, PlayCallback onPlay) : inner_(inner), onPlay_(std::move(onPlay)) {}

    void play(const std::string& voice, const domain::PhraseId& phrase) override {
        onPlay_(voice, phrase, duration(voice, phrase), false);
    }
    void playCabin(const std::string& voice, const domain::PhraseId& phrase) override {
        onPlay_(voice, phrase, duration(voice, phrase), true);
    }
    [[nodiscard]] std::optional<int> durationMs(const std::string& voice,
                                                const domain::PhraseId& phrase) const override {
        return inner_.durationMs(voice, phrase);
    }
    [[nodiscard]] std::optional<std::string> text(const domain::PhraseId& phrase) const override {
        return inner_.text(phrase);
    }
    void stop() override {}
    void setVolume(double) override {}
    void setCabinVolume(double) override {}
    void setLanguage(const std::string& language) override { inner_.setLanguage(language); }

private:
    /** The real duration; a missing recording lasts as long as its text takes to be read (see QtVoicePlayer) */
    [[nodiscard]] int duration(const std::string& voice, const domain::PhraseId& phrase) const {
        if (const auto ms = inner_.durationMs(voice, phrase)) {
            return *ms;
        }
        const auto text = inner_.text(phrase);
        return text ? app::estimatedSpeechMs(*text) : app::SpeechQueue::UNKNOWN_DURATION_MS;
    }

    app::VoicePort& inner_;
    PlayCallback onPlay_;
};

struct Row {
    TimeMs time = 0;
    int rank = RankOutput;
    int seq = 0;
    std::string who;
    std::string kind;
    std::string detail;
    std::optional<FlightPhase> phase;
    bool action = false;
    int batch = -1;
    bool burst = false;
    bool repeat = false;
    /** A primitive following the previous one of the same gesture (the guard of a switch, ...) */
    bool continues = false;
    bool talking = false;
};

std::string clockText(TimeMs ms) {
    const TimeMs tenths = ms / 100;
    char text[32];
    std::snprintf(text, sizeof(text), "T+%02d:%02d.%d", static_cast<int>(tenths / 600),
                  static_cast<int>(tenths / 10 % 60), static_cast<int>(tenths % 10));
    return text;
}

std::string seconds(TimeMs ms) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(ms) / 1000.0);
    return text;
}

std::string number(double value) {
    char text[48];
    std::snprintf(text, sizeof(text), "%g", value);
    return text;
}

std::string describe(const domain::CockpitAction& action) {
    using Kind = domain::CockpitAction::Kind;
    switch (action.kind) {
        case Kind::SetVariable: return "SET " + action.name + " = " + number(action.value);
        case Kind::StepVariable: return "STEP " + action.name + " += " + number(action.value);
        case Kind::InputEvent: return "INPUT B:" + action.name + " = " + number(action.value);
        case Kind::KeyEvent: break;
    }
    std::string text = "KEY " + action.name;
    if (action.value != 0.0 || action.value2 != 0.0) {
        text += " (" + number(action.value) + ", " + number(action.value2) + ")";
    }
    return text;
}

bool contains(const std::vector<std::string>& list, const std::string& value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

/** The flight: the crew on the simulated aircraft, the recorder of the timeline and the scripted captain */
class Timeline {
public:
    Timeline(const TimelineOptions& options, const QString& settingsFile)
        : options_(options),
          player_(options.voicesDir),
          voices_(player_, [this](const std::string& voice, const domain::PhraseId& phrase, int ms, bool cabin) {
              spoke(voice, phrase, ms, cabin);
          }),
          settingsRepository_(settingsFile),
          scenario_(simulator_),
          fenix_(options.aircraft == "a32x"),
          cabinPanel_(std::make_shared<SimulatedCabinPanel>(simulator_)) {
        app::Settings settings;
        settings.volume = 0.0;
        settings.cabinCrew = options.cabinCrew;
        settings.dispatcher = options.dispatcher;
        if (options.ivao) {
            settings.ssrPolicy = app::SsrPolicy::Ivao;
        }
        settingsRepository_.save(settings);
        settings_ = settings;
        if (fenix_) {
            registry_.add(std::make_unique<a32x::A32xModule>(cabinPanel_));
            simulator_.setPreset(SimulatedAircraft::PRESET_FENIX_A320);
            scenario_.setAirframe(FlightScenario::Airframe::A320);
        } else {
            registry_.add(std::make_unique<b38m::B38mModule>());
        }
        session_ = std::make_unique<app::CrewSession>(simulator_, voices_, settingsRepository_, clock_, registry_);

        simulator_.setActionObserver([this](const domain::CockpitActions& actions) { executed(actions); });
        QObject::connect(&simulator_, &SimulatedAircraft::valueChanged, &simulator_,
                         [this](const QString& name, double value) { aircraftChanged(name, value); });
        QObject::connect(&scenario_, &FlightScenario::stepChanged, &scenario_, [this](FlightScenario::Step step) {
            if (recording_) {
                add("scenario", "step", "Scenario step: " + FlightScenario::stepName(step).toStdString(), RankPilot);
            }
        });
    }

    /** Flies the flight; the message of the failure, empty when it reached its end */
    std::string fly();
    void write(const std::string& failure);

private:
    // --- Recording --------------------------------------------------------------------------------------------------
    Row& add(const std::string& who, const std::string& kind, const std::string& detail, int rank,
             std::optional<FlightPhase> phase = std::nullopt) {
        Row row;
        row.time = clock_.nowMs();
        row.rank = rank;
        row.seq = static_cast<int>(rows_.size());
        row.who = who;
        row.kind = kind;
        row.detail = detail;
        row.phase = phase;
        lastRowMs_ = row.time;
        rows_.push_back(std::move(row));
        return rows_.back();
    }

    void executed(const domain::CockpitActions& actions) {
        if (!recording_) {
            return;
        }
        // a switch held down is written again at every step: the repeat is not a new action
        const bool repeat = actions == lastBatch_;
        lastBatch_ = actions;
        const int batch = nextBatch_++;
        const TimeMs now = clock_.nowMs();
        for (const auto& action : actions) {
            if (action.name == app::CrewSession::INPUT_FOCUS_VARIABLE ||
                action.name == app::CrewSession::LOAD_SHEET_REQUEST_VARIABLE) {
                continue;
            }
            Row& row = add("FO", "action", describe(action) + (repeat ? " (hold, repeated)" : ""), RankOutput);
            row.action = !repeat;
            row.repeat = repeat;
            row.continues = action.continuesGesture;
            row.batch = batch;
            // while the first officer speaks (not at the start of his phrase, where the actions of the phrase run)
            row.talking = now > speechStart_[domain::Seat::FirstOfficer] && now < speechEnd_[domain::Seat::FirstOfficer];
        }
    }

    void spoke(const std::string& voice, const domain::PhraseId& phrase, int durationMs, bool cabin) {
        const TimeMs now = clock_.nowMs();
        if (voice == app::Settings::dispatcherVoiceName()) {
            // the dispatcher in the cockpit: in turn with the crew
            lastSpeechEnd_ = std::max(lastSpeechEnd_, now + durationMs);
            if (recording_) {
                add("DI", "speech", "\"" + voices_.text(phrase).value_or("?") + "\" (" + phrase + ") [" + seconds(durationMs) + " s]",
                    RankOutput);
            }
            return;
        }
        if (voice == app::EFFECTS_VOICE || voice.starts_with("attendant")) {
            // the cabin crew: FA on the interphone, PA on the cabin channel (in parallel, the crew does not wait), FX effects
            const bool effect = voice == app::EFFECTS_VOICE;
            if (!cabin) {
                lastSpeechEnd_ = std::max(lastSpeechEnd_, now + durationMs);
            }
            if (recording_) {
                const std::string who = effect ? "FX" : (cabin ? "PA" : "FA");
                const auto text = voices_.text(phrase);
                add(who, effect ? "effect" : "speech",
                    effect ? phrase + (cabin ? " (cabin channel)" : "") + " [" + seconds(durationMs) + " s]"
                           : "\"" + text.value_or("?") + "\" (" + phrase + ") [" + seconds(durationMs) + " s]",
                    RankOutput);
            }
            return;
        }
        const domain::Seat seat = voice == settings_.captainVoice ? domain::Seat::Captain : domain::Seat::FirstOfficer;
        if (phrase == "cabinSecure") {
            cabinSecureHeard_ = true;
        }
        speechStart_[seat] = now;
        speechEnd_[seat] = now + durationMs;
        lastSpeechEnd_ = std::max(lastSpeechEnd_, now + durationMs);
        if (!recording_) {
            return;
        }
        const auto text = voices_.text(phrase);
        add(std::string(domain::toString(seat)), "speech",
            "\"" + text.value_or("?") + "\" (" + phrase + ") [" + seconds(durationMs) + " s]", RankOutput);
    }

    void aircraftChanged(const QString& qname, double value) {
        if (!recording_) {
            return;
        }
        static const std::set<std::string> watchedFenix = {
            "L:S_MIP_PARKING_BRAKE",          "A:SIM ON GROUND",
            "L:I_OH_ELEC_APU_START_U",
            "A:GENERAL ENG COMBUSTION:1",     "A:GENERAL ENG COMBUSTION:2",
            "A:TURB ENG REVERSE NOZZLE PERCENT:1", "A:SPOILERS LEFT POSITION",
            "A:GEAR POSITION:0",              "A:INTERACTIVE POINT OPEN:0",
            "SIM:JETWAY ATTACHED",            "SIM:STAIRS ATTACHED",
            SimulatedCabinPanel::CABIN_READY,
        };
        static const std::set<std::string> watched = {
            "A:BRAKE PARKING POSITION",       "A:SIM ON GROUND",
            "A:GENERAL ENG STARTER:1",        "A:GENERAL ENG STARTER:2",
            "A:GENERAL ENG COMBUSTION:1",     "A:GENERAL ENG COMBUSTION:2",
            "A:TURB ENG REVERSE NOZZLE PERCENT:1", "A:SPOILERS HANDLE POSITION",
            "A:INTERACTIVE POINT OPEN:0",     "SIM:JETWAY ATTACHED",
            "SIM:STAIRS ATTACHED",
        };
        const std::string name = qname.toStdString();
        if ((fenix_ ? watchedFenix : watched).contains(name)) {
            add("scenario", "aircraft", name + " = " + number(value), RankPilot);
        }
    }

    void pilotAction(const std::string& detail) { add("pilot", "action", detail, RankPilot); }

    /** The captain sets a switch of the cockpit himself */
    void pilotSets(const std::string& variable, double value, const std::string& what) {
        simulator_.setValue(variable, value);
        pilotAction(what + " (" + variable + " = " + number(value) + ")");
    }

    void afterTick();
    void newLogEntries(const std::deque<app::LogEntry>& log);

    // --- Scripted captain -------------------------------------------------------------------------------------------
    struct Gate {
        TimeMs since = -1;
        TimeMs delay = 0;
    };

    /** The condition has held for the human delay of the gate; resets when it does not hold */
    bool held(const std::string& key, bool condition, TimeMs delay) {
        Gate& gate = gates_[key];
        if (!condition) {
            gate.since = -1;
            return false;
        }
        const TimeMs now = clock_.nowMs();
        if (gate.since < 0) {
            gate.since = now;
            gate.delay = delay < 0 ? humanDelay() : delay;
        }
        return now - gate.since >= gate.delay;
    }
    void fire(const std::string& key) { gates_[key].since = -1; }

    /** 1.5 to 2.5 s, deterministic */
    TimeMs humanDelay() {
        static constexpr std::array<TimeMs, 8> delays = {1500, 2200, 1800, 2500, 2000, 1600, 2400, 1900};
        return delays[humanIndex_++ % delays.size()];
    }

    void press(const std::string& what) {
        session_->pressPrimary();
        add("pilot", "order", "PRIMARY: " + what, RankPilot);
        noPressUntil_ = clock_.nowMs() + 1200;
    }

    void pilot();
    void pilotFenix();
    /** --go-around: on the short final with the gear down the captain calls the go-around once (SECONDARY button) */
    void goAroundPilot();
    void flightControlCheck();
    void fenixFlightControlCheck();
    void fenixBrakeCheck();
    void initializeCockpit();

    TimelineOptions options_;
    ManualClock clock_;
    SimulatedAircraft simulator_;
    infra::QtVoicePlayer player_;
    TimingVoice voices_;
    infra::JsonSettingsRepository settingsRepository_;
    app::Settings settings_;
    app::AircraftRegistry registry_;
    FlightScenario scenario_;
    /** The Fenix A320 flight (--aircraft a32x) instead of the 737 one */
    bool fenix_;
    /** The FAP of the Fenix (no network in the testbench), given to the A32X module */
    std::shared_ptr<SimulatedCabinPanel> cabinPanel_;
    std::unique_ptr<app::CrewSession> session_;

    // recorder
    std::vector<Row> rows_;
    bool recording_ = false;
    TimeMs t0_ = 0;
    int nextBatch_ = 0;
    domain::CockpitActions lastBatch_;
    std::map<domain::Seat, TimeMs> speechStart_;
    std::map<domain::Seat, TimeMs> speechEnd_;
    TimeMs lastSpeechEnd_ = 0;
    TimeMs lastRowMs_ = 0;
    std::size_t firstUnassigned_ = 0;
    std::deque<app::LogEntry> previousLog_;
    std::string lastFlowText_;
    std::string lastChecklistText_;

    // pilot
    std::map<std::string, Gate> gates_;
    std::size_t humanIndex_ = 0;
    TimeMs noPressUntil_ = 0;
    std::string lastActionLabel_;
    std::map<std::string, TimeMs> lastOrderMs_;
    bool briefedTakeoff_ = false;
    bool cabinSecureHeard_ = false;
    TimeMs briefTryMs_ = -100000;
    bool beaconOn_ = false;
    bool sawBeforeStartFlow_ = false;
    bool leverMoved_[2] = {false, false};
    bool taxiLightsAsked_ = false;
    bool taxiStarted_ = false;
    TimeMs taxiStartAt_ = -1;
    TimeMs takeoffRollAt_ = -1;
    bool descentStarted_ = false;
    bool goAroundCalled_ = false;
    bool taxiLightsOffPressed_ = false;
    bool parked_ = false;
    bool shutDown_ = false;
    TimeMs checkStart_ = -1;
    std::size_t checkStep_ = 0;
    bool sawParking_ = false;
    bool sawSecuring_ = false;
    bool finished_ = false;
    TimeMs finishedAt_ = 0;
    std::string failure_;
    // Fenix pilot
    bool engineStartBegan_ = false;
    bool secondEngineStarted_ = false;
    bool spoilersDisarmed_ = false;
    /** The captain starts the APU and sets the seat belts himself during the preflight */
    bool apuStarted_ = false;
    bool apuStartPressed_ = false;
    bool seatBeltsSet_ = false;
    bool fuelPumpsSet_ = false;
    bool beaconOffSet_ = false;
    TimeMs brakeCheckStart_ = -1;
    std::size_t brakeCheckStep_ = 0;
};

void parkAircraft(SimulatedAircraft& simulator, bool night) {
    // a cold and dark aircraft on the ramp: lights and heating off (these switches are 1 = OFF), gear down, flaps up
    for (const auto name : {var::TaxiLight, var::WingLight, var::WheelWellLight, var::LandingLightLeft,
                            var::LandingLightRight, var::RunwayTurnoffLeft, var::RunwayTurnoffRight, var::ProbeHeatA,
                            var::ProbeHeatB, var::WindowHeatLeftSide, var::WindowHeatLeftForward,
                            var::WindowHeatRightForward, var::WindowHeatRightSide, var::EngineAntiIce1,
                            var::EngineAntiIce2, var::WingAntiIce, var::Battery, var::CabinUtility,
                            var::IfePassengerSeats, var::HydEngine1Pump, var::HydEngine2Pump, var::HydElectric1Pump,
                            var::HydElectric2Pump}) {
        simulator.setValue(std::string(name), 1.0);
    }
    // switches of the panels the first officer sets: 1 OFF for the 0 ON switches, positions not yet the SOP ones
    for (const auto name : {var::YawDamper, var::LogoLight, var::FuelPumpForward1, var::FuelPumpAft1,
                            var::FuelPumpForward2, var::FuelPumpAft2, var::FuelPumpCenterLeft,
                            var::FuelPumpCenterRight, var::RecircFan1, var::RecircFan2, var::EngineBleed1,
                            var::EngineBleed2, var::ApuBleed, var::Generator1, var::Generator2, var::ApuGenerator1,
                            var::ApuGenerator2, var::WeatherRadarTest, var::Lnav, var::FlightDirector1,
                            var::FlightDirector2, var::Autothrottle, var::VorAdf1FirstOfficer,
                            var::VorAdf2FirstOfficer, var::VorAdf1Captain, var::VorAdf2Captain}) {
        simulator.setValue(std::string(name), 1.0);
    }
    // the flight directors and the autothrottle are 0 OFF; the pointers are OFF at 1 (set above), LNAV is released
    for (const auto name : {var::FlightDirector1, var::FlightDirector2, var::Autothrottle, var::Lnav}) {
        simulator.setValue(std::string(name), 0.0);
    }
    simulator.setValue(std::string(var::NoSmoking), b38m::passengerSign::On);
    simulator.setValue(std::string(var::FastenBelts), b38m::passengerSign::On);
    simulator.setValue(std::string(var::LeftPack), b38m::pack::Off);
    simulator.setValue(std::string(var::RightPack), b38m::pack::Off);
    simulator.setValue(std::string(var::IsolationValve), b38m::isolationValve::Closed);
    simulator.setValue(std::string(var::Course1), 270.0);
    simulator.setValue(std::string(var::Course2), 90.0);
    simulator.setValue(std::string(var::PositionLight), b38m::positionLight::Off);
    simulator.setValue(std::string(var::Autobrake), 1.0);
    simulator.setValue(std::string(var::EngineStartSwitch1), b38m::ignition::Off);
    simulator.setValue(std::string(var::EngineStartSwitch2), b38m::ignition::Off);
    simulator.setValue(std::string(var::GearHandleDown), 1.0);
    simulator.setValue(std::string(var::FlapsHandleIndex), 0.0);
    simulator.setValue(std::string(var::FuelQuantity), 12400.0);
    // load sheet: a loaded aircraft, 137 passengers in two sections and two holds
    simulator.setValue(std::string(var::TotalWeight), 12400.0 + 41900.0 + 165.0 + 11508.0 + 2980.0);
    simulator.setValue(std::string(var::EmptyWeight), 41900.0);
    simulator.setValue(std::string(var::MaxGrossWeight), 82191.0);
    simulator.setValue(std::string(var::CgPercent), 23.4);
    simulator.setValue(std::string(var::PayloadStationCount), 6.0);
    const struct {
        const char* name;
        double kg;
    } stations[] = {{"PILOT", 80.0},        {"COPILOT", 85.0},       {"ECONOMY FWD", 4620.0},
                    {"ECONOMY AFT", 6888.0}, {"CARGO FWD", 1480.0}, {"CARGO AFT", 1500.0}};
    for (std::size_t i = 0; i < 6; ++i) {
        simulator.setValue(std::string(var::PayloadStationWeight[i]), stations[i].kg);
        simulator.setText(std::string(var::PayloadStationName[i]), stations[i].name);
    }
    simulator.setValue(std::string(var::ZuluYear), 2026.0);
    simulator.setValue(std::string(var::ZuluMonth), 12.0);
    simulator.setValue(std::string(var::ZuluDay), 9.0);
    simulator.setValue(std::string(var::ZuluTime), 10.0 * 3600.0 + 45.0 * 60.0);
    simulator.setText(std::string(var::AtcId), "EC-LAE");
    simulator.setText(std::string(var::AtcAirline), "LAE");
    simulator.setText(std::string(var::AtcFlightNumber), "1234");
    simulator.setValue(std::string(var::Heading), 270.0);
    simulator.setValue(std::string(var::Qnh), 1017.0);
    simulator.setValue(std::string(var::QnhFirstOfficer), 1017.0);
    simulator.setValue(std::string(var::BeaconLight), 0.0);
    simulator.setValue(std::string(var::TimeOfDay), night ? 3.0 : 1.0);
}

void Timeline::initializeCockpit() {
    if (fenix_) {
        initializeParkedFenix(simulator_, options_.night);
    } else {
        parkAircraft(simulator_, options_.night);
    }
    scenario_.setClimbEnd(CLIMB_END_RA);
    scenario_.setHold(FlightScenario::Step::Cruise, true);
    scenario_.setHold(FlightScenario::Step::TaxiIn, true);
    // the engines start when the first officer sets their start switch to GND, on the order of the captain
    scenario_.setEngineStartFollowsSwitches(true);
}

void Timeline::newLogEntries(const std::deque<app::LogEntry>& log) {
    const auto same = [](const app::LogEntry& a, const app::LogEntry& b) {
        return a.time == b.time && a.kind == b.kind && a.text == b.text;
    };
    if (log.size() == previousLog_.size() && (log.empty() || same(log.back(), previousLog_.back()))) {
        return;
    }
    // the log is a window on the entries: the new ones follow the longest tail of the previous log found at its start
    std::size_t known = std::min(log.size(), previousLog_.size());
    for (; known > 0; --known) {
        bool match = true;
        for (std::size_t i = 0; i < known && match; ++i) {
            match = same(previousLog_[previousLog_.size() - known + i], log[i]);
        }
        if (match) {
            break;
        }
    }
    for (std::size_t i = known; i < log.size(); ++i) {
        const auto& entry = log[i];
        if (entry.kind == app::LogEntry::Kind::Speech) {
            continue;  // recorded when started, with its duration
        }
        const TimeMs saved = clock_.nowMs();
        std::string kind = "event";
        std::string who = "crew";
        int rank = RankEvent;
        std::optional<FlightPhase> phase;
        const std::string& text = entry.text;
        if (entry.kind == app::LogEntry::Kind::Info) {
            who = "session";
            kind = "info";
        } else if (text.starts_with("Phase")) {
            kind = "phase";
            rank = RankPhase;
            for (int p = 0; p <= static_cast<int>(FlightPhase::Securing); ++p) {
                if (text.ends_with(domain::toString(static_cast<FlightPhase>(p)))) {
                    phase = static_cast<FlightPhase>(p);
                }
            }
        } else if (text.starts_with("Flow")) {
            kind = "flow";
        } else if (text.starts_with("Checklist")) {
            kind = "checklist";
        } else if (text.starts_with("Check:")) {
            kind = "check";
        } else if (text.starts_with("Order")) {
            kind = "order";
        }
        Row& row = add(who, kind, text, rank, phase);
        row.time = std::min(entry.time, saved);
    }
    previousLog_ = log;
}

void Timeline::afterTick() {
    if (!recording_) {
        return;
    }
    const auto& status = session_->status();
    newLogEntries(status.log);

    const std::string flow = status.flowName.empty() ? "" : status.flowName + " / " + status.flowItem;
    if (flow != lastFlowText_) {
        lastFlowText_ = flow;
        if (!status.flowItem.empty()) {
            add("FO", "flow item", flow, RankItem);
        }
    }
    std::string checklist;
    if (!status.checklistItem.empty()) {
        checklist = status.checklistName + " / " + status.checklistItem;
        if (status.checklistStep == domain::ChecklistStep::AwaitingResponse) {
            checklist += " -- awaiting the response of the captain";
        } else if (status.checklistStep == domain::ChecklistStep::Discrepancy) {
            checklist += " -- DISCREPANCY";
        }
    }
    if (checklist != lastChecklistText_) {
        lastChecklistText_ = checklist;
        if (!checklist.empty()) {
            add("FO", "checklist item", checklist, RankItem);
        }
    }

    // the rows of this tick without a phase are in the phase the crew is in now
    for (std::size_t i = firstUnassigned_; i < rows_.size(); ++i) {
        if (!rows_[i].phase) {
            rows_[i].phase = status.phase;
        }
    }
    firstUnassigned_ = rows_.size();
}

void Timeline::flightControlCheck() {
    // the captain moves the yoke forward, aft, neutral, then the same for the ailerons and the rudder
    struct Move {
        std::string_view variable;
        double value;
        const char* what;
    };
    static constexpr Move moves[] = {
        {var::YokeY, -1.0, "yoke full forward"},  {var::YokeY, 1.0, "yoke full aft"},
        {var::YokeY, 0.0, "yoke neutral"},        {var::YokeX, -1.0, "yoke full left"},
        {var::YokeX, 1.0, "yoke full right"},     {var::YokeX, 0.0, "yoke neutral"},
        {var::RudderPedal, -1.0, "rudder full left"}, {var::RudderPedal, 1.0, "rudder full right"},
        {var::RudderPedal, 0.0, "rudder neutral"},
    };
    const TimeMs now = clock_.nowMs();
    if (checkStart_ < 0) {
        checkStart_ = now;
        checkStep_ = 0;
    }
    constexpr TimeMs FIRST_MOVE_MS = 2000;
    constexpr TimeMs MOVE_MS = 1100;
    while (checkStep_ < std::size(moves) &&
           now - checkStart_ >= FIRST_MOVE_MS + static_cast<TimeMs>(checkStep_) * MOVE_MS) {
        const auto& move = moves[checkStep_++];
        pilotSets(std::string(move.variable), move.value, move.what);
    }
}

void Timeline::pilot() {
    const TimeMs now = clock_.nowMs();
    const auto& status = session_->status();
    const FlightPhase phase = status.phase;
    const bool foIdle = status.flowName.empty() && status.runningCheck.empty() &&
                        status.checklistStep == domain::ChecklistStep::None;
    const bool quiet = now >= lastSpeechEnd_ + 400;
    const bool canPress = quiet && now >= noPressUntil_;
    const auto checklistDone = [&](const std::string& id) { return contains(status.doneChecklists, id); };

    if (!status.runningCheck.empty()) {
        flightControlCheck();
    } else {
        checkStart_ = -1;
    }

    // Scenario steps and cockpit actions of the captain
    if (takeoffRollAt_ >= 0 && now >= takeoffRollAt_) {
        takeoffRollAt_ = -1;
        pilotAction("Advances the thrust levers to takeoff thrust");
        scenario_.start(FlightScenario::Step::TakeoffRoll);
    }
    if (taxiStartAt_ >= 0 && now >= taxiStartAt_) {
        taxiStartAt_ = -1;
        pilotAction("Releases the parking brake and taxies");
        scenario_.start(FlightScenario::Step::Taxi);
    }

    // the dispatcher brought the load sheet: the captain reviews it and signs half a minute later
    if (held("signLoadSheet", status.loadSheetAvailable && !status.loadSheetSigned, 30000)) {
        fire("signLoadSheet");
        pilotAction("Reviews the load sheet in the window and signs it as \"J. Mba\"");
        session_->signLoadSheet("J. Mba");
    }

    // Takeoff briefing during the preflight
    if (!briefedTakeoff_ && status.takeoffBriefingAvailable && !status.takeoffBriefingDone &&
        now - t0_ >= 20000 && now - briefTryMs_ >= 5000 && quiet) {
        briefTryMs_ = now;
        briefedTakeoff_ = true;
        pilotAction("Takeoff briefing (runway 27L, flaps 5, initial altitude 5000, QNH 1013, V1/VR/V2 140/145/150, "
                    "cruise FL350, landing elevation 500, anti-ice OFF, packs OFF, start sequence 2 then 1)");
        session_->performBriefing(domain::BriefingKind::Takeoff, {{"runway", "27L"},
                                                                  {"sid", "LARA2A"},
                                                                  {"initialAltitude", "5000"},
                                                                  {"qnh", "1013"},
                                                                  {"flaps", "5"},
                                                                  {"v1", "140"},
                                                                  {"vr", "145"},
                                                                  {"v2", "150"},
                                                                  {"thrust", "TO-1"},
                                                                  {"antiIce", "OFF"},
                                                                  {"packs", "OFF"},
                                                                  {"startSequence", "2 then 1"},
                                                                  {"cruiseAltitude", "FL350"},
                                                                  {"landingElevation", "500"},
                                                                  {"engineFailure", "STANDARD"},
                                                                  {"threats", "NONE"}});
        noPressUntil_ = now + 1200;
    }

    // Approach briefing in the cruise
    if (phase == FlightPhase::Cruise && status.approachBriefingAvailable && !status.approachBriefingDone &&
        held("approachBriefing", quiet && foIdle, 20000)) {
        fire("approachBriefing");
        pilotAction(std::string("Approach briefing (runway 09, ILS, minimums 200, flaps 30, autobrake 2, VREF 142, ") +
                    (options_.lastFlight ? "last flight YES)" : "last flight NO)"));
        session_->performBriefing(domain::BriefingKind::Approach, {{"runway", "09"},
                                                                   {"approach", "ILS"},
                                                                   {"minimums", "200"},
                                                                   {"flaps", "30"},
                                                                   {"autobrake", "2"},
                                                                   {"vref", "142"},
                                                                   {"goAroundAltitude", "3000"},
                                                                   {"lastFlight", options_.lastFlight ? "YES" : "NO"},
                                                                   {"threats", "NONE"}});
        noPressUntil_ = now + 1200;
    }

    // The beacon is switched on after the before start checklist, then the engines are started
    if (phase == FlightPhase::BeforeStart && !beaconOn_ && checklistDone(b38m::checklist::BeforeStart) &&
        held("beacon", quiet, 2000)) {
        beaconOn_ = true;
        pilotSets(std::string(var::BeaconLight), 1.0, "Beacon ON");
        pilotSets(std::string(var::FastenBelts), b38m::passengerSign::On, "Fasten belts ON (captain)");
    }
    if (status.flowName == "Before start") {
        sawBeforeStartFlow_ = true;
    }
    // The captain orders the engine start with the primary button (generic loop below): the first officer sets the start
    // switch to GND, the captain moves the start lever to IDLE at 25 % N2 (the simulated starter is engaged)
    for (int engine = 1; engine <= 2; ++engine) {
        const bool starterOn = simulator_.value(std::string(engine == 1 ? var::Engine1Starter : var::Engine2Starter)) > 0.5;
        if (starterOn && !leverMoved_[engine - 1]) {
            leverMoved_[engine - 1] = true;
            pilotAction("Moves the engine start lever " + std::to_string(engine) + " to IDLE (starter engaged)");
        }
    }

    // After the before taxi checklist: "Clear on the left" (taxi lights), then off the brake and taxi
    if (phase == FlightPhase::AfterStart && checklistDone(b38m::checklist::BeforeTaxi) && taxiLightsAsked_ &&
        !taxiStarted_ && held("taxi", foIdle && quiet, 1500)) {
        taxiStarted_ = true;
        taxiStartAt_ = now + 500;
    }

    // The cruise is released when the descent checklist is read
    if (!descentStarted_ && checklistDone(b38m::checklist::Descent) &&
        held("descent", foIdle && quiet, 4000)) {
        descentStarted_ = true;
        pilotAction("Starts the descent (scenario Cruise -> Approach step)");
        scenario_.setHold(FlightScenario::Step::Cruise, false);
    }

    // After landing: once the taxi lights are off and the first officer is done, park, then shut the engines down
    if (!parked_ && taxiLightsOffPressed_ && scenario_.step() == FlightScenario::Step::TaxiIn &&
        held("park", foIdle && quiet, 5000)) {
        parked_ = true;
        pilotAction("Stops at the gate, sets the parking brake");
        scenario_.parkWithEnginesRunning();
    }
    if (parked_ && !shutDown_ && phase == FlightPhase::Parking && held("shutdown", foIdle && quiet, 4000)) {
        shutDown_ = true;
        pilotAction("Shuts the engines down (fuel control switches CUTOFF)");
        scenario_.shutDownEngines();
    }

    // Answer to the checklist item after the challenge of the first officer
    if (status.checklistStep != domain::ChecklistStep::None) {
        const std::string key = "respond:" + status.checklistName + "/" + status.checklistItem + "/" +
                                std::to_string(static_cast<int>(status.checklistStep));
        if (held(key, canPress, -1)) {
            fire(key);
            press("responds to " + status.checklistName + " / " + status.checklistItem);
        }
        return;
    }

    // Other requests and orders offered by the primary button
    if (status.nextAction != lastActionLabel_) {
        fire("act:" + lastActionLabel_);
        lastActionLabel_ = status.nextAction;
    }
    if (!status.nextAction.empty()) {
        const std::string key = "act:" + status.nextAction;
        const std::string& label = status.nextAction;
        const bool order = !label.ends_with("checklist");
        const bool repeatedTooSoon = order && lastOrderMs_.contains(label) && now - lastOrderMs_[label] < ORDER_REPEAT_MS;
        // the gear is called after the positive rate
        const bool airborne = label != "Gear up" || simulator_.value(std::string(var::OnGround)) == 0.0;
        // the captain does not take off before "Cabin secure"
        const bool cabinSecure = label != "Takeoff" || cabinSecureHeard_ || !settings_.cabinCrew;
        if (held(key, foIdle && canPress && !repeatedTooSoon && airborne && cabinSecure, -1)) {
            fire(key);
            lastOrderMs_[label] = now;
            press(label);
            if (label == "Takeoff") {
                takeoffRollAt_ = now + 1500;
            } else if (label == "Clear on the left") {
                taxiLightsAsked_ = true;
            } else if (label == "Taxi lights off") {
                taxiLightsOffPressed_ = true;
            }
        }
    }
}

void Timeline::fenixFlightControlCheck() {
    // the pilot flying moves the sidestick (pitch, then roll) and the pedals: full deflection each way, then neutral
    namespace fx = a32x::var;
    struct Move {
        std::string_view variable;
        double value;
        const char* what;
    };
    static constexpr Move moves[] = {
        {fx::ElevatorPosition, 1.0, "sidestick full back"},   {fx::ElevatorPosition, -1.0, "sidestick full forward"},
        {fx::ElevatorPosition, 0.0, "sidestick neutral"},     {fx::AileronPosition, -1.0, "sidestick full left"},
        {fx::AileronPosition, 1.0, "sidestick full right"},   {fx::AileronPosition, 0.0, "sidestick neutral"},
        {fx::RudderPosition, -1.0, "rudder full left"},       {fx::RudderPosition, 1.0, "rudder full right"},
        {fx::RudderPosition, 0.0, "rudder neutral"},
    };
    const TimeMs now = clock_.nowMs();
    if (checkStart_ < 0) {
        checkStart_ = now;
        checkStep_ = 0;
    }
    constexpr TimeMs FIRST_MOVE_MS = 2000;
    constexpr TimeMs MOVE_MS = 1100;
    while (checkStep_ < std::size(moves) &&
           now - checkStart_ >= FIRST_MOVE_MS + static_cast<TimeMs>(checkStep_) * MOVE_MS) {
        const auto& move = moves[checkStep_++];
        pilotSets(std::string(move.variable), move.value, move.what);
    }
}

void Timeline::fenixBrakeCheck() {
    // the pilot flying presses both brake pedals briefly (25 percent) and releases them
    namespace fx = a32x::var;
    struct Move {
        std::string_view variable;
        double value;
        const char* what;
    };
    static constexpr Move moves[] = {
        {fx::BrakeLeft, 0.25, "left brake pedal pressed briefly (25 percent)"},
        {fx::BrakeRight, 0.25, "right brake pedal pressed briefly (25 percent)"},
        {fx::BrakeLeft, 0.0, "left brake pedal released"},
        {fx::BrakeRight, 0.0, "right brake pedal released"},
    };
    const TimeMs now = clock_.nowMs();
    if (brakeCheckStart_ < 0) {
        brakeCheckStart_ = now;
        brakeCheckStep_ = 0;
    }
    constexpr TimeMs FIRST_MOVE_MS = 1500;
    constexpr TimeMs MOVE_MS = 700;
    while (brakeCheckStep_ < std::size(moves) &&
           now - brakeCheckStart_ >= FIRST_MOVE_MS + static_cast<TimeMs>(brakeCheckStep_) * MOVE_MS) {
        const auto& move = moves[brakeCheckStep_++];
        pilotSets(std::string(move.variable), move.value, move.what);
    }
}

void Timeline::pilotFenix() {
    namespace fx = a32x::var;
    const TimeMs now = clock_.nowMs();
    const auto& status = session_->status();
    const FlightPhase phase = status.phase;
    const bool foIdle = status.flowName.empty() && status.runningCheck.empty() &&
                        status.checklistStep == domain::ChecklistStep::None;
    const bool quiet = now >= lastSpeechEnd_ + 400;
    const bool canPress = quiet && now >= noPressUntil_;
    const auto checklistDone = [&](const std::string& id) { return contains(status.doneChecklists, id); };
    const auto value = [this](std::string_view name) { return simulator_.value(std::string(name)); };

    if (status.runningCheck == a32x::FLIGHT_CONTROL_CHECK_ID) {
        fenixFlightControlCheck();
    } else {
        checkStart_ = -1;
    }
    if (status.runningCheck == a32x::BRAKE_CHECK_ID) {
        fenixBrakeCheck();
    } else {
        brakeCheckStart_ = -1;
    }

    // Scenario steps driven by the pilot flying
    if (takeoffRollAt_ >= 0 && now >= takeoffRollAt_) {
        takeoffRollAt_ = -1;
        pilotAction("Sets the thrust levers to FLX/MCT (takeoff roll)");
        scenario_.start(FlightScenario::Step::TakeoffRoll);
    }
    if (taxiStartAt_ >= 0 && now >= taxiStartAt_) {
        taxiStartAt_ = -1;
        pilotAction("Releases the parking brake and taxies");
        scenario_.start(FlightScenario::Step::Taxi);
    }

    // the dispatcher brought the load sheet: the pilot reviews it and signs half a minute later
    if (held("signLoadSheet", status.loadSheetAvailable && !status.loadSheetSigned, 30000)) {
        fire("signLoadSheet");
        pilotAction("Reviews the load sheet in the window and signs it as \"J. Mba\"");
        session_->signLoadSheet("J. Mba");
    }

    // The captain starts the APU himself (master, START 30 s later, bleed) about 6 minutes before the end of the preflight,
    // switches the fuel pumps on (his call) and sets the seat belts before the start: the first officer does none of these
    if (phase == FlightPhase::Preflight && status.preflightDurationS > 0) {
        if (!apuStarted_ && status.preflightRemainingS <= 360) {
            apuStarted_ = true;
            pilotSets(std::string(fx::ApuMaster), 1.0, "APU MASTER ON");
        }
        if (apuStarted_ && !apuStartPressed_ && status.preflightRemainingS <= 330) {
            apuStartPressed_ = true;
            pilotSets(std::string(fx::ApuStart), value(fx::ApuStart) + 2.0, "APU START clicked (press and release)");
            pilotSets(std::string(fx::ApuBleed), 1.0, "APU BLEED ON");
        }
        if (!fuelPumpsSet_ && status.preflightRemainingS <= 300) {
            fuelPumpsSet_ = true;
            for (const auto pump : fx::FuelPumps) {
                simulator_.setValue(std::string(pump), 1.0);
            }
            pilotAction("Fuel pumps ON (captain's call, L:S_OH_FUEL_* = 1)");
        }
        if (!seatBeltsSet_ && status.preflightRemainingS <= 240) {
            seatBeltsSet_ = true;
            pilotSets(std::string(fx::Signs), 1.0, "SEAT BELTS ON");
        }
    }

    // Departure briefing during the preflight
    if (!briefedTakeoff_ && status.takeoffBriefingAvailable && !status.takeoffBriefingDone &&
        now - t0_ >= 20000 && now - briefTryMs_ >= 5000 && quiet) {
        briefTryMs_ = now;
        briefedTakeoff_ = true;
        pilotAction("Departure briefing (runway 27L, SID LARA2A, initial altitude 5000, transition altitude 6000, "
                    "CONF 2, FLEX 58, V1/VR/V2 140/145/150, packs OFF)");
        session_->performBriefing(domain::BriefingKind::Takeoff, {{"runway", "27L"},
                                                                  {"sid", "LARA2A"},
                                                                  {"initialAltitude", "5000"},
                                                                  {"transitionAltitude", "6000"},
                                                                  {"conf", "2"},
                                                                  {"flex", "58"},
                                                                  {"v1", "140"},
                                                                  {"vr", "145"},
                                                                  {"v2", "150"},
                                                                  {"packs", "OFF"},
                                                                  {"engineFailure", "STANDARD"},
                                                                  {"threats", "NONE"}});
        noPressUntil_ = now + 1200;
    }

    // Arrival briefing in the cruise
    if (phase == FlightPhase::Cruise && status.approachBriefingAvailable && !status.approachBriefingDone &&
        held("approachBriefing", quiet && foIdle, 20000)) {
        fire("approachBriefing");
        pilotAction(std::string("Arrival briefing (runway 09, transition level FL070, ILS, minimums 200, CONF FULL, autobrake MED, VAPP 138, "
                                "go-around altitude 3000, ") +
                    (options_.lastFlight ? "last flight YES)" : "last flight NO)"));
        session_->performBriefing(domain::BriefingKind::Approach, {{"runway", "09"},
                                                                   {"transitionLevel", "70"},
                                                                   {"approach", "ILS"},
                                                                   {"minimums", "200"},
                                                                   {"conf", "FULL"},
                                                                   {"autobrake", "MED"},
                                                                   {"vapp", "138"},
                                                                   {"goAroundAltitude", "3000"},
                                                                   {"lastFlight", options_.lastFlight ? "YES" : "NO"},
                                                                   {"threats", "NONE"}});
        noPressUntil_ = now + 1200;
    }

    // The cockpit preparation checklist is done: the push and start clearance, the captain switches the BEACON on (the first
    // officer's before start flow follows it)
    if (phase == FlightPhase::BeforeStart && !beaconOn_ && checklistDone(a32x::checklist::CockpitPreparation) &&
        held("beacon", quiet && foIdle, 3000)) {
        beaconOn_ = true;
        pilotSets(std::string(fx::Beacon), 1.0, "BEACON ON (push and start clearance)");
    }

    // Engine start: the pilot flying does it. ENG MODE to IGN/START and master 2 after the before start checklist, master 1
    // when engine 2 is stable
    if (phase == FlightPhase::BeforeStart && !engineStartBegan_ && checklistDone(a32x::checklist::BeforeStart) &&
        held("engineStart", quiet && foIdle, 3000)) {
        engineStartBegan_ = true;
        pilotSets(std::string(fx::EngineMode), 2.0, "ENG MODE selector to IGN/START");
        pilotSets(std::string(fx::EngineMaster2), 1.0, "ENG MASTER 2 ON");
    }
    if (engineStartBegan_ && !secondEngineStarted_ && value(fx::Engine2N2) >= 56.0 &&
        held("engineTwoStable", true, 3000)) {
        secondEngineStarted_ = true;
        pilotSets(std::string(fx::EngineMaster1), 1.0, "ENG MASTER 1 ON");
    }

    // After the after start checklist, the flight control check and "Clear on the left" (taxi lights): off the brake and
    // taxi (the brake check follows, then the taxi checklist)
    if (phase == FlightPhase::AfterStart && checklistDone(a32x::checklist::AfterStart) &&
        taxiLightsAsked_ && !taxiStarted_ && held("taxi", foIdle && quiet, 1500)) {
        taxiStarted_ = true;
        taxiStartAt_ = now + 500;
    }

    // The cruise is released when the approach checklist is read
    if (!descentStarted_ && checklistDone(a32x::checklist::Approach) && held("descent", foIdle && quiet, 4000)) {
        descentStarted_ = true;
        pilotAction("Starts the descent (scenario Cruise -> Approach step)");
        scenario_.setHold(FlightScenario::Step::Cruise, false);
        // the pilots' EFIS for the ILS (the flight directors are on since the cockpit preparation): the localizer scales, the
        // airport and waypoint options and the VOR needles (the first officer's side and the captain's); the after landing flow
        // switches them off again
        pilotSets(std::string(fx::LampLs1), 1.0, "LS 1 ON (ILS)");
        pilotSets(std::string(fx::LampLs2), 1.0, "LS 2 ON (ILS)");
        pilotSets(std::string(fx::EfisOptions[9].lamp), 1.0, "EFIS 1 ARPT ON");
        pilotSets(std::string(fx::EfisOptions[6].lamp), 1.0, "EFIS 1 WPT ON");
        pilotSets(std::string(fx::EfisOptions[4].lamp), 1.0, "EFIS 2 ARPT ON");
        pilotSets(std::string(fx::EfisNavSelectors[2]), 0.0, "EFIS 1 ADF/VOR 1 selector to a needle");
        pilotSets(std::string(fx::EfisNavSelectors[0]), 0.0, "EFIS 2 ADF/VOR 1 selector to a needle");
    }

    // The rollout: off the runway the pilot flying disarms the ground spoilers (the cue of the after landing flow)
    if (!spoilersDisarmed_ && phase == FlightPhase::Landing && value(fx::OnGround) > 0.5 &&
        value(fx::GroundSpeed) < 28.0 && held("spoilers", true, 1500)) {
        spoilersDisarmed_ = true;
        pilotSets(std::string(fx::Speedbrake), 1.0, "Retracts the speedbrake lever (ground spoilers disarmed)");
    }

    // After landing: once the after landing checklist is done and the taxi lights are off, park, then shut the engines down
    // and switch the beacon off (the first officer's shutdown flow follows both)
    if (!parked_ && phase == FlightPhase::AfterLanding && taxiLightsOffPressed_ &&
        scenario_.step() == FlightScenario::Step::TaxiIn && held("park", foIdle && quiet, 6000)) {
        parked_ = true;
        pilotAction("Stops at the gate, sets the parking brake");
        scenario_.parkWithEnginesRunning();
    }
    if (parked_ && !shutDown_ && phase == FlightPhase::Parking && held("shutdown", foIdle && quiet, 4000)) {
        shutDown_ = true;
        pilotSets(std::string(fx::EngineMaster1), 0.0, "ENG MASTER 1 OFF");
        pilotSets(std::string(fx::EngineMaster2), 0.0, "ENG MASTER 2 OFF");
    }
    if (shutDown_ && !beaconOffSet_ && held("beaconOff", quiet, 3000)) {
        beaconOffSet_ = true;
        pilotSets(std::string(fx::Beacon), 0.0, "BEACON OFF");
    }

    // Answer to the checklist item after the challenge of the pilot monitoring
    if (status.checklistStep != domain::ChecklistStep::None) {
        const std::string key = "respond:" + status.checklistName + "/" + status.checklistItem + "/" +
                                std::to_string(static_cast<int>(status.checklistStep));
        if (held(key, canPress, -1)) {
            fire(key);
            press("responds to " + status.checklistName + " / " + status.checklistItem);
        }
        return;
    }

    // Other requests and orders offered by the primary button
    if (status.nextAction != lastActionLabel_) {
        fire("act:" + lastActionLabel_);
        lastActionLabel_ = status.nextAction;
    }
    if (!status.nextAction.empty()) {
        const std::string key = "act:" + status.nextAction;
        const std::string& label = status.nextAction;
        const bool order = label.find("checklist") == std::string::npos && label != "Line-up" &&
                           label != "Flight control check" && label != "Brake check" && label != "Taxi lights off";
        const bool repeatedTooSoon = order && lastOrderMs_.contains(label) && now - lastOrderMs_[label] < ORDER_REPEAT_MS;
        const double ias = value(fx::IndicatedAirspeed);
        const bool airborne = value(fx::OnGround) == 0.0;
        // the pilot flying knows the limit speeds and the heights: the gear is called after the positive climb, the flaps
        // are extended below their limit speed, retracted above 400 ft
        bool possible = true;
        const bool approach = phase == FlightPhase::Approach || phase == FlightPhase::GoAround;
        if (label == "Gear up") {
            possible = airborne;
        } else if (label == "Flaps 1" || label == "Flaps 2" || label == "Flaps 3" || label == "Full flaps") {
            if (approach) {
                const double limit = label == "Flaps 1" ? 230.0 : label == "Flaps 2" ? 200.0 : label == "Flaps 3" ? 185.0 : 177.0;
                possible = ias <= limit;
            } else {
                possible = airborne && value(fx::RadioAltitude) > 450.0;
            }
        } else if (label == "Flaps 0") {
            possible = airborne && value(fx::RadioAltitude) > 450.0;
        } else if (label == "Gear down") {
            possible = ias <= 200.0;
        } else if (label == "COCKPIT PREPARATION checklist" && phase == FlightPhase::Preflight) {
            // offered during the preparation once the briefing is done: the captain asks for it when he has set the fuel
            // pumps and the seat belts (his panels)
            possible = seatBeltsSet_ && fuelPumpsSet_;
        }
        // the pilot does not take off before "Cabin secure"
        const bool cabinSecure = label != "Takeoff" || cabinSecureHeard_ || !settings_.cabinCrew;
        if (held(key, foIdle && canPress && !repeatedTooSoon && possible && cabinSecure, -1)) {
            fire(key);
            lastOrderMs_[label] = now;
            press(label);
            if (label == "Takeoff") {
                takeoffRollAt_ = now + 1500;
            } else if (label == "Clear on the left") {
                taxiLightsAsked_ = true;
            } else if (label == "Taxi lights off") {
                taxiLightsOffPressed_ = true;
            }
        }
    }
}

void Timeline::goAroundPilot() {
    namespace fx = a32x::var;
    if (!options_.goAround || goAroundCalled_ || scenario_.step() != FlightScenario::Step::Landing) {
        return;
    }
    const auto& status = session_->status();
    const std::string gear = std::string(fenix_ ? fx::GearPosition : var::GearHandleDown);
    const std::string radio = std::string(fenix_ ? fx::RadioAltitude : var::RadioAltitude);
    const double ra = simulator_.value(radio);
    if (ra > 700.0 || simulator_.value(gear) < 0.5 || status.phase == FlightPhase::GoAround ||
        !held("goAround", clock_.nowMs() > noPressUntil_, 1000)) {
        return;
    }
    fire("goAround");
    goAroundCalled_ = true;
    scenario_.goAround();
    session_->pressSecondary();
    add("pilot", "order", "SECONDARY: go-around (" + number(ra) + " ft radio altitude, gear down)", RankPilot);
    noPressUntil_ = clock_.nowMs() + 1200;
}

std::string Timeline::fly() {
    initializeCockpit();
    scenario_.start(FlightScenario::Step::Parked);

    const auto step = [this] {
        clock_.advance(STEP_MS);
        scenario_.tick(STEP_MS);
        session_->tick();
        afterTick();
    };
    for (int i = 0; i < 5; ++i) {
        step();
    }
    if (session_->status().moduleName.empty()) {
        return fenix_ ? "The Fenix A320 module was not activated" : "The 737 MAX module was not activated";
    }

    recording_ = true;
    t0_ = clock_.nowMs();
    lastRowMs_ = t0_;
    previousLog_ = session_->status().log;
    add("pilot", "action", "Starts the flight", RankPilot, FlightPhase::Preflight);
    session_->startFlight();

    while (true) {
        step();
        const auto& status = session_->status();
        const TimeMs now = clock_.nowMs();
        sawParking_ = sawParking_ || status.phase == FlightPhase::Parking;
        sawSecuring_ = sawSecuring_ || status.phase == FlightPhase::Securing;
        if (!finished_ && sawParking_ && status.phase == FlightPhase::Idle) {
            if (options_.lastFlight && !sawSecuring_) {
                return "The flight ended without securing the aircraft (last flight)";
            }
            finished_ = true;
            finishedAt_ = now;
        }
        if (finished_ && now - finishedAt_ >= TAIL_MS) {
            return {};
        }
        if (now - t0_ > TIME_LIMIT_MS) {
            return "Time limit of 3 simulated hours reached";
        }
        if (now - lastRowMs_ > QUIET_LIMIT_MS) {
            return "Stuck: nothing happened for 25 simulated minutes";
        }
        goAroundPilot();
        if (fenix_) {
            pilotFenix();
        } else {
            pilot();
        }
    }
}

void Timeline::write(const std::string& failure) {
    std::stable_sort(rows_.begin(), rows_.end(), [](const Row& a, const Row& b) {
        return a.time != b.time ? a.time < b.time : (a.rank != b.rank ? a.rank < b.rank : a.seq < b.seq);
    });

    // Bursts: gestures less than 300 ms after the previous one (the same tick included). The primitives of a gesture
    // (cover open, switch, cover close) are 250 ms apart by design: only the first one is compared, with the last
    // primitive of the previous gesture. "Multi-item" bursts mix actions of different items of a flow (or of a flow and
    // a speech), the others come from a single item.
    std::map<std::size_t, bool> burstStarts;  // first row of a burst -> multi-item
    {
        std::vector<std::size_t> current;
        TimeMs lastActionMs = 0;
        const auto close = [&] {
            if (current.size() >= 2) {
                std::set<int> batches;
                for (const auto index : current) {
                    rows_[index].burst = true;
                    batches.insert(rows_[index].batch);
                }
                burstStarts[current.front()] = batches.size() >= 2;
            }
            current.clear();
        };
        for (std::size_t i = 0; i < rows_.size(); ++i) {
            if (!rows_[i].action) {
                continue;
            }
            const TimeMs previousMs = lastActionMs;
            lastActionMs = rows_[i].time;
            if (rows_[i].continues) {
                continue;
            }
            if (!current.empty() && rows_[i].time - previousMs > BURST_GAP_MS) {
                close();
            }
            current.push_back(i);
        }
        close();
    }

    // Sections: one per run of rows in the same phase
    struct Section {
        FlightPhase phase;
        std::size_t first;
        std::size_t last;
        int actions = 0;
        int bursts = 0;
        int multiItemBursts = 0;
        int speech = 0;
    };
    std::vector<Section> sections;
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const FlightPhase phase = rows_[i].phase.value_or(FlightPhase::Idle);
        if (sections.empty() || sections.back().phase != phase) {
            sections.push_back({phase, i, i});
        }
        auto& section = sections.back();
        section.last = i;
        section.actions += rows_[i].action ? 1 : 0;
        section.speech += rows_[i].kind == "speech" ? 1 : 0;
        if (const auto burst = burstStarts.find(i); burst != burstStarts.end()) {
            ++section.bursts;
            section.multiItemBursts += burst->second ? 1 : 0;
        }
    }

    QFileInfo info(options_.file);
    QDir().mkpath(info.absolutePath());
    QFile file(options_.file);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        std::fprintf(stderr, "Cannot write %s\n", qPrintable(options_.file));
        return;
    }
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    const auto put = [&out](const std::string& text) { out << QString::fromStdString(text); };
    const auto escape = [](std::string text) {
        for (std::size_t pos = 0; (pos = text.find('|', pos)) != std::string::npos; pos += 2) {
            text.insert(pos, "\\");
        }
        return text;
    };

    out << "# Virtual Crew flight timeline\n\n";
    out << (fenix_ ? "Generated by `virtualcrew-testbench --timeline --aircraft a32x` (simulated time, real crew of the "
                     "Fenix A320, SimulatedAircraft + FlightScenario, scripted pilot flying).\n\n"
                   : "Generated by `virtualcrew-testbench --timeline` (simulated time, real crew of the 737 MAX, "
                     "SimulatedAircraft + FlightScenario, scripted captain).\n\n");
    out << "## Options\n\n";
    out << "- Lighting: " << (options_.night ? "night (E:TIME OF DAY 3)" : "day (E:TIME OF DAY 1)") << "\n";
    out << "- SSR policy: " << (options_.ivao ? "IVAO" : "VATSIM") << "\n";
    out << "- Cabin crew: " << (options_.cabinCrew ? "on" : "off") << "\n";
    out << "- Last flight of the day: " << (options_.lastFlight ? "yes" : "no") << "\n";
    out << "- Step: " << STEP_MS << " ms, voices: real durations, muted\n";
    out << "- Result: " << (failure.empty() ? "completed" : QString::fromStdString("FAILED: " + failure)) << "\n\n";
    out << "Legend: Δ = seconds since the previous row. ⚡ = gesture less than 300 ms after (or before) "
           "another gesture, the same tick included. A gesture is one movement of the hand: the primitive actions of a "
           "guard sequence (cover open, switch, cover close) are 250 ms apart by design and count as one gesture; hold "
           "repeats do not count (\"across items\" in the summary = the burst mixes gestures of different items). "
           "🗣 = action of the first officer while he is speaking (not counted at the start of his "
           "phrase). Actions of a phrase run when it starts.\n\n";

    TimeMs previous = t0_;
    for (const auto& section : sections) {
        const TimeMs start = rows_[section.first].time;
        out << "## " << QString::fromUtf8(domain::toString(section.phase).data(),
                                          static_cast<qsizetype>(domain::toString(section.phase).size()))
            << " (" << QString::fromStdString(clockText(start - t0_)) << ")\n\n";
        out << "| T | Δ (s) | who | kind | detail |\n|---|---|---|---|---|\n";
        for (std::size_t i = section.first; i <= section.last; ++i) {
            const Row& row = rows_[i];
            std::string detail = row.detail;
            if (row.burst) {
                detail = "⚡ " + detail;
            }
            if (row.talking) {
                detail = "\U0001F5E3 " + detail;
            }
            put("| " + clockText(row.time - t0_) + " | " + seconds(row.time - previous) + " | " + row.who + " | " +
                row.kind + " | " + escape(detail) + " |\n");
            previous = row.time;
        }
        out << "\n";
    }

    out << "## Summary\n\n| phase | from | duration (s) | actions | ⚡ bursts | across items | phrases |\n"
           "|---|---|---|---|---|---|---|\n";
    TimeMs lastTime = t0_;
    int totalActions = 0;
    int totalBursts = 0;
    for (std::size_t s = 0; s < sections.size(); ++s) {
        const auto& section = sections[s];
        const TimeMs start = rows_[section.first].time;
        const TimeMs end = s + 1 < sections.size() ? rows_[sections[s + 1].first].time : rows_[section.last].time;
        lastTime = std::max(lastTime, end);
        totalActions += section.actions;
        totalBursts += section.bursts;
        const auto name = domain::toString(section.phase);
        put("| " + std::string(name) + " | " + clockText(start - t0_) + " | " + seconds(end - start) + " | " +
            std::to_string(section.actions) + " | " + std::to_string(section.bursts) + " | " + std::to_string(section.multiItemBursts) + " | " +
            std::to_string(section.speech) + " |\n");
    }
    out << "\nTotal flight duration: " << QString::fromStdString(clockText(lastTime - t0_)) << " (" << totalActions
        << " actions, " << totalBursts << " bursts)\n";

    if (!failure.empty()) {
        const auto& status = session_->status();
        out << "\n## FAILED: " << QString::fromStdString(failure) << "\n\n";
        out << "- Phase: " << QString::fromUtf8(domain::toString(status.phase).data()) << "\n";
        out << "- Primary button: `" << QString::fromStdString(status.nextAction) << "` (hint: `"
            << QString::fromStdString(status.primaryHint) << "`)\n";
        out << "- Checklist: " << QString::fromStdString(status.checklistName) << " / "
            << QString::fromStdString(status.checklistItem) << " (step " << static_cast<int>(status.checklistStep)
            << ")\n";
        out << "- Flow: " << QString::fromStdString(status.flowName) << " / " << QString::fromStdString(status.flowItem)
            << "\n";
        out << "- Running check: " << QString::fromStdString(status.runningCheck) << "\n";
        out << "- Checklists done:";
        for (const auto& name : status.doneChecklists) {
            out << " " << QString::fromStdString(name);
        }
        out << "\n- Briefings done: takeoff " << status.takeoffBriefingDone << ", approach "
            << status.approachBriefingDone << "\n";
        out << "- Scenario step: " << FlightScenario::stepName(scenario_.step()) << "\n\n";
        out << "Last entries of the crew log:\n\n```\n";
        const auto& log = status.log;
        for (std::size_t i = log.size() > 25 ? log.size() - 25 : 0; i < log.size(); ++i) {
            out << QString::fromStdString(clockText(log[i].time - t0_) + "  " + log[i].text) << "\n";
        }
        out << "```\n";
    }
}

}  // namespace

void initializeParkedAircraft(SimulatedAircraft& simulator, bool night) {
    parkAircraft(simulator, night);
}

int runTimeline(const TimelineOptions& options) {
    QTemporaryDir temporary;  // the settings of the user are never touched
    if (!temporary.isValid()) {
        std::fprintf(stderr, "Cannot create a temporary folder\n");
        return 2;
    }
    Timeline timeline(options, temporary.filePath("timeline-settings.json"));
    const std::string failure = timeline.fly();
    timeline.write(failure);
    if (!failure.empty()) {
        std::fprintf(stderr, "Timeline FAILED: %s (see %s)\n", failure.c_str(), qPrintable(options.file));
        return 1;
    }
    std::fprintf(stdout, "Timeline written to %s\n", qPrintable(options.file));
    return 0;
}

}  // namespace vc::testbench

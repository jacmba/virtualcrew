#pragma once

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <QObject>
#include <QString>

#include "application/ports/ProbePort.h"
#include "application/ports/SimulatorPort.h"
#include "domain/VariableReader.h"

namespace vc::testbench {

/** An aircraft the testbench can pretend to fly */
struct AircraftPreset {
    QString label;
    /** nullopt = in the menus */
    std::optional<app::AircraftIdentity> identity;
};

/**
 * Simulator replacement: an aircraft whose variables are set by hand or by a FlightScenario. The cockpit actions of the
 * crew are logged and, when simple, applied (gear, flaps, variables, input events) so that the orders are visible.
 */
class SimulatedAircraft final : public QObject, public app::SimulatorPort, public app::ProbePort {
    Q_OBJECT
public:
    static constexpr std::size_t MAX_LOGGED = 1000;
    /** State of the ground services of the simulation (the real simulator has no variable for them): 1 attached */
    static constexpr const char* JETWAY_ATTACHED = "SIM:JETWAY ATTACHED";
    static constexpr const char* STAIRS_ATTACHED = "SIM:STAIRS ATTACHED";

    explicit SimulatedAircraft(QObject* parent = nullptr);

    /** Index of the presets */
    static constexpr int PRESET_B38M = 0;
    static constexpr int PRESET_NONE = 2;
    static constexpr int PRESET_FENIX_A320 = 3;

    /** The selectable aircraft: Boeing 737 MAX 8 (B38M), Airbus A320neo (unsupported), none (menus), Fenix A320 */
    [[nodiscard]] static const std::vector<AircraftPreset>& presets();

    // Control from the panel / scenario
    void setConnectionState(app::ConnectionState state);
    void setPreset(int index);
    [[nodiscard]] int presetIndex() const { return presetIndex_; }
    void setSimulationRunning(bool running);
    /** Sets a variable (any name, subscribed or not) and emits valueChanged if it changed */
    void setValue(const std::string& name, double value);
    [[nodiscard]] double value(const std::string& name) const { return snapshot_.read(name); }
    /** Sets a text variable (e.g. "A:ATC ID") */
    void setText(const std::string& name, const std::string& value) { snapshot_.setText(name, value); }
    /** Queues a request as if it came from the simulator (button, toolbar) */
    void injectRequest(app::SimulatorRequest request);

    [[nodiscard]] const std::vector<app::VariableSpec>& subscribed() const { return subscribed_; }
    [[nodiscard]] const app::ButtonBinding& primaryBinding() const { return primary_; }
    [[nodiscard]] const app::ButtonBinding& secondaryBinding() const { return secondary_; }
    /** Called with each batch of actions of the crew as it is executed (timeline mode) */
    void setActionObserver(std::function<void(const domain::CockpitActions&)> observer) {
        actionObserver_ = std::move(observer);
    }
    /** The actions executed so far (the most recent MAX_LOGGED) */
    [[nodiscard]] const domain::CockpitActions& executed() const { return executed_; }

    // app::SimulatorPort
    void poll() override {}
    [[nodiscard]] app::ConnectionState connectionState() const override { return connection_; }
    [[nodiscard]] std::optional<app::AircraftIdentity> aircraft() const override;
    [[nodiscard]] bool simulationRunning() const override { return running_; }
    void subscribe(const std::vector<app::VariableSpec>& variables) override;
    [[nodiscard]] const domain::VariableReader& variables() const override { return snapshot_; }
    void execute(const domain::CockpitActions& actions) override;
    void bindButtons(const app::ButtonBinding& primary, const app::ButtonBinding& secondary) override;
    /** The simulated aircraft has every input event */
    [[nodiscard]] std::optional<std::vector<std::string>> missingInputEvents(
        const std::vector<std::string>&) const override {
        return std::vector<std::string>{};
    }
    std::vector<app::SimulatorRequest> takeRequests() override;

    // app::ProbePort: the probed local variables the aircraft does not know read 0, the simulation variables stay NaN
    void probeSubscribe(const std::vector<app::VariableSpec>& variables) override;
    [[nodiscard]] const domain::VariableReader& probeValues() const override { return probeView_; }
    std::vector<std::string> takeProbeProblems() override { return {}; }

signals:
    void connectionChanged();
    void aircraftChanged();
    void runningChanged();
    void subscriptionChanged();
    void valueChanged(const QString& name, double value);
    /** A human readable line for each executed action */
    void actionExecuted(const QString& text);

private:
    /** The variables of the aircraft plus 0 for the probed local variables nobody has written */
    class ProbeView final : public domain::VariableReader {
    public:
        explicit ProbeView(const domain::VariableSnapshot& snapshot) : snapshot_(snapshot) {}
        [[nodiscard]] double read(std::string_view name) const override;
        std::set<std::string, std::less<>> locals;

    private:
        const domain::VariableSnapshot& snapshot_;
    };

    void apply(const domain::CockpitAction& action);
    void applyKeyEvent(const domain::CockpitAction& action);
    /** What the Fenix cockpit does on its own when a switch is written: the gear follows its lever, the pushbutton lamps */
    void applyMcpEvent(const domain::CockpitAction& action);
    bool applyFcu(const domain::CockpitAction& action);
    void applyFenixVariable(const domain::CockpitAction& action);
    void setFlaps(int index);

    app::ConnectionState connection_ = app::ConnectionState::Connected;
    int presetIndex_ = 0;
    bool running_ = true;
    domain::VariableSnapshot snapshot_;
    ProbeView probeView_{snapshot_};
    std::vector<app::VariableSpec> subscribed_;
    app::ButtonBinding primary_;
    app::ButtonBinding secondary_;
    std::vector<app::SimulatorRequest> requests_;
    domain::CockpitActions executed_;
    std::function<void(const domain::CockpitActions&)> actionObserver_;
};

}  // namespace vc::testbench

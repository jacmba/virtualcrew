#pragma once

#include <string>
#include <unordered_map>

#include <QWidget>

#include "FlightScenario.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QTableWidget;

namespace vc::testbench {

class SimulatedAircraft;

/** Manual control of the simulated aircraft: connection, aircraft, scenario steps, variables, requests and action log */
class ControlPanel final : public QWidget {
    Q_OBJECT
public:
    ControlPanel(SimulatedAircraft& aircraft, FlightScenario& scenario, QWidget* parent = nullptr);

signals:
    /** The panel window was closed: the testbench quits */
    void closeRequested();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QWidget* buildSimulatorGroup();
    QWidget* buildScenarioGroup();
    QWidget* buildRequestGroup();
    void rebuildVariables();
    void showValue(const QString& name, double value);
    void appendLog(const QString& text);

    SimulatedAircraft& aircraft_;
    FlightScenario& scenario_;

    QComboBox* connection_ = nullptr;
    QComboBox* aircraftCombo_ = nullptr;
    QCheckBox* running_ = nullptr;
    QLabel* stepLabel_ = nullptr;
    QTableWidget* variables_ = nullptr;
    QListWidget* log_ = nullptr;
    /** Editor widget of each subscribed variable (a QCheckBox or a QDoubleSpinBox) */
    std::unordered_map<std::string, QWidget*> editors_;
    bool refreshing_ = false;
};

}  // namespace vc::testbench

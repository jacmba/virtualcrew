#include "ControlPanel.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QTime>
#include <QVBoxLayout>

#include "SimulatedAircraft.h"

namespace vc::testbench {

namespace {

constexpr int MAX_LOG_LINES = 500;
constexpr double SPIN_LIMIT = 1.0e6;

}  // namespace

ControlPanel::ControlPanel(SimulatedAircraft& aircraft, FlightScenario& scenario, QWidget* parent)
    : QWidget(parent), aircraft_(aircraft), scenario_(scenario) {
    setWindowTitle(tr("Virtual Crew testbench"));
    resize(900, 650);

    auto* left = new QVBoxLayout();
    left->addWidget(buildSimulatorGroup());
    left->addWidget(buildScenarioGroup());
    left->addWidget(buildRequestGroup());
    left->addStretch();

    variables_ = new QTableWidget(0, 3, this);
    variables_->setHorizontalHeaderLabels({tr("Variable"), tr("Unit"), tr("Value")});
    variables_->horizontalHeader()->setStretchLastSection(true);
    variables_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    variables_->verticalHeader()->hide();
    variables_->setSelectionMode(QAbstractItemView::NoSelection);
    variables_->setEditTriggers(QAbstractItemView::NoEditTriggers);

    log_ = new QListWidget(this);
    auto* clearLog = new QPushButton(tr("Clear"), this);
    connect(clearLog, &QPushButton::clicked, log_, &QListWidget::clear);

    auto* right = new QVBoxLayout();
    right->addWidget(new QLabel(tr("Subscribed variables"), this));
    right->addWidget(variables_, 3);
    auto* logHeader = new QHBoxLayout();
    logHeader->addWidget(new QLabel(tr("Cockpit actions of the crew"), this));
    logHeader->addStretch();
    logHeader->addWidget(clearLog);
    right->addLayout(logHeader);
    right->addWidget(log_, 2);

    auto* root = new QHBoxLayout(this);
    root->addLayout(left, 0);
    root->addLayout(right, 1);

    connect(&aircraft_, &SimulatedAircraft::subscriptionChanged, this, &ControlPanel::rebuildVariables);
    connect(&aircraft_, &SimulatedAircraft::valueChanged, this, &ControlPanel::showValue);
    connect(&aircraft_, &SimulatedAircraft::actionExecuted, this, &ControlPanel::appendLog);
    connect(&scenario_, &FlightScenario::stepChanged, this, [this](FlightScenario::Step step) {
        stepLabel_->setText(tr("Step: %1").arg(FlightScenario::stepName(step)));
    });
    rebuildVariables();
}

QWidget* ControlPanel::buildSimulatorGroup() {
    auto* box = new QGroupBox(tr("Simulator"), this);
    auto* layout = new QVBoxLayout(box);

    connection_ = new QComboBox(box);
    connection_->addItems({tr("Disconnected"), tr("Connecting"), tr("Connected")});
    connection_->setCurrentIndex(static_cast<int>(aircraft_.connectionState()));
    connect(connection_, &QComboBox::activated, this, [this](int index) {
        aircraft_.setConnectionState(static_cast<app::ConnectionState>(index));
    });
    connect(&aircraft_, &SimulatedAircraft::connectionChanged, this, [this] {
        connection_->setCurrentIndex(static_cast<int>(aircraft_.connectionState()));
    });

    aircraftCombo_ = new QComboBox(box);
    for (const auto& preset : SimulatedAircraft::presets()) {
        aircraftCombo_->addItem(preset.label);
    }
    aircraftCombo_->setCurrentIndex(aircraft_.presetIndex());
    connect(aircraftCombo_, &QComboBox::activated, this, [this](int index) { aircraft_.setPreset(index); });

    running_ = new QCheckBox(tr("Simulation running (uncheck = paused)"), box);
    running_->setChecked(aircraft_.simulationRunning());
    connect(running_, &QCheckBox::toggled, this, [this](bool on) { aircraft_.setSimulationRunning(on); });

    layout->addWidget(new QLabel(tr("Connection"), box));
    layout->addWidget(connection_);
    layout->addWidget(new QLabel(tr("Aircraft"), box));
    layout->addWidget(aircraftCombo_);
    layout->addWidget(running_);
    return box;
}

QWidget* ControlPanel::buildScenarioGroup() {
    auto* box = new QGroupBox(tr("Flight scenario"), this);
    auto* layout = new QVBoxLayout(box);

    stepLabel_ = new QLabel(tr("Step: %1").arg(FlightScenario::stepName(scenario_.step())), box);
    layout->addWidget(stepLabel_);

    for (int i = 0; i < FlightScenario::STEP_COUNT; ++i) {
        const auto step = static_cast<FlightScenario::Step>(i);
        auto* button = new QPushButton(FlightScenario::stepName(step), box);
        connect(button, &QPushButton::clicked, this, [this, step] { scenario_.start(step); });
        layout->addWidget(button);
    }

    // the arrival as in the aircraft: stop at the gate with the engines running (the after landing flow, the arrival
    // announcement and "Taxi lights off" come before it), then cut the engines off when the captain decides
    auto* park = new QPushButton(tr("Park at the gate (engines running)"), box);
    connect(park, &QPushButton::clicked, this, [this] { scenario_.parkWithEnginesRunning(); });
    layout->addWidget(park);
    auto* shutDown = new QPushButton(tr("Shut the engines down"), box);
    connect(shutDown, &QPushButton::clicked, this, [this] { scenario_.shutDownEngines(); });
    layout->addWidget(shutDown);

    auto* auto_ = new QCheckBox(tr("Go on with the next step"), box);
    auto_->setChecked(scenario_.autoAdvance());
    connect(auto_, &QCheckBox::toggled, this, [this](bool on) { scenario_.setAutoAdvance(on); });
    layout->addWidget(auto_);

    auto* speed = new QComboBox(box);
    speed->addItems({"1x", "2x", "5x"});
    connect(speed, &QComboBox::activated, this, [this](int index) {
        static constexpr double factors[] = {1.0, 2.0, 5.0};
        scenario_.setSpeedFactor(factors[index]);
    });
    auto* speedRow = new QHBoxLayout();
    speedRow->addWidget(new QLabel(tr("Speed"), box));
    speedRow->addWidget(speed);
    layout->addLayout(speedRow);
    return box;
}

QWidget* ControlPanel::buildRequestGroup() {
    auto* box = new QGroupBox(tr("Simulator requests"), this);
    auto* layout = new QVBoxLayout(box);
    const struct {
        const char* label;
        app::SimulatorRequest request;
    } buttons[] = {
        {"Primary button", app::SimulatorRequest::PrimaryButton},
        {"Secondary button", app::SimulatorRequest::SecondaryButton},
        {"Show window", app::SimulatorRequest::ShowWindow},
    };
    for (const auto& entry : buttons) {
        auto* button = new QPushButton(tr(entry.label), box);
        connect(button, &QPushButton::clicked, this,
                [this, request = entry.request] { aircraft_.injectRequest(request); });
        layout->addWidget(button);
    }
    return box;
}

void ControlPanel::rebuildVariables() {
    refreshing_ = true;
    editors_.clear();
    variables_->setRowCount(0);
    const auto& specs = aircraft_.subscribed();
    variables_->setRowCount(static_cast<int>(specs.size()));
    int row = 0;
    for (const auto& spec : specs) {
        const std::string name = spec.name;
        variables_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(name)));
        variables_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(spec.unit)));
        QWidget* editor = nullptr;
        if (spec.unit == "bool") {
            auto* check = new QCheckBox(variables_);
            check->setChecked(aircraft_.value(name) != 0.0);
            connect(check, &QCheckBox::toggled, this, [this, name](bool on) {
                if (!refreshing_) {
                    aircraft_.setValue(name, on ? 1.0 : 0.0);
                }
            });
            editor = check;
        } else {
            auto* spin = new QDoubleSpinBox(variables_);
            spin->setRange(-SPIN_LIMIT, SPIN_LIMIT);
            spin->setDecimals(2);
            spin->setKeyboardTracking(false);
            spin->setValue(aircraft_.value(name));
            connect(spin, &QDoubleSpinBox::valueChanged, this, [this, name](double value) {
                if (!refreshing_) {
                    aircraft_.setValue(name, value);
                }
            });
            editor = spin;
        }
        variables_->setCellWidget(row, 2, editor);
        editors_[name] = editor;
        ++row;
    }
    refreshing_ = false;
}

void ControlPanel::showValue(const QString& name, double value) {
    const auto it = editors_.find(name.toStdString());
    if (it == editors_.end()) {
        return;
    }
    refreshing_ = true;
    if (auto* check = qobject_cast<QCheckBox*>(it->second)) {
        check->setChecked(value != 0.0);
    } else if (auto* spin = qobject_cast<QDoubleSpinBox*>(it->second); spin != nullptr && !spin->hasFocus()) {
        spin->setValue(value);
    }
    refreshing_ = false;
}

void ControlPanel::appendLog(const QString& text) {
    log_->addItem(QTime::currentTime().toString("HH:mm:ss.zzz") + "  " + text);
    while (log_->count() > MAX_LOG_LINES) {
        delete log_->takeItem(0);
    }
    log_->scrollToBottom();
}

void ControlPanel::closeEvent(QCloseEvent* event) {
    event->accept();
    emit closeRequested();
}

}  // namespace vc::testbench

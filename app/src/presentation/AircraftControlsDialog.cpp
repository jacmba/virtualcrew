#include "presentation/AircraftControlsDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "presentation/BindingCaptureButton.h"

namespace vc::ui {

namespace {

using Kind = app::ButtonBinding::Kind;

QString kindName(Kind kind) {
    switch (kind) {
        case Kind::None: return QObject::tr("None (disabled for this aircraft)");
        case Kind::SimEvent: return QObject::tr("Simulator event");
        case Kind::LocalVariable: return QObject::tr("Local variable");
        case Kind::Keyboard: return QObject::tr("Keyboard shortcut");
        case Kind::Joystick: return QObject::tr("Game controller");
    }
    return {};
}

QString describe(const app::ButtonBinding& binding) {
    if (binding.kind == Kind::None) {
        return QObject::tr("not bound");
    }
    QString value = QString::fromStdString(binding.value);
    if (binding.kind == Kind::Joystick) {
        // "VID_044F&PID_0405#0/3|T.A320 Pilot": the name of the device and the button are what the user knows
        const auto bar = value.indexOf('|');
        const auto slash = value.lastIndexOf('/', bar < 0 ? -1 : bar);
        if (bar >= 0 && slash >= 0) {
            value = value.mid(bar + 1) + QObject::tr(", button ") + value.mid(slash + 1, bar - slash - 1);
        }
    }
    return kindName(binding.kind) + ": " + value;
}

}  // namespace

AircraftControlsDialog::AircraftControlsDialog(std::vector<Aircraft> aircraft, const app::EffectiveBindings& general,
                                               std::map<std::string, app::AircraftControls> controls,
                                               app::ControllerCapture* controllers, QWidget* parent)
    : QDialog(parent), controllers_(controllers), aircraft_(std::move(aircraft)), controls_(std::move(controls)) {
    setWindowTitle(tr("Aircraft-specific controls"));
    setModal(true);
    resize(460, 520);

    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("For each aircraft you can use other buttons than the general ones, e.g. the stick of the "
                                "Airbus and the one of the Boeing. They apply when that aircraft is the active one. A "
                                "control on \"Use general binding\" follows the general setting."),
                             this);
    intro->setProperty("role", "muted");
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* form = new QFormLayout();
    selector_ = new QComboBox(this);
    for (const auto& entry : aircraft_) {
        selector_->addItem(entry.name, QString::fromStdString(entry.id));
    }
    form->addRow(tr("Aircraft"), selector_);
    layout->addLayout(form);

    const std::vector<Kind> pressed = {Kind::None, Kind::SimEvent, Kind::LocalVariable, Kind::Keyboard, Kind::Joystick};
    buildRow(layout, tr("Primary button"), primary_, pressed, general.primary, false);
    buildRow(layout, tr("Secondary button"), secondary_, pressed, general.secondary, false);
    buildRow(layout, tr("Soft mute button or key"), softMute_, {Kind::None, Kind::Keyboard, Kind::Joystick},
             general.softMute, true);

    auto* reset = new QPushButton(tr("Use general bindings for this aircraft"), this);
    connect(reset, &QPushButton::clicked, this, [this] {
        for (Row* row : {&primary_, &secondary_, &softMute_}) {
            loadRow(*row, std::nullopt);
        }
    });
    layout->addWidget(reset, 0, Qt::AlignLeft);
    layout->addStretch(1);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(box, &QDialogButtonBox::accepted, this, [this] {
        store();
        accept();
    });
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(box);

    connect(selector_, &QComboBox::currentIndexChanged, this, [this] {
        store();
        load(selector_->currentData().toString().toStdString());
    });
    if (!aircraft_.empty()) {
        load(aircraft_.front().id);
    }
}

void AircraftControlsDialog::buildRow(QLayout* parent, const QString& title, Row& row, std::vector<Kind> kinds,
                                      const app::ButtonBinding& general, bool observedOnly) {
    row.general = general;
    row.observedOnly = observedOnly;
    auto* heading = new QLabel(title, this);
    heading->setProperty("role", "title");
    row.kind = new QComboBox(this);
    row.kind->addItem(tr("Use general binding"), kUseGeneral);
    for (const auto kind : kinds) {
        row.kind->addItem(kindName(kind), static_cast<int>(kind));
    }
    row.value = new QLineEdit(this);
    row.capture = new BindingCaptureButton(controllers_, this);
    row.capture->setAllowModifierKeys(observedOnly);
    row.hint = new QLabel(this);
    row.hint->setProperty("role", "muted");
    row.hint->setWordWrap(true);

    auto* line = new QHBoxLayout();
    line->addWidget(row.kind, 1);
    line->addWidget(row.value, 2);
    line->addWidget(row.capture, 2);
    parent->addWidget(heading);
    static_cast<QBoxLayout*>(parent)->addLayout(line);
    parent->addWidget(row.hint);
    connect(row.kind, &QComboBox::currentIndexChanged, this, [this, &row] { refreshRow(row); });
    refreshRow(row);
}

void AircraftControlsDialog::refreshRow(Row& row) {
    const int data = row.kind->currentData().toInt();
    const bool useGeneral = data == kUseGeneral;
    const auto kind = static_cast<Kind>(data);
    const bool captured = !useGeneral && (kind == Kind::Keyboard || kind == Kind::Joystick);
    row.value->setVisible(!useGeneral && !captured);
    row.value->setEnabled(!useGeneral && kind != Kind::None);
    row.capture->setVisible(captured);
    if (captured) {
        row.capture->setKind(kind);
        row.capture->setValue(row.loaded.kind == kind ? QString::fromStdString(row.loaded.value) : QString());
    }
    if (useGeneral) {
        row.hint->setText(tr("General: %1").arg(describe(row.general)));
    } else if (kind == Kind::None) {
        row.hint->setText(tr("This control does nothing with this aircraft."));
    } else if (kind == Kind::Keyboard) {
        row.hint->setText(tr("Global shortcut: click the field, then press the key combination (Esc cancels)."));
    } else if (kind == Kind::Joystick) {
        row.hint->setText(tr("Game controller button: click the field, then press the button (Esc cancels)."));
    } else if (kind == Kind::SimEvent) {
        row.hint->setText(tr("Simulator event, e.g. VirtualCrew.PRIMARY. Bind it to a button in the MSFS controls."));
    } else {
        row.hint->setText(tr("Local variable name, set to 1 by another tool (e.g. a StreamDeck)."));
    }
}

void AircraftControlsDialog::loadRow(Row& row, const std::optional<app::ButtonBinding>& binding) {
    row.loaded = binding.value_or(app::ButtonBinding{});
    row.value->setText(binding && binding->kind != Kind::Keyboard && binding->kind != Kind::Joystick
                           ? QString::fromStdString(binding->value)
                           : QString());
    const int index = row.kind->findData(binding ? static_cast<int>(binding->kind) : kUseGeneral);
    row.kind->setCurrentIndex(std::max(0, index));
    refreshRow(row);  // also when the index did not change
}

std::optional<app::ButtonBinding> AircraftControlsDialog::readRow(const Row& row) const {
    const int data = row.kind->currentData().toInt();
    if (data == kUseGeneral) {
        return std::nullopt;
    }
    app::ButtonBinding binding;
    binding.kind = static_cast<Kind>(data);
    if (binding.kind == Kind::Keyboard || binding.kind == Kind::Joystick) {
        binding.value = row.capture->value().toStdString();
    } else if (binding.kind != Kind::None) {
        binding.value = row.value->text().trimmed().toStdString();
    }
    return binding;
}

void AircraftControlsDialog::load(const std::string& aircraftId) {
    current_ = aircraftId;
    const auto it = controls_.find(aircraftId);
    const app::AircraftControls controls = it != controls_.end() ? it->second : app::AircraftControls{};
    loadRow(primary_, controls.primary);
    loadRow(secondary_, controls.secondary);
    loadRow(softMute_, controls.softMute);
}

void AircraftControlsDialog::store() {
    if (current_.empty()) {
        return;
    }
    app::AircraftControls controls;
    controls.primary = readRow(primary_);
    controls.secondary = readRow(secondary_);
    controls.softMute = readRow(softMute_);
    if (controls.empty()) {
        controls_.erase(current_);
    } else {
        controls_[current_] = controls;
    }
}

std::map<std::string, app::AircraftControls> AircraftControlsDialog::controls() {
    store();
    return controls_;
}

}  // namespace vc::ui

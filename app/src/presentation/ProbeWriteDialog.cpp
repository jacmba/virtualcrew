#include "presentation/ProbeWriteDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "application/probe/AircraftProbe.h"

namespace vc::ui {

ProbeWriteDialog::ProbeWriteDialog(app::AircraftProbe& probe, QWidget* parent) : QDialog(parent), probe_(probe) {
    setWindowTitle(tr("Write test"));
    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("Writes an L: variable through plain SimConnect. Watch the switch in the aircraft: the "
                                "result (and the value read back one second later) is in the PROBE log."),
                             this);
    intro->setWordWrap(true);
    intro->setProperty("role", "muted");
    layout->addWidget(intro);

    auto* form = new QFormLayout();
    name_ = new QLineEdit(this);
    name_->setPlaceholderText(QStringLiteral("L:S_OH_INT_LT_DOME"));
    form->addRow(tr("Variable"), name_);

    value_ = new QDoubleSpinBox(this);
    value_->setRange(-1.0e9, 1.0e9);
    value_->setDecimals(4);
    value_->setValue(1.0);
    form->addRow(tr("Value"), value_);

    mode_ = new QComboBox(this);
    mode_->addItem(tr("Set: write the value once"), static_cast<int>(app::ProbeWriteMode::Set));
    mode_->addItem(tr("Pulse: write 1, wait 200 ms, write 0"), static_cast<int>(app::ProbeWriteMode::Pulse));
    mode_->addItem(tr("Step: write the current value + the value"), static_cast<int>(app::ProbeWriteMode::Step));
    connect(mode_, &QComboBox::currentIndexChanged, this, [this] {
        value_->setEnabled(mode_->currentData().toInt() != static_cast<int>(app::ProbeWriteMode::Pulse));
    });
    form->addRow(tr("Mode"), mode_);
    layout->addLayout(form);

    result_ = new QLabel(this);
    result_->setWordWrap(true);
    layout->addWidget(result_);

    auto* box = new QDialogButtonBox(this);
    auto* writeButton = box->addButton(tr("Write"), QDialogButtonBox::ActionRole);
    box->addButton(QDialogButtonBox::Close);
    connect(writeButton, &QPushButton::clicked, this, &ProbeWriteDialog::write);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(box);
    resize(460, sizeHint().height());
}

void ProbeWriteDialog::write() {
    const auto mode = static_cast<app::ProbeWriteMode>(mode_->currentData().toInt());
    const std::string error = probe_.writeTest(name_->text().toStdString(), value_->value(), mode);
    if (error.empty()) {
        result_->setText(tr("Sent. See the PROBE lines of the log."));
    } else {
        result_->setText(QString::fromStdString(error));
    }
}

}  // namespace vc::ui

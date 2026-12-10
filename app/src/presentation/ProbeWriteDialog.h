#pragma once

#include <QDialog>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;

namespace vc::app {
class AircraftProbe;
}

namespace vc::ui {

/** Write test of the probe: writes one variable through plain SimConnect (set, pulse or step) and shows what was sent */
class ProbeWriteDialog final : public QDialog {
    Q_OBJECT
public:
    explicit ProbeWriteDialog(app::AircraftProbe& probe, QWidget* parent = nullptr);

private:
    void write();

    app::AircraftProbe& probe_;
    QLineEdit* name_ = nullptr;
    QDoubleSpinBox* value_ = nullptr;
    QComboBox* mode_ = nullptr;
    QLabel* result_ = nullptr;
};

}  // namespace vc::ui

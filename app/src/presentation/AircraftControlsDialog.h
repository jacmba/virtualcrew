#pragma once

#include <QDialog>
#include <map>
#include <string>
#include <vector>

#include "application/Settings.h"
#include "application/ports/ControllerCapture.h"

class QComboBox;
class QLabel;
class QLineEdit;

namespace vc::ui {

class BindingCaptureButton;

/**
 * Modal dialog of the controls that differ by aircraft (e.g. the stick of the Airbus and the one of the Boeing): the
 * user picks an aircraft and sets its primary button, secondary button and soft mute button. A control left on "Use
 * general binding" has no override and follows the general setting.
 */
class AircraftControlsDialog final : public QDialog {
    Q_OBJECT
public:
    struct Aircraft {
        std::string id;
        QString name;
    };

    /** `general`: the general bindings, shown as a reference; `controls`: the overrides in force, by aircraft id */
    AircraftControlsDialog(std::vector<Aircraft> aircraft, const app::EffectiveBindings& general,
                           std::map<std::string, app::AircraftControls> controls, app::ControllerCapture* controllers,
                           QWidget* parent = nullptr);

    /** The overrides as edited (aircraft without any override are not in the map) */
    [[nodiscard]] std::map<std::string, app::AircraftControls> controls();

private:
    struct Row {
        QComboBox* kind = nullptr;
        QLineEdit* value = nullptr;
        BindingCaptureButton* capture = nullptr;
        QLabel* hint = nullptr;
        /** Only observed (soft mute): modifier keys allowed */
        bool observedOnly = false;
        app::ButtonBinding general;
        /** Binding the row was loaded with, kept while the kind stays the same (the capture button starts empty otherwise) */
        app::ButtonBinding loaded;
    };

    static constexpr int kUseGeneral = -1;

    void buildRow(QLayout* parent, const QString& title, Row& row, std::vector<app::ButtonBinding::Kind> kinds,
                  const app::ButtonBinding& general, bool observedOnly);
    void refreshRow(Row& row);
    void loadRow(Row& row, const std::optional<app::ButtonBinding>& binding);
    [[nodiscard]] std::optional<app::ButtonBinding> readRow(const Row& row) const;
    void load(const std::string& aircraftId);
    void store();

    app::ControllerCapture* controllers_;
    std::vector<Aircraft> aircraft_;
    std::map<std::string, app::AircraftControls> controls_;
    std::string current_;

    QComboBox* selector_ = nullptr;
    Row primary_;
    Row secondary_;
    Row softMute_;
};

}  // namespace vc::ui

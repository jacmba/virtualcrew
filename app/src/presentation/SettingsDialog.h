#pragma once

#include <QDialog>
#include <QStringList>
#include <functional>
#include <map>
#include <vector>

#include "application/CrewCommands.h"
#include "application/VoiceLanguage.h"
#include "application/ports/ControllerCapture.h"

namespace vc::app {
class AircraftProbe;
}

class QComboBox;
class QLabel;
class QLineEdit;
class QCheckBox;
class QSlider;

namespace vc::ui {

class BindingCaptureButton;

/** Edits a copy of the settings and applies it with CrewCommands::updateSettings; lists the cockpit tests */
class SettingsDialog final : public QDialog {
    Q_OBJECT
public:
    SettingsDialog(app::CrewCommands& commands, const app::CrewQueries& queries,
                   std::vector<app::VoiceLanguage> languages = {{"en", "English", {"male", "female"}}},
                   app::ControllerCapture* controllers = nullptr, QWidget* parent = nullptr);

    /** Shows a "Dump input events" button calling the handler (diagnostic); no button if the handler is empty */
    void setDumpInputEventsHandler(std::function<void()> handler);

    /**
     * Shows the "Probe aircraft variables..." (on/off) and "Write test..." buttons of the probe diagnostic. `defaultFile` is the
     * candidate list offered first (the one shipped with the application); nothing is shown if the probe is null.
     */
    void setProbe(app::AircraftProbe* probe, const QString& defaultFile);

private slots:
    void apply();

private:
    struct BindingEditor {
        QComboBox* kind = nullptr;
        /** Free text: simulator event, local variable */
        QLineEdit* value = nullptr;
        /** Listens to a key combination or a controller button: keyboard, joystick */
        BindingCaptureButton* capture = nullptr;
        QLabel* hint = nullptr;
    };

    QComboBox* makeVoiceCombo(const std::string& current);
    /** Refills a voice combo with the voices of the selected language, keeping the selection if possible */
    void fillVoiceCombo(QComboBox* combo, const QString& current);
    /** `kinds`: the ways to press it offered; `observedOnly`: a key or button only observed (modifier keys allowed) */
    void buildBindingEditor(QLayout* parent, const QString& title, const app::ButtonBinding& binding,
                            BindingEditor& editor,
                            std::vector<app::ButtonBinding::Kind> kinds = {app::ButtonBinding::Kind::None,
                                                                           app::ButtonBinding::Kind::SimEvent,
                                                                           app::ButtonBinding::Kind::LocalVariable,
                                                                           app::ButtonBinding::Kind::Keyboard,
                                                                           app::ButtonBinding::Kind::Joystick},
                            bool observedOnly = false);
    void buildVoiceGroup(QLayout* parent);
    void buildAircraftOptions(QLayout* parent, const app::Settings& settings);
    void buildSsrGroup(QLayout* parent);
    void editAircraftControls();
    void buildTestActions(QLayout* parent);
    [[nodiscard]] app::ButtonBinding bindingOf(const BindingEditor& editor) const;
    [[nodiscard]] app::Settings collect() const;

    app::CrewCommands& commands_;
    const app::CrewQueries& queries_;
    std::vector<app::VoiceLanguage> languages_;
    app::ControllerCapture* controllers_ = nullptr;
    app::Settings settings_;

    QLayout* contentLayout_ = nullptr;
    QComboBox* seat_ = nullptr;
    QComboBox* language_ = nullptr;
    QComboBox* captainVoice_ = nullptr;
    QComboBox* officerVoice_ = nullptr;
    QSlider* volume_ = nullptr;
    QCheckBox* cabinCrew_ = nullptr;
    QCheckBox* dispatcher_ = nullptr;
    QLineEdit* simbriefUsername_ = nullptr;
    QComboBox* attendantVoice_ = nullptr;
    QSlider* cabinVolume_ = nullptr;
    QCheckBox* startMinimized_ = nullptr;
    QCheckBox* closeWithSimulator_ = nullptr;
    BindingEditor primary_;
    BindingEditor secondary_;
    QComboBox* operationMode_ = nullptr;
    BindingEditor softMute_;
    /** Control bindings of each aircraft (module id), edited in the aircraft-specific controls dialog */
    std::map<std::string, app::AircraftControls> aircraftControls_;
    QComboBox* ssrPolicy_ = nullptr;
    QComboBox* audioInput_ = nullptr;
    /** module id → option key → combo */
    std::map<std::string, std::map<std::string, QComboBox*>> optionCombos_;
};

}  // namespace vc::ui

#include "presentation/SettingsDialog.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QMessageBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QStandardItemModel>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

#include "application/probe/AircraftProbe.h"
#include "application/probe/ProbeCandidates.h"
#include "presentation/AircraftControlsDialog.h"
#include "presentation/BindingCaptureButton.h"
#include "presentation/ProbeWriteDialog.h"

namespace vc::ui {

namespace {

using Kind = app::ButtonBinding::Kind;

constexpr auto COPYRIGHT_YEAR = "2026";
constexpr auto REPOSITORY_URL = "https://github.com/jacmba/virtualcrew/blob/master/";

/** Link to a document shipped next to the executable, or to the repository when it is not there (development) */
QString documentUrl(const QString& shippedName, const QString& repositoryName) {
    const QString local = QDir(QCoreApplication::applicationDirPath()).filePath(shippedName);
    if (QFileInfo::exists(local)) {
        return QUrl::fromLocalFile(local).toString();
    }
    return QString::fromLatin1(REPOSITORY_URL) + repositoryName;
}

QString hintOf(Kind kind) {
    switch (kind) {
        case Kind::None: return QObject::tr("Button not bound.");
        case Kind::SimEvent:
            return QObject::tr("Simulator event, e.g. VirtualCrew.PRIMARY. Bind it to a button in the MSFS controls.");
        case Kind::LocalVariable:
            return QObject::tr("Local variable name, set to 1 by another tool (e.g. a StreamDeck).");
        case Kind::Keyboard: return QObject::tr("Global shortcut: click the field, then press the key combination (Esc cancels).");
        case Kind::Joystick: return QObject::tr("Game controller button: click the field, then press the button (Esc cancels). Buttons 1 to 32 of each controller.");
    }
    return {};
}

QString kindName(Kind kind) {
    switch (kind) {
        case Kind::None: return QObject::tr("None");
        case Kind::SimEvent: return QObject::tr("Simulator event");
        case Kind::LocalVariable: return QObject::tr("Local variable");
        case Kind::Keyboard: return QObject::tr("Keyboard shortcut");
        case Kind::Joystick: return QObject::tr("Game controller");
    }
    return {};
}

QString percent(int value) {
    return QString::number(value) + QStringLiteral(" %");
}

}  // namespace

SettingsDialog::SettingsDialog(app::CrewCommands& commands, const app::CrewQueries& queries,
                               std::vector<app::VoiceLanguage> languages, app::ControllerCapture* controllers, QWidget* parent)
    : QDialog(parent),
      commands_(commands),
      queries_(queries),
      languages_(std::move(languages)),
      controllers_(controllers),
      settings_(queries.settings()),
      aircraftControls_(settings_.aircraftControls) {
    setWindowTitle(tr("Settings"));
    resize(440, 620);

    auto* outer = new QVBoxLayout(this);
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = new QWidget(scroll);
    auto* layout = new QVBoxLayout(content);
    contentLayout_ = layout;
    scroll->setWidget(content);
    outer->addWidget(scroll, 1);

    // Crew
    auto* crew = new QGroupBox(tr("Crew"), content);
    auto* crewForm = new QFormLayout(crew);
    crewForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    seat_ = new QComboBox(crew);
    seat_->addItem(tr("Captain (left seat)"), static_cast<int>(domain::Seat::Captain));
    seat_->addItem(tr("First officer (right seat)"), static_cast<int>(domain::Seat::FirstOfficer));
    seat_->setCurrentIndex(settings_.userSeat == domain::Seat::Captain ? 0 : 1);
    crewForm->addRow(tr("Your seat"), seat_);
    auto* seatNote = new QLabel(tr("The virtual crew member takes the other seat."), crew);
    seatNote->setProperty("role", "muted");
    seatNote->setWordWrap(true);
    crewForm->addRow(seatNote);
    language_ = new QComboBox(crew);
    for (const auto& language : languages_) {
        language_->addItem(QString::fromStdString(language.name), QString::fromStdString(language.code));
    }
    const QString storedLanguage = QString::fromStdString(settings_.voiceLanguage);
    int languageIndex = language_->findData(storedLanguage);
    if (languageIndex < 0) {
        languageIndex = language_->findData(QString::fromLatin1(app::DEFAULT_VOICE_LANGUAGE));  // not installed
    }
    if (languageIndex < 0 && language_->count() == 0) {
        language_->addItem(storedLanguage, storedLanguage);
        languageIndex = 0;
    }
    language_->setCurrentIndex(qMax(languageIndex, 0));
    language_->setEnabled(language_->count() > 1);
    crewForm->addRow(tr("Voice language"), language_);
    captainVoice_ = makeVoiceCombo(settings_.captainVoice);
    officerVoice_ = makeVoiceCombo(settings_.firstOfficerVoice);
    connect(language_, &QComboBox::currentIndexChanged, this, [this] {
        fillVoiceCombo(captainVoice_, captainVoice_->currentText());
        fillVoiceCombo(officerVoice_, officerVoice_->currentText());
    });
    crewForm->addRow(tr("Captain voice"), captainVoice_);
    crewForm->addRow(tr("First officer voice"), officerVoice_);
    volume_ = new QSlider(Qt::Horizontal, crew);
    volume_->setRange(0, 100);
    volume_->setValue(static_cast<int>(settings_.volume * 100.0 + 0.5));
    auto* volumeLabel = new QLabel(percent(volume_->value()), crew);
    volumeLabel->setMinimumWidth(44);
    connect(volume_, &QSlider::valueChanged, volumeLabel, [volumeLabel](int value) { volumeLabel->setText(percent(value)); });
    auto* volumeRow = new QHBoxLayout();
    volumeRow->addWidget(volume_, 1);
    volumeRow->addWidget(volumeLabel);
    crewForm->addRow(tr("Volume"), volumeRow);
    layout->addWidget(crew);

    auto* cabin = new QGroupBox(tr("Cabin crew"), content);
    auto* cabinForm = new QFormLayout(cabin);
    cabinForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    cabinCrew_ = new QCheckBox(tr("Cabin crew enabled"), cabin);
    cabinCrew_->setToolTip(tr("The flight attendant calls the cockpit and makes the cabin announcements of the flight"));
    cabinCrew_->setChecked(settings_.cabinCrew);
    cabinForm->addRow(cabinCrew_);
    attendantVoice_ = new QComboBox(cabin);
    attendantVoice_->addItem(tr("Female"), QStringLiteral("female"));
    attendantVoice_->addItem(tr("Male"), QStringLiteral("male"));
    attendantVoice_->setCurrentIndex(settings_.attendantVoice == "male" ? 1 : 0);
    cabinForm->addRow(tr("Flight attendant voice"), attendantVoice_);
    cabinVolume_ = new QSlider(Qt::Horizontal, cabin);
    cabinVolume_->setRange(0, 100);
    cabinVolume_->setValue(static_cast<int>(settings_.cabinVolume * 100.0 + 0.5));
    cabinVolume_->setToolTip(tr("Volume of the announcements to the cabin, heard through the cockpit door"));
    auto* cabinVolumeLabel = new QLabel(percent(cabinVolume_->value()), cabin);
    cabinVolumeLabel->setMinimumWidth(44);
    connect(cabinVolume_, &QSlider::valueChanged, cabinVolumeLabel,
            [cabinVolumeLabel](int value) { cabinVolumeLabel->setText(percent(value)); });
    auto* cabinVolumeRow = new QHBoxLayout();
    cabinVolumeRow->addWidget(cabinVolume_, 1);
    cabinVolumeRow->addWidget(cabinVolumeLabel);
    cabinForm->addRow(tr("Cabin volume"), cabinVolumeRow);
    layout->addWidget(cabin);

    auto* dispatch = new QGroupBox(tr("Dispatcher"), content);
    auto* dispatchLayout = new QVBoxLayout(dispatch);
    dispatcher_ = new QCheckBox(tr("Dispatcher (load sheet)"), dispatch);
    dispatcher_->setToolTip(tr("Ten minutes before the departure the dispatcher knocks and brings the load sheet, which "
                               "opens in the simulator for the captain to sign"));
    dispatcher_->setChecked(settings_.dispatcher);
    dispatchLayout->addWidget(dispatcher_);
    auto* dispatchForm = new QFormLayout();
    simbriefUsername_ = new QLineEdit(QString::fromStdString(settings_.simbriefUsername), dispatch);
    simbriefUsername_->setPlaceholderText(tr("empty: no SimBrief"));
    simbriefUsername_->setToolTip(tr("Your SimBrief username. The dispatcher takes the trip fuel, the landing weight, the "
                                     "registration, the airline and the flight number from your latest SimBrief flight "
                                     "plan. Only this name is sent to simbrief.com. Empty: those fields stay blank."));
    dispatchForm->addRow(tr("SimBrief username"), simbriefUsername_);
    dispatchLayout->addLayout(dispatchForm);
    layout->addWidget(dispatch);

    auto* application = new QGroupBox(tr("Application"), content);
    auto* applicationLayout = new QVBoxLayout(application);
    startMinimized_ = new QCheckBox(tr("Start minimized in the system tray"), application);
    startMinimized_->setChecked(settings_.startMinimized);
    applicationLayout->addWidget(startMinimized_);
    closeWithSimulator_ = new QCheckBox(tr("Close when the simulator exits"), application);
    closeWithSimulator_->setChecked(settings_.closeWithSimulator);
    applicationLayout->addWidget(closeWithSimulator_);
    layout->addWidget(application);

    // Buttons
    auto* buttons = new QGroupBox(tr("Buttons"), content);
    auto* buttonsLayout = new QVBoxLayout(buttons);
    buildBindingEditor(buttonsLayout, tr("Primary button"), settings_.primaryButton, primary_);
    buildBindingEditor(buttonsLayout, tr("Secondary button"), settings_.secondaryButton, secondary_);
    auto* perAircraft = new QPushButton(tr("Aircraft-specific controls…"), buttons);
    perAircraft->setToolTip(tr("Other buttons for one aircraft, e.g. the stick of the Airbus and the one of the Boeing. "
                               "An aircraft without its own buttons uses the general ones."));
    connect(perAircraft, &QPushButton::clicked, this, &SettingsDialog::editAircraftControls);
    buttonsLayout->addWidget(perAircraft, 0, Qt::AlignLeft);
    layout->addWidget(buttons);

    buildVoiceGroup(layout);

    buildSsrGroup(layout);
    buildAircraftOptions(layout, settings_);
    buildTestActions(layout);
    layout->addStretch(1);

    // Discreet "About" line
    auto* about = new QHBoxLayout;
    about->addStretch(1);
    auto* logo = new QLabel(this);
    logo->setPixmap(QPixmap(QStringLiteral(":/brand/jacinsoft-white-256.png"))
                        .scaled(20, 20, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    auto* aboutText = new QLabel(tr("Virtual Crew %1 — by Jacinsoft, %2")
                                     .arg(QStringLiteral(VC_VERSION), QString::fromLatin1(COPYRIGHT_YEAR)),
                                 this);
    aboutText->setStyleSheet(QStringLiteral("color: #6f7f90; font-size: 11px;"));
    about->addWidget(logo);
    about->addWidget(aboutText);
    about->addStretch(1);
    outer->addLayout(about);

    const QString linkStyle = QStringLiteral("color: #42A5F5;");
    auto* license = new QLabel(
        tr("Free software under the <a href=\"%1\" style=\"%3\">GNU GPL v3 or later</a>, without any warranty. "
           "<a href=\"%2\" style=\"%3\">Third-party notices</a>")
            .arg(documentUrl(QStringLiteral("LICENSE.txt"), QStringLiteral("LICENSE")),
                 documentUrl(QStringLiteral("THIRD-PARTY-NOTICES.txt"), QStringLiteral("THIRD-PARTY-NOTICES.txt")),
                 linkStyle),
        this);
    license->setTextFormat(Qt::RichText);
    license->setOpenExternalLinks(true);
    license->setAlignment(Qt::AlignCenter);
    license->setStyleSheet(QStringLiteral("color: #6f7f90; font-size: 11px;"));
    outer->addWidget(license);

    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
    connect(box, &QDialogButtonBox::accepted, this, [this] {
        apply();
        accept();
    });
    connect(box->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &SettingsDialog::apply);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    outer->addWidget(box);
}

void SettingsDialog::setDumpInputEventsHandler(std::function<void()> handler) {
    if (!handler) {
        return;
    }
    auto* button = new QPushButton(tr("Dump input events"), this);
    button->setToolTip(tr("Writes the input events of the loaded aircraft to the log (diagnostic)"));
    connect(button, &QPushButton::clicked, this, [handler = std::move(handler)] { handler(); });
    // Before the trailing stretch of the content
    auto* box = static_cast<QBoxLayout*>(contentLayout_);
    box->insertWidget(box->count() - 1, button);
}

void SettingsDialog::setProbe(app::AircraftProbe* probe, const QString& defaultFile) {
    if (probe == nullptr) {
        return;
    }
    auto* row = new QHBoxLayout();
    auto* toggle = new QPushButton(this);
    auto* write = new QPushButton(tr("Write test…"), this);
    auto* status = new QLabel(this);
    status->setProperty("role", "muted");
    status->setWordWrap(true);
    write->setToolTip(tr("Writes a variable through SimConnect to see whether it moves the aircraft (needs the probe ON)"));

    const auto refresh = [probe, toggle, write, status, this] {
        toggle->setText(probe->active() ? tr("Probe aircraft variables: ON (click to stop)")
                                        : tr("Probe aircraft variables… (OFF)"));
        write->setEnabled(probe->active());
        status->setText(probe->active() ? tr("Probing %1 variables. Log: %2")
                                              .arg(probe->variableCount())
                                              .arg(QString::fromStdString(probe->logPath()))
                                        : QString());
        status->setVisible(probe->active());
    };
    toggle->setToolTip(tr("Diagnostic for any aircraft: logs the value and every change of a list of variables (PROBE lines "
                          "in the log and in a probe-<date>.log file)"));
    connect(toggle, &QPushButton::clicked, this, [=, this] {
        if (probe->active()) {
            probe->stop();
            refresh();
            return;
        }
        const QString file = QFileDialog::getOpenFileName(this, tr("Candidate variables"), defaultFile,
                                                          tr("Candidate lists (*.txt);;All files (*)"));
        if (file.isEmpty()) {
            return;
        }
        QFile input(file);
        if (!input.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, tr("Probe aircraft variables"), tr("Cannot read %1").arg(file));
            return;
        }
        const auto candidates = app::parseProbeCandidates(input.readAll().toStdString());
        if (!candidates.errors.empty()) {
            QString errors;
            for (std::size_t i = 0; i < candidates.errors.size() && i < 8; ++i) {
                errors += "\n" + QString::fromStdString(candidates.errors[i]);
            }
            QMessageBox::warning(this, tr("Probe aircraft variables"),
                                 tr("%1 line(s) of the list were ignored:%2").arg(candidates.errors.size()).arg(errors));
        }
        if (!probe->start(candidates.variables, QFileInfo(file).fileName().toStdString())) {
            QMessageBox::warning(this, tr("Probe aircraft variables"), tr("The list has no variables."));
        }
        refresh();
    });
    connect(write, &QPushButton::clicked, this, [probe, this] {
        ProbeWriteDialog dialog(*probe, this);
        dialog.exec();
    });
    refresh();

    row->addWidget(toggle);
    row->addWidget(write);
    row->addStretch(1);
    // Before the trailing stretch of the content
    auto* box = static_cast<QBoxLayout*>(contentLayout_);
    box->insertLayout(box->count() - 1, row);
    box->insertWidget(box->count() - 1, status);
}

QComboBox* SettingsDialog::makeVoiceCombo(const std::string& current) {
    auto* combo = new QComboBox(this);
    fillVoiceCombo(combo, QString::fromStdString(current));
    return combo;
}

void SettingsDialog::fillVoiceCombo(QComboBox* combo, const QString& current) {
    const QString code = language_->currentData().toString();
    combo->clear();
    for (const auto& language : languages_) {
        if (QString::fromStdString(language.code) == code) {
            for (const auto& voice : language.voices) {
                combo->addItem(QString::fromStdString(voice));
            }
        }
    }
    if (combo->findText(current) < 0) {
        combo->addItem(current);
    }
    combo->setCurrentText(current);
}

void SettingsDialog::buildVoiceGroup(QLayout* parent) {
    auto* group = new QGroupBox(tr("Voice recognition (preview)"), this);
    auto* box = new QVBoxLayout(group);

    auto* form = new QFormLayout();
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    operationMode_ = new QComboBox(group);
    operationMode_->addItem(tr("Button"), static_cast<int>(app::OperationMode::Button));
    operationMode_->addItem(tr("Voice recognition"), static_cast<int>(app::OperationMode::VoiceRecognition));
    operationMode_->setCurrentIndex(settings_.operationMode == app::OperationMode::VoiceRecognition ? 1 : 0);
    operationMode_->setToolTip(tr("Button: the primary button gives your orders. Voice recognition: you say them, and the "
                                  "primary button switches the microphone on and off"));
    form->addRow(tr("Operation mode"), operationMode_);
    // a voice language without a speech model (see app::voiceRecognitionAvailable) works with the button only
    auto* noRecognition = new QLabel(tr("There is no speech recognition model for this voice language: use the button."), group);
    noRecognition->setProperty("role", "muted");
    noRecognition->setWordWrap(true);
    form->addRow(noRecognition);
    const auto updateModeAvailability = [this, noRecognition] {
        const bool available = app::voiceRecognitionAvailable(language_->currentData().toString().toStdString());
        if (auto* model = qobject_cast<QStandardItemModel*>(operationMode_->model())) {
            if (auto* item = model->item(operationMode_->findData(static_cast<int>(app::OperationMode::VoiceRecognition)))) {
                item->setEnabled(available);
            }
        }
        if (!available) {
            operationMode_->setCurrentIndex(operationMode_->findData(static_cast<int>(app::OperationMode::Button)));
        }
        noRecognition->setVisible(!available);
    };
    updateModeAvailability();
    connect(language_, &QComboBox::currentIndexChanged, this, updateModeAvailability);

    audioInput_ = new QComboBox(group);
    audioInput_->addItem(tr("System default"), QString());
    for (const auto& name : queries_.audioInputDevices()) {
        audioInput_->addItem(QString::fromStdString(name), QString::fromStdString(name));
    }
    const QString device = QString::fromStdString(settings_.audioInputDevice);
    if (!device.isEmpty() && audioInput_->findData(device) < 0) {
        audioInput_->addItem(tr("%1 (not found)").arg(device), device);
    }
    audioInput_->setCurrentIndex(std::max(0, audioInput_->findData(device)));
    form->addRow(tr("Audio input device"), audioInput_);
    box->addLayout(form);

    buildBindingEditor(box, tr("Soft mute button or key"), settings_.softMuteButton, softMute_,
                       {Kind::None, Kind::Keyboard, Kind::Joystick}, true);
    auto* note = new QLabel(tr("While you hold it, the crew does not listen: use the push-to-talk of your ATC client, so "
                               "that what you say to ATC is never heard. It is only observed, the other application "
                               "keeps receiving it."),
                            group);
    note->setProperty("role", "muted");
    note->setWordWrap(true);
    box->addWidget(note);

    const auto& voice = queries_.status().voice;
    auto* state = new QLabel(voice.available ? tr("Speech recognition is ready.")
                                             : tr("Speech recognition is not available: %1")
                                                   .arg(QString::fromStdString(voice.unavailableReason)),
                             group);
    state->setProperty("role", "muted");
    state->setWordWrap(true);
    box->addWidget(state);
    parent->addWidget(group);
}

void SettingsDialog::buildBindingEditor(QLayout* parent, const QString& title, const app::ButtonBinding& binding,
                                        BindingEditor& editor, std::vector<Kind> kinds, bool observedOnly) {
    auto* heading = new QLabel(title, this);
    heading->setProperty("role", "title");
    editor.kind = new QComboBox(this);
    for (const auto kind : kinds) {
        editor.kind->addItem(kindName(kind), static_cast<int>(kind));
    }
    editor.kind->setCurrentIndex(editor.kind->findData(static_cast<int>(binding.kind)));
    editor.value = new QLineEdit(QString::fromStdString(binding.value), this);
    editor.capture = new BindingCaptureButton(controllers_, this);
    editor.capture->setAllowModifierKeys(observedOnly);
    editor.hint = new QLabel(hintOf(binding.kind), this);
    editor.hint->setProperty("role", "muted");
    editor.hint->setWordWrap(true);

    auto* row = new QHBoxLayout();
    row->addWidget(editor.kind, 1);
    row->addWidget(editor.value, 2);
    row->addWidget(editor.capture, 2);
    parent->addWidget(heading);
    static_cast<QBoxLayout*>(parent)->addLayout(row);
    parent->addWidget(editor.hint);

    // The editor lives in this dialog (member), so the pointer stays valid. The capture button only keeps the value of
    // the kind it was set for: another kind starts empty.
    const Kind initialKind = binding.kind;
    const QString initialValue = QString::fromStdString(binding.value);
    auto update = [&editor, initialKind, initialValue] {
        const auto kind = static_cast<Kind>(editor.kind->currentData().toInt());
        const bool captured = kind == Kind::Keyboard || kind == Kind::Joystick;
        editor.hint->setText(hintOf(kind));
        editor.value->setVisible(!captured);
        editor.value->setEnabled(kind != Kind::None);
        editor.capture->setVisible(captured);
        if (captured) {
            editor.capture->setKind(kind);
            editor.capture->setValue(kind == initialKind ? initialValue : QString());
        }
    };
    connect(editor.kind, &QComboBox::currentIndexChanged, this, update);
    update();
}

void SettingsDialog::buildSsrGroup(QLayout* parent) {
    auto* group = new QGroupBox(tr("Transponder"), this);
    auto* form = new QFormLayout(group);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    ssrPolicy_ = new QComboBox(group);
    ssrPolicy_->addItem(tr("VATSIM: transponder ON before start, STBY at the parking"), static_cast<int>(app::SsrPolicy::Vatsim));
    ssrPolicy_->addItem(tr("IVAO: transponder ON at the line-up, STBY after landing"), static_cast<int>(app::SsrPolicy::Ivao));
    ssrPolicy_->setCurrentIndex(std::max(0, ssrPolicy_->findData(static_cast<int>(settings_.ssrPolicy))));
    ssrPolicy_->setToolTip(tr("When the crew switches the transponder on and to standby. The TCAS goes to TA/RA at the line-up and to STBY after landing in any case. The same for every aircraft."));
    form->addRow(tr("SSR policy"), ssrPolicy_);
    parent->addWidget(group);
}

void SettingsDialog::editAircraftControls() {
    std::vector<AircraftControlsDialog::Aircraft> aircraft;
    for (const auto& module : queries_.aircraftModules().modules()) {
        aircraft.push_back({module->id(), QString::fromStdString(module->displayName())});
    }
    // the general bindings as they are edited now, which may not be applied yet
    app::EffectiveBindings general;
    general.primary = bindingOf(primary_);
    general.secondary = bindingOf(secondary_);
    general.softMute = bindingOf(softMute_);
    AircraftControlsDialog dialog(std::move(aircraft), general, aircraftControls_, controllers_, this);
    if (dialog.exec() == QDialog::Accepted) {
        aircraftControls_ = dialog.controls();
    }
}

void SettingsDialog::buildAircraftOptions(QLayout* parent, const app::Settings& settings) {
    for (const auto& module : queries_.aircraftModules().modules()) {
        const auto options = module->options();
        if (options.empty()) {
            continue;
        }
        auto* group = new QGroupBox(QString::fromStdString(module->displayName()), this);
        auto* form = new QFormLayout(group);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for (const auto& option : options) {
            auto* combo = new QComboBox(group);
            for (const auto& choice : option.choices) {
                combo->addItem(QString::fromStdString(choice.label), QString::fromStdString(choice.key));
            }
            std::string current = option.defaultChoice;
            if (const auto m = settings.aircraftOptions.find(module->id()); m != settings.aircraftOptions.end()) {
                if (const auto o = m->second.find(option.key); o != m->second.end()) {
                    current = o->second;
                }
            }
            combo->setCurrentIndex(std::max(0, combo->findData(QString::fromStdString(current))));
            form->addRow(QString::fromStdString(option.label), combo);
            optionCombos_[module->id()][option.key] = combo;
        }
        parent->addWidget(group);
    }
}

void SettingsDialog::buildTestActions(QLayout* parent) {
    const auto actions = queries_.testActions();
    auto* group = new QGroupBox(tr("Cockpit tests"), this);
    auto* box = new QVBoxLayout(group);
    if (actions.empty()) {
        auto* none = new QLabel(tr("No test actions: no supported aircraft is loaded."), group);
        none->setProperty("role", "muted");
        none->setWordWrap(true);
        box->addWidget(none);
    } else {
        auto* module = new QLabel(QString::fromStdString(queries_.status().moduleName), group);
        module->setProperty("role", "muted");
        box->addWidget(module);
        for (const auto& action : actions) {
            auto* row = new QHBoxLayout();
            auto* label = new QLabel(QString::fromStdString(action.label), group);
            label->setWordWrap(true);
            auto* run = new QPushButton(tr("Run"), group);
            connect(run, &QPushButton::clicked, this, [this, id = action.id] { commands_.runTestAction(id); });
            row->addWidget(label, 1);
            row->addWidget(run);
            box->addLayout(row);
        }
    }
    parent->addWidget(group);
}

app::ButtonBinding SettingsDialog::bindingOf(const BindingEditor& editor) const {
    app::ButtonBinding binding;
    binding.kind = static_cast<Kind>(editor.kind->currentData().toInt());
    if (binding.kind == Kind::Keyboard || binding.kind == Kind::Joystick) {
        binding.value = editor.capture->value().toStdString();
    } else if (binding.kind != Kind::None) {
        binding.value = editor.value->text().trimmed().toStdString();
    }
    return binding;
}

app::Settings SettingsDialog::collect() const {
    app::Settings settings = settings_;
    settings.userSeat = static_cast<domain::Seat>(seat_->currentData().toInt());
    settings.voiceLanguage = language_->currentData().toString().toStdString();
    settings.captainVoice = captainVoice_->currentText().toStdString();
    settings.firstOfficerVoice = officerVoice_->currentText().toStdString();
    settings.volume = volume_->value() / 100.0;
    settings.cabinCrew = cabinCrew_->isChecked();
    settings.dispatcher = dispatcher_->isChecked();
    settings.simbriefUsername = simbriefUsername_->text().trimmed().toStdString();
    settings.attendantVoice = attendantVoice_->currentData().toString().toStdString();
    settings.cabinVolume = cabinVolume_->value() / 100.0;
    settings.startMinimized = startMinimized_->isChecked();
    settings.closeWithSimulator = closeWithSimulator_->isChecked();
    settings.primaryButton = bindingOf(primary_);
    settings.secondaryButton = bindingOf(secondary_);
    settings.operationMode = static_cast<app::OperationMode>(operationMode_->currentData().toInt());
    settings.audioInputDevice = audioInput_->currentData().toString().toStdString();
    settings.softMuteButton = bindingOf(softMute_);
    settings.aircraftControls = aircraftControls_;
    settings.ssrPolicy = static_cast<app::SsrPolicy>(ssrPolicy_->currentData().toInt());
    for (const auto& [moduleId, combos] : optionCombos_) {
        for (const auto& [key, combo] : combos) {
            settings.aircraftOptions[moduleId][key] = combo->currentData().toString().toStdString();
        }
    }
    return settings;
}

void SettingsDialog::apply() {
    settings_ = collect();
    commands_.updateSettings(settings_);
}

}  // namespace vc::ui

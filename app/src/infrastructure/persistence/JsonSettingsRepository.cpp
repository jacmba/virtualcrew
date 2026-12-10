#include "JsonSettingsRepository.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace vc::infra {

using app::ButtonBinding;
using app::Settings;

namespace {

constexpr ButtonBinding::Kind ALL_KINDS[] = {ButtonBinding::Kind::None, ButtonBinding::Kind::SimEvent,
                                             ButtonBinding::Kind::LocalVariable, ButtonBinding::Kind::Keyboard,
                                             ButtonBinding::Kind::Joystick};

QString kindToString(ButtonBinding::Kind kind) {
    switch (kind) {
        case ButtonBinding::Kind::None: return "none";
        case ButtonBinding::Kind::SimEvent: return "simEvent";
        case ButtonBinding::Kind::LocalVariable: return "localVariable";
        case ButtonBinding::Kind::Keyboard: return "keyboard";
        case ButtonBinding::Kind::Joystick: return "joystick";
    }
    return "none";
}

QJsonObject toJson(const ButtonBinding& binding) {
    return {{"kind", kindToString(binding.kind)}, {"value", QString::fromStdString(binding.value)}};
}

void readBinding(const QJsonValue& json, ButtonBinding& binding) {
    if (!json.isObject()) {
        return;
    }
    const QJsonObject object = json.toObject();
    if (const auto value = object.value("value"); value.isString()) {
        binding.value = value.toString().toStdString();
    }
    if (const auto kind = object.value("kind"); kind.isString()) {
        for (const auto candidate : ALL_KINDS) {
            if (kind.toString() == kindToString(candidate)) {
                binding.kind = candidate;
            }
        }
    }
}

void readString(const QJsonValue& json, std::string& target) {
    if (json.isString()) {
        target = json.toString().toStdString();
    }
}

}  // namespace

JsonSettingsRepository::JsonSettingsRepository(QString path) : path_(std::move(path)) {}

QString JsonSettingsRepository::defaultPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/settings.json";
}

Settings JsonSettingsRepository::load() const {
    Settings settings;
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly)) {
        return settings;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        return settings;
    }
    const QJsonObject root = document.object();

    if (const auto seat = root.value("userSeat"); seat.isString()) {
        if (seat.toString() == "captain") {
            settings.userSeat = domain::Seat::Captain;
        } else if (seat.toString() == "firstOfficer") {
            settings.userSeat = domain::Seat::FirstOfficer;
        }
    }
    readString(root.value("voiceLanguage"), settings.voiceLanguage);
    if (settings.voiceLanguage.empty()) {
        settings.voiceLanguage = Settings{}.voiceLanguage;
    }
    readString(root.value("captainVoice"), settings.captainVoice);
    readString(root.value("firstOfficerVoice"), settings.firstOfficerVoice);
    if (const auto volume = root.value("volume"); volume.isDouble()) {
        settings.volume = qBound(0.0, volume.toDouble(), 1.0);
    }
    if (const auto cabin = root.value("cabinCrew"); cabin.isBool()) {
        settings.cabinCrew = cabin.toBool();
    }
    if (const auto dispatcher = root.value("dispatcher"); dispatcher.isBool()) {
        settings.dispatcher = dispatcher.toBool();
    }
    readString(root.value("simbriefUsername"), settings.simbriefUsername);
    if (const auto cabinVolume = root.value("cabinVolume"); cabinVolume.isDouble()) {
        settings.cabinVolume = qBound(0.0, cabinVolume.toDouble(), 1.0);
    }
    if (const auto attendant = root.value("attendantVoice"); attendant.isString()) {
        settings.attendantVoice = attendant.toString() == "male" ? "male" : "female";
    }
    if (const auto minimized = root.value("startMinimized"); minimized.isBool()) {
        settings.startMinimized = minimized.toBool();
    }
    if (const auto close = root.value("closeWithSimulator"); close.isBool()) {
        settings.closeWithSimulator = close.toBool();
    }
    readBinding(root.value("primaryButton"), settings.primaryButton);
    readBinding(root.value("secondaryButton"), settings.secondaryButton);
    if (const auto mode = root.value("operationMode"); mode.isString()) {
        settings.operationMode =
            mode.toString() == "voice" ? app::OperationMode::VoiceRecognition : app::OperationMode::Button;
    }
    readBinding(root.value("softMuteButton"), settings.softMuteButton);
    readString(root.value("audioInputDevice"), settings.audioInputDevice);

    if (const auto options = root.value("aircraftOptions"); options.isObject()) {
        const QJsonObject modules = options.toObject();
        for (auto module = modules.begin(); module != modules.end(); ++module) {
            if (!module.value().isObject()) {
                continue;
            }
            const QJsonObject choices = module.value().toObject();
            auto& target = settings.aircraftOptions[module.key().toStdString()];
            for (auto choice = choices.begin(); choice != choices.end(); ++choice) {
                if (choice.value().isString()) {
                    target[choice.key().toStdString()] = choice.value().toString().toStdString();
                }
            }
        }
    }
    return settings;
}

void JsonSettingsRepository::save(const Settings& settings) {
    QJsonObject options;
    for (const auto& [module, choices] : settings.aircraftOptions) {
        QJsonObject choicesJson;
        for (const auto& [key, value] : choices) {
            choicesJson[QString::fromStdString(key)] = QString::fromStdString(value);
        }
        options[QString::fromStdString(module)] = choicesJson;
    }

    const QJsonObject root{
        {"userSeat", settings.userSeat == domain::Seat::Captain ? "captain" : "firstOfficer"},
        {"voiceLanguage", QString::fromStdString(settings.voiceLanguage)},
        {"captainVoice", QString::fromStdString(settings.captainVoice)},
        {"firstOfficerVoice", QString::fromStdString(settings.firstOfficerVoice)},
        {"volume", settings.volume},
        {"cabinCrew", settings.cabinCrew},
        {"dispatcher", settings.dispatcher},
        {"simbriefUsername", QString::fromStdString(settings.simbriefUsername)},
        {"cabinVolume", settings.cabinVolume},
        {"attendantVoice", QString::fromStdString(settings.attendantVoice)},
        {"startMinimized", settings.startMinimized},
        {"closeWithSimulator", settings.closeWithSimulator},
        {"primaryButton", toJson(settings.primaryButton)},
        {"secondaryButton", toJson(settings.secondaryButton)},
        {"operationMode", settings.operationMode == app::OperationMode::VoiceRecognition ? "voice" : "button"},
        {"softMuteButton", toJson(settings.softMuteButton)},
        {"audioInputDevice", QString::fromStdString(settings.audioInputDevice)},
        {"aircraftOptions", options},
    };

    QDir().mkpath(QFileInfo(path_).absolutePath());
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

}  // namespace vc::infra

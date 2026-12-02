#include "infrastructure/input/JoystickReader.h"

#include <QString>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <map>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

namespace vc::infra {

namespace {

bool parseUnsigned(const std::string& text, unsigned& out) {
    if (text.empty()) {
        return false;
    }
    const char* first = text.data();
    const char* last = first + text.size();
    const auto [end, error] = std::from_chars(first, last, out);
    return error == std::errc{} && end == last;
}

bool equalsNoCase(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::toupper(static_cast<unsigned char>(x)) == std::toupper(static_cast<unsigned char>(y));
           });
}

bool isDeviceKey(const std::string& device) {
    std::string upper = device;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](char ch) { return static_cast<char>(std::toupper(static_cast<unsigned char>(ch))); });
    return upper.rfind("VID_", 0) == 0 && upper.find("&PID_") != std::string::npos;
}

/** "VID_xxxx&PID_yyyy" without the occurrence */
std::string keyBase(const std::string& key) {
    return key.substr(0, key.find('#'));
}

/** OEM name of the device from the registry (what the Windows game controllers panel shows) */
std::string oemName(unsigned vendorId, unsigned productId) {
    wchar_t path[256];
    swprintf_s(path,
               L"System\\CurrentControlSet\\Control\\MediaProperties\\PrivateProperties\\Joystick\\OEM\\VID_%04X&PID_%04X",
               vendorId, productId);
    wchar_t buffer[256]{};
    DWORD size = sizeof(buffer) - sizeof(wchar_t);
    if (RegGetValueW(HKEY_CURRENT_USER, path, L"OEMName", RRF_RT_REG_SZ, nullptr, buffer, &size) != ERROR_SUCCESS) {
        return {};
    }
    return QString::fromWCharArray(buffer).trimmed().toStdString();
}

}  // namespace

std::optional<JoystickButtonRef> parseJoystickValue(const std::string& value) {
    const auto bar = value.find('|');
    const std::string head = value.substr(0, bar);
    std::string label = bar == std::string::npos ? std::string{} : value.substr(bar + 1);
    const auto slash = head.rfind('/');
    if (slash == std::string::npos || slash == 0) {
        return std::nullopt;
    }
    unsigned button = 0;
    if (!parseUnsigned(head.substr(slash + 1), button) || button < 1 || button > kJoystickMaxButton) {
        return std::nullopt;
    }
    return JoystickButtonRef{head.substr(0, slash), button, std::move(label)};
}

std::string joystickValue(const std::string& device, unsigned button, const std::string& label) {
    std::string value = device + "/" + std::to_string(button);
    if (!label.empty()) {
        std::string clean = label;
        std::replace(clean.begin(), clean.end(), '|', ' ');
        value += "|" + clean;
    }
    return value;
}

std::string joystickDeviceKey(unsigned vendorId, unsigned productId, unsigned occurrence) {
    char text[48];
    std::snprintf(text, sizeof(text), "VID_%04X&PID_%04X#%u", vendorId & 0xFFFFu, productId & 0xFFFFu, occurrence);
    return text;
}

std::string joystickDisplayText(const std::string& value) {
    const auto ref = parseJoystickValue(value);
    if (!ref) {
        return value;
    }
    const std::string& name = ref->label.empty() ? ref->device : ref->label;
    return name + " / " + std::to_string(ref->button);
}

std::vector<JoystickState> JoystickReader::scan() {
    std::vector<JoystickState> states;
    std::map<std::string, unsigned> occurrences;
    for (unsigned id = 0; id < kMaxDevices; ++id) {
        JOYINFOEX info{};
        info.dwSize = sizeof(info);
        info.dwFlags = JOY_RETURNBUTTONS;
        if (joyGetPosEx(id, &info) != JOYERR_NOERROR) {
            known_[id].reset();
            continue;
        }
        JOYCAPSW caps{};
        Known known;
        if (joyGetDevCapsW(id, &caps, sizeof(caps)) == JOYERR_NOERROR) {
            known.name = QString::fromWCharArray(caps.szPname).toStdString();
            if (caps.wMid != 0 || caps.wPid != 0) {
                const std::string base = keyBase(joystickDeviceKey(caps.wMid, caps.wPid, 0));
                known.key = base + "#" + std::to_string(occurrences[base]++);
                known.label = oemName(caps.wMid, caps.wPid);
            }
        }
        if (known.label.empty()) {
            known.label = known.name;
        }
        known_[id] = known;
        states.push_back(JoystickState{id, known.name, info.dwButtons, known.key, known.label});
    }
    lastScan_ = std::chrono::steady_clock::now();
    return states;
}

std::vector<JoystickState> JoystickReader::read() {
    const auto now = std::chrono::steady_clock::now();
    if (!lastScan_ || now - *lastScan_ >= kRescanInterval) {
        return scan();
    }
    // Between scans only the known devices are polled (cheap); a failing one forces a scan
    std::vector<JoystickState> states;
    for (unsigned id = 0; id < kMaxDevices; ++id) {
        if (!known_[id]) {
            continue;
        }
        JOYINFOEX info{};
        info.dwSize = sizeof(info);
        info.dwFlags = JOY_RETURNBUTTONS;
        if (joyGetPosEx(id, &info) != JOYERR_NOERROR) {
            return scan();
        }
        states.push_back(JoystickState{id, known_[id]->name, info.dwButtons, known_[id]->key, known_[id]->label});
    }
    return states;
}

const JoystickState* JoystickReader::resolve(const JoystickButtonRef& ref, const std::vector<JoystickState>& states) {
    if (isDeviceKey(ref.device)) {
        // Without occurrence it is the first device with that VID/PID
        const std::string wanted = ref.device.find('#') == std::string::npos ? ref.device + "#0" : ref.device;
        for (const auto& state : states) {
            if (equalsNoCase(state.key, wanted)) {
                return &state;
            }
        }
        return nullptr;
    }
    for (const auto& state : states) {
        if (state.name == ref.device) {
            return &state;
        }
    }
    // Fallback: the device is an index
    unsigned index = 0;
    if (parseUnsigned(ref.device, index)) {
        for (const auto& state : states) {
            if (state.id == index) {
                return &state;
            }
        }
    }
    return nullptr;
}

bool JoystickReader::isPressed(const JoystickButtonRef& ref, const std::vector<JoystickState>& states) {
    const auto* state = resolve(ref, states);
    return state != nullptr && (state->buttons & (1ul << (ref.button - 1))) != 0;
}

}  // namespace vc::infra

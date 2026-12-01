#include "infrastructure/input/JoystickReader.h"

#include <QString>
#include <charconv>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

namespace vc::infra {

std::optional<JoystickButtonRef> parseJoystickValue(const std::string& value) {
    const auto slash = value.rfind('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= value.size()) {
        return std::nullopt;
    }
    unsigned button = 0;
    const char* first = value.data() + slash + 1;
    const char* last = value.data() + value.size();
    const auto [end, error] = std::from_chars(first, last, button);
    if (error != std::errc{} || end != last || button < 1 || button > 32) {
        return std::nullopt;
    }
    return JoystickButtonRef{value.substr(0, slash), button};
}

std::string joystickValue(const std::string& device, unsigned button) {
    return device + "/" + std::to_string(button);
}

std::vector<JoystickState> JoystickReader::read() {
    std::vector<JoystickState> states;
    for (unsigned id = 0; id < kMaxDevices; ++id) {
        JOYINFOEX info{};
        info.dwSize = sizeof(info);
        info.dwFlags = JOY_RETURNBUTTONS;
        if (joyGetPosEx(id, &info) != JOYERR_NOERROR) {
            names_[id].reset();
            continue;
        }
        if (!names_[id]) {
            JOYCAPSW caps{};
            names_[id] = joyGetDevCapsW(id, &caps, sizeof(caps)) == JOYERR_NOERROR
                             ? QString::fromWCharArray(caps.szPname).toStdString()
                             : std::string{};
        }
        states.push_back(JoystickState{id, *names_[id], info.dwButtons});
    }
    return states;
}

bool JoystickReader::isPressed(const JoystickButtonRef& ref, const std::vector<JoystickState>& states) {
    const unsigned long mask = 1ul << (ref.button - 1);
    for (const auto& state : states) {
        if (state.name == ref.device) {
            return (state.buttons & mask) != 0;
        }
    }
    // Fallback: the device is an index
    unsigned index = 0;
    const char* first = ref.device.data();
    const char* last = first + ref.device.size();
    const auto [end, error] = std::from_chars(first, last, index);
    if (error == std::errc{} && end == last) {
        for (const auto& state : states) {
            if (state.id == index) {
                return (state.buttons & mask) != 0;
            }
        }
    }
    return false;
}

}  // namespace vc::infra

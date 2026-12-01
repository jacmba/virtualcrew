#pragma once

#include <QString>
#include <optional>

namespace vc::infra {

/** A global hotkey in Win32 terms */
struct Hotkey {
    /** MOD_CONTROL / MOD_SHIFT / MOD_ALT / MOD_WIN and MOD_NOREPEAT */
    unsigned modifiers = 0;
    /** Virtual key code */
    unsigned virtualKey = 0;

    bool operator==(const Hotkey&) const = default;
};

/** Parses a portable key sequence ("Ctrl+Shift+F1"); nullopt if it is empty, has several chords or an unknown key */
[[nodiscard]] std::optional<Hotkey> parseHotkey(const QString& text);

}  // namespace vc::infra

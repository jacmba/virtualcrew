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

/**
 * Virtual key that types a character in a keyboard layout (`layout`: an HKL, null: the layout of the calling thread).
 * Works for the characters of the OEM keys of non-US layouts, e.g. the "º" key left of 1 of the Spanish keyboard
 * (VK_OEM_5). If the layout has no such character, a fixed table of the usual OEM keys answers; 0 if unknown.
 */
[[nodiscard]] unsigned virtualKeyForCharacter(char32_t character, void* layout = nullptr);

/** Parses a portable key sequence ("Ctrl+Shift+F1"); nullopt if it is empty, has several chords or an unknown key */
[[nodiscard]] std::optional<Hotkey> parseHotkey(const QString& text);

}  // namespace vc::infra

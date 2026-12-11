#include "infrastructure/input/KeyMapping.h"

#include <QKeySequence>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace vc::infra {

namespace {

/** The OEM key that usually types a character, for a layout that does not have it (Spanish keys, then US punctuation) */
unsigned fallbackVirtualKey(char32_t character) {
    switch (character) {
        case U'\u00BA':  // masculine ordinal, left of 1
        case U'\u00AA':
        case U'\\':
        case U'|': return VK_OEM_5;
        case U'\u00F1':  // n with tilde
        case U'\u00D1':
        case U'`':
        case U'~': return VK_OEM_3;
        case U'\u00E7':  // c with cedilla
        case U'\u00C7':
        case U'/':
        case U'?': return VK_OEM_2;
        case U'\u00A1':  // inverted exclamation mark
        case U']': return VK_OEM_6;
        case U'\u00B4':  // acute accent
        case U'\'':
        case U'"': return VK_OEM_7;
        case U';': return VK_OEM_1;
        case U'=': return VK_OEM_PLUS;
        case U',': return VK_OEM_COMMA;
        case U'-': return VK_OEM_MINUS;
        case U'.': return VK_OEM_PERIOD;
        case U'[': return VK_OEM_4;
        default: return 0;
    }
}

/** Virtual key of a Qt key, 0 if unknown */
unsigned virtualKeyOf(Qt::Key key) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return static_cast<unsigned>('A' + (key - Qt::Key_A));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return static_cast<unsigned>('0' + (key - Qt::Key_0));
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        return static_cast<unsigned>(VK_F1 + (key - Qt::Key_F1));
    }
    switch (key) {
        case Qt::Key_Space: return VK_SPACE;
        case Qt::Key_Return:
        case Qt::Key_Enter: return VK_RETURN;
        case Qt::Key_Tab: return VK_TAB;
        case Qt::Key_Backspace: return VK_BACK;
        case Qt::Key_Escape: return VK_ESCAPE;
        case Qt::Key_Left: return VK_LEFT;
        case Qt::Key_Right: return VK_RIGHT;
        case Qt::Key_Up: return VK_UP;
        case Qt::Key_Down: return VK_DOWN;
        case Qt::Key_Insert: return VK_INSERT;
        case Qt::Key_Delete: return VK_DELETE;
        case Qt::Key_Home: return VK_HOME;
        case Qt::Key_End: return VK_END;
        case Qt::Key_PageUp: return VK_PRIOR;
        case Qt::Key_PageDown: return VK_NEXT;
        case Qt::Key_Pause: return VK_PAUSE;
        case Qt::Key_Print: return VK_SNAPSHOT;
        case Qt::Key_ScrollLock: return VK_SCROLL;
        case Qt::Key_CapsLock: return VK_CAPITAL;
        case Qt::Key_NumLock: return VK_NUMLOCK;
        case Qt::Key_MediaPlay: return VK_MEDIA_PLAY_PAUSE;
        case Qt::Key_MediaNext: return VK_MEDIA_NEXT_TRACK;
        case Qt::Key_MediaPrevious: return VK_MEDIA_PREV_TRACK;
        case Qt::Key_MediaStop: return VK_MEDIA_STOP;
        // modifier keys on their own (a push-to-talk key, observed only: either side)
        case Qt::Key_Control: return VK_CONTROL;
        case Qt::Key_Shift: return VK_SHIFT;
        case Qt::Key_Alt: return VK_MENU;
        case Qt::Key_Meta: return VK_LWIN;
        default: break;
    }
    // Other printable keys (punctuation, and the letters and signs of other layouts: Qt::Key is their Unicode value)
    if (key >= 0x20 && key <= 0xffff && key != 0x7f) {
        return virtualKeyForCharacter(static_cast<char32_t>(key));
    }
    return 0;
}

}  // namespace

unsigned virtualKeyForCharacter(char32_t character, void* layout) {
    if (character == 0 || character > 0xffff) {
        return 0;
    }
    const HKL hkl = layout != nullptr ? static_cast<HKL>(layout) : GetKeyboardLayout(0);
    const SHORT scan = VkKeyScanExW(static_cast<WCHAR>(character), hkl);
    if (scan != -1) {
        return static_cast<unsigned>(scan & 0xff);
    }
    return fallbackVirtualKey(character);
}

std::optional<Hotkey> parseHotkey(const QString& text) {
    // a modifier key on its own: that key, whichever side (only observed, e.g. a push-to-talk key)
    static const struct {
        const char* name;
        unsigned virtualKey;
    } alone[] = {{"ctrl", VK_CONTROL}, {"control", VK_CONTROL}, {"shift", VK_SHIFT}, {"alt", VK_MENU}, {"meta", VK_LWIN}};
    for (const auto& candidate : alone) {
        if (text.trimmed().compare(QLatin1String(candidate.name), Qt::CaseInsensitive) == 0) {
            Hotkey hotkey;
            hotkey.virtualKey = candidate.virtualKey;
            return hotkey;
        }
    }
    const QKeySequence sequence = QKeySequence::fromString(text.trimmed(), QKeySequence::PortableText);
    if (sequence.count() != 1) {
        return std::nullopt;
    }
    const QKeyCombination combination = sequence[0];
    const auto modifiers = combination.keyboardModifiers();
    const unsigned vk = virtualKeyOf(combination.key());
    if (vk == 0) {
        return std::nullopt;
    }
    Hotkey hotkey;
    hotkey.virtualKey = vk;
    hotkey.modifiers = MOD_NOREPEAT;
    if (modifiers.testFlag(Qt::ControlModifier)) {
        hotkey.modifiers |= MOD_CONTROL;
    }
    if (modifiers.testFlag(Qt::ShiftModifier)) {
        hotkey.modifiers |= MOD_SHIFT;
    }
    if (modifiers.testFlag(Qt::AltModifier)) {
        hotkey.modifiers |= MOD_ALT;
    }
    if (modifiers.testFlag(Qt::MetaModifier)) {
        hotkey.modifiers |= MOD_WIN;
    }
    return hotkey;
}

}  // namespace vc::infra

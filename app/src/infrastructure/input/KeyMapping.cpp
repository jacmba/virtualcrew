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
        default: break;
    }
    // Other printable keys (punctuation): the virtual key of the character in the current keyboard layout
    if (key >= 0x20 && key < 0x7f) {
        const SHORT scan = VkKeyScanW(static_cast<WCHAR>(key));
        if (scan != -1) {
            return static_cast<unsigned>(scan & 0xff);
        }
    }
    return 0;
}

}  // namespace

std::optional<Hotkey> parseHotkey(const QString& text) {
    const QKeySequence sequence = QKeySequence::fromString(text.trimmed(), QKeySequence::PortableText);
    if (sequence.count() != 1) {
        return std::nullopt;
    }
    const QKeyCombination combination = sequence[0];
    const unsigned vk = virtualKeyOf(combination.key());
    if (vk == 0) {
        return std::nullopt;
    }
    Hotkey hotkey;
    hotkey.virtualKey = vk;
    hotkey.modifiers = MOD_NOREPEAT;
    const auto modifiers = combination.keyboardModifiers();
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

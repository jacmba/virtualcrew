// The soft mute observes a key without taking it: these tests press a real key (F24, unused by anything) with
// SendInput and watch it through the observer.

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

#include <cstdlib>
#include <string_view>

#include "infrastructure/input/WindowsHoldObserver.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

using namespace vc;

namespace {

QCoreApplication& ensureApp() {
    static int argc = 1;
    static char name[] = "vc_qt_tests";
    static char* argv[] = {name, nullptr};
    if (QCoreApplication::instance() == nullptr) {
        static QCoreApplication instance(argc, argv);
        (void)instance;
    }
    return *QCoreApplication::instance();
}

void sendKey(WORD virtualKey, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = virtualKey;
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(INPUT));
}

/** Runs the event loop until the condition holds (the observer polls with a timer) */
template <typename Condition>
bool waitFor(Condition condition, int timeoutMs = 2000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    return condition();
}

/**
 * These tests need an interactive desktop: SendInput reaches no one in a service session (CI runner) or a locked
 * workstation. VC_HEADLESS_TESTS=1 skips them explicitly (the release and CI pipelines set it).
 */
bool withoutDesktop() {
    if (const char* headless = std::getenv("VC_HEADLESS_TESTS"); headless != nullptr && *headless != '\0' &&
                                                                 std::string_view(headless) != "0") {
        return true;
    }
    HDESK desktop = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (desktop == nullptr) {
        return true;
    }
    CloseDesktop(desktop);
    return false;
}

}  // namespace

#define SKIP_WITHOUT_DESKTOP()                                                 \
    if (withoutDesktop()) {                                                    \
        GTEST_SKIP() << "no interactive desktop (or VC_HEADLESS_TESTS is set)"; \
    }

TEST(WindowsHoldObserver, ReportsAKeyWhileItIsHeldAndTellsTheHandler) {
    SKIP_WITHOUT_DESKTOP()
    ensureApp();
    infra::WindowsHoldObserver observer;
    std::vector<bool> changes;
    observer.setHandler([&changes](bool held) { changes.push_back(held); });
    observer.bind({app::ButtonBinding::Kind::Keyboard, "F24"});
    EXPECT_FALSE(observer.held());

    sendKey(VK_F24, true);
    EXPECT_TRUE(waitFor([&observer] { return observer.held(); }));
    sendKey(VK_F24, false);
    EXPECT_TRUE(waitFor([&observer] { return !observer.held(); }));
    EXPECT_EQ(changes, (std::vector<bool>{true, false}));
}

TEST(WindowsHoldObserver, UnbindingReleasesAHeldMute) {
    SKIP_WITHOUT_DESKTOP()
    ensureApp();
    infra::WindowsHoldObserver observer;
    std::vector<bool> changes;
    observer.setHandler([&changes](bool held) { changes.push_back(held); });
    observer.bind({app::ButtonBinding::Kind::Keyboard, "F24"});
    sendKey(VK_F24, true);
    ASSERT_TRUE(waitFor([&observer] { return observer.held(); }));

    observer.bind({});  // the mode was switched off or the binding removed while the key is down
    EXPECT_FALSE(observer.held());
    EXPECT_EQ(changes, (std::vector<bool>{true, false}));
    sendKey(VK_F24, false);
}

TEST(WindowsHoldObserver, TheModifiersOfTheHotkeyMustBeDownToo) {
    SKIP_WITHOUT_DESKTOP()
    const auto hotkey = infra::parseHotkey("Shift+F24");
    ASSERT_TRUE(hotkey.has_value());
    sendKey(VK_F24, true);
    EXPECT_FALSE(infra::WindowsHoldObserver::isDown(*hotkey));
    sendKey(VK_SHIFT, true);
    EXPECT_TRUE(infra::WindowsHoldObserver::isDown(*hotkey));
    sendKey(VK_SHIFT, false);
    sendKey(VK_F24, false);
    EXPECT_FALSE(infra::WindowsHoldObserver::isDown(*hotkey));
}

TEST(WindowsHoldObserver, DoesNotTakeTheKeyFromOtherApplications) {
    SKIP_WITHOUT_DESKTOP()
    // the observer registers no hotkey: another program (the PTT of IVAO, VATSIM...) can still own the same key
    ensureApp();
    infra::WindowsHoldObserver observer;
    observer.bind({app::ButtonBinding::Kind::Keyboard, "F23"});
    constexpr int kId = 0x5A5A;
    const bool registered = RegisterHotKey(nullptr, kId, MOD_NOREPEAT, VK_F23) != 0;
    if (registered) {
        UnregisterHotKey(nullptr, kId);
    }
    EXPECT_TRUE(registered) << "the observer is holding the key (or another program owns F23)";
    // and it still sees the key while it is held
    sendKey(VK_F23, true);
    EXPECT_TRUE(waitFor([&observer] { return observer.held(); }));
    sendKey(VK_F23, false);
}

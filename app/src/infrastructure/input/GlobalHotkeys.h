#pragma once

#include <QAbstractNativeEventFilter>
#include <string>
#include <vector>

namespace vc::infra {

/**
 * System-wide keyboard shortcuts (Win32 RegisterHotKey, thread hotkeys of the GUI thread). A QAbstractNativeEventFilter
 * installed on the application catches WM_HOTKEY. Needs a running QCoreApplication.
 */
class GlobalHotkeys final : public QAbstractNativeEventFilter {
public:
    GlobalHotkeys();
    ~GlobalHotkeys() override;
    GlobalHotkeys(const GlobalHotkeys&) = delete;
    GlobalHotkeys& operator=(const GlobalHotkeys&) = delete;

    /** (Re)registers the hotkey `id` with a key sequence ("Ctrl+Shift+F1"); an empty text only unregisters it */
    bool bind(int id, const std::string& keySequence);

    /** Ids of the hotkeys pressed since the last call */
    [[nodiscard]] std::vector<int> takePressed();

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

private:
    void unbind(int id);

    std::vector<int> registered_;
    std::vector<int> pressed_;
};

}  // namespace vc::infra

#pragma once
// install.ini: what the installer put where, read back by the uninstaller.
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vcsetup {

struct InstallManifest {
    std::wstring version;
    std::wstring installDir;
    std::wstring exePath;
    std::wstring exeXmlPath;        // empty: exe.xml was not touched
    std::wstring exeXmlBackup;
    bool exeXmlCreated = false;     // exe.xml did not exist and was created by the installer
    std::wstring communityDir;      // empty: no Community folder installed
    std::vector<std::wstring> communityFolders; // folders of communityDir installed (names)
    std::wstring shortcutPath;      // empty: no shortcut
    std::vector<std::wstring> manualShortcutPaths; // shortcuts to the user manuals (one per language), repeated key
    bool registry = false;          // HKCU uninstall entry written
    std::vector<std::wstring> files; // installed files, relative to installDir (without install.ini and uninstall.exe)
};

inline constexpr const wchar_t* kManifestFileName = L"install.ini";
inline constexpr const wchar_t* kUninstallExeName = L"uninstall.exe";

// UTF-8, one key=value per line ("file" and "communityFolder" repeat).
std::string serializeManifest(const InstallManifest& m);
std::optional<InstallManifest> parseManifest(std::string_view text);

} // namespace vcsetup

#pragma once
// Install and uninstall operations, without UI. The UI and the silent mode call these.
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace vcsetup {

// User manuals installed next to virtualcrew.exe (part of the payload): VirtualCrew-Manual.pdf (English) and
// VirtualCrew-Manual_<XX>.pdf (one per other language, e.g. _ES).
// Name of the Start menu shortcut to a manual ("Virtual Crew User Manual.lnk", "Virtual Crew - Manual de usuario.lnk",
// "Virtual Crew User Manual (<XX>).lnk"); empty when fileName is not a manual file name.
std::wstring manualShortcutName(const std::wstring& fileName);
// The manuals found in dir (VirtualCrew-Manual*.pdf), sorted by file name; the English one first.
std::vector<std::filesystem::path> installedManuals(const std::filesystem::path& dir);

struct InstallOptions {
    std::filesystem::path installDir;
    std::filesystem::path communityDir; // empty: do not install the Community packages
    std::filesystem::path exeXmlPath;   // empty or !writeExeXml: do not touch exe.xml
    bool writeExeXml = true;
    std::filesystem::path shortcutPath; // empty: no shortcut (and none to the user manuals, which go in the same folder)
    bool writeRegistry = true;
    std::wstring version;
    std::filesystem::path selfExe;      // copied as <installDir>\uninstall.exe (empty: not copied)
};

struct UninstallOptions {
    std::filesystem::path installDir;
    std::filesystem::path exeXmlOverride;    // replaces the exe.xml recorded in install.ini
    std::filesystem::path communityOverride; // replaces the Community folder recorded in install.ini
    bool skipShortcut = false;
    bool skipRegistry = false;
    std::filesystem::path selfExe;           // running executable: if it is inside installDir it is deleted afterwards
};

struct OperationResult {
    bool ok = false;
    bool appRunning = false;           // virtualcrew.exe runs from the install folder: quit it and retry
    std::wstring error;                // when !ok
    std::vector<std::wstring> notes;   // what was done and what was skipped, for the finish page and the log
    std::vector<std::wstring> warnings;// non-fatal problems (exe.xml, shortcut, registry, files in use)
    std::filesystem::path exePath;     // installed virtualcrew.exe
};

using ProgressFn = std::function<void(int percent, const std::wstring& step)>;

OperationResult runInstall(const void* payload, size_t payloadSize, const InstallOptions& options, const ProgressFn& progress = {});
OperationResult runUninstall(const UninstallOptions& options, const ProgressFn& progress = {});

} // namespace vcsetup

#pragma once
// Thin wrappers over the Win32 API used by the engine and the UI: known folders, processes, shortcut, registry.
#include "core/UninstallEntry.h"

#include <filesystem>
#include <optional>
#include <string>

namespace vcsetup::platform {

enum class KnownFolder { LocalAppData, RoamingAppData, StartMenuPrograms, Temp };

std::filesystem::path knownFolder(KnownFolder folder);
std::filesystem::path currentExePath();

// True if a virtualcrew.exe process runs from `dir` (or a subfolder).
bool isVirtualCrewRunningFrom(const std::filesystem::path& dir);

// targetIcon: the icon of the target executable; false for a document (the icon of its file type)
bool createShortcut(const std::filesystem::path& link, const std::filesystem::path& target,
                    const std::filesystem::path& workingDir, const std::wstring& description, std::wstring* error,
                    bool targetIcon = true);

bool writeUninstallEntry(const UninstallEntry& entry, std::wstring* error);
bool deleteUninstallEntry();
std::optional<std::wstring> readInstallLocation();

// Deletes `exe` (the running uninstaller) and then `dirToRemove` if empty, from a detached helper process.
bool scheduleSelfDelete(const std::filesystem::path& exe, const std::filesystem::path& dirToRemove);

bool launchProgram(const std::filesystem::path& exe, const std::filesystem::path& workingDir);

} // namespace vcsetup::platform

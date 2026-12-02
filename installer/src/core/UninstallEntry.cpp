#include "core/UninstallEntry.h"

#include "core/Manifest.h"

namespace vcsetup {

UninstallEntry makeUninstallEntry(const std::wstring& version, const std::wstring& installDir, uint64_t installedBytes)
{
    std::wstring dir = installDir;
    while (dir.size() > 3 && (dir.back() == L'\\' || dir.back() == L'/')) {
        dir.pop_back();
    }
    const std::wstring sep = (!dir.empty() && dir.back() == L'\\') ? L"" : L"\\";
    const std::wstring uninstall = L"\"" + dir + sep + kUninstallExeName + L"\" /uninstall";
    UninstallEntry e;
    e.displayName = L"Virtual Crew";
    e.displayVersion = version;
    e.publisher = L"Virtual Crew";
    e.installLocation = dir;
    e.displayIcon = dir + sep + L"virtualcrew.exe,0";
    e.uninstallString = uninstall;
    e.quietUninstallString = uninstall + L" /S";
    const uint64_t kb = (installedBytes + 1023) / 1024;
    e.estimatedSizeKb = kb > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<uint32_t>(kb);
    return e;
}

} // namespace vcsetup

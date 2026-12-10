#include "engine/Engine.h"

#include "core/ExeXml.h"
#include "core/FileIo.h"
#include "core/Manifest.h"
#include "core/Text.h"
#include "core/UninstallEntry.h"
#include "core/ZipExtract.h"
#include "engine/Platform.h"

#include <algorithm>
#include <optional>
#include <set>
#include <system_error>

namespace fs = std::filesystem;

namespace vcsetup {

namespace {

constexpr const wchar_t* kAddonName = L"Virtual Crew";
constexpr const wchar_t* kAddonCommandLine = L"--minimized";

// Language code of a manual file name: "" for VirtualCrew-Manual.pdf (and _EN), "ES" for VirtualCrew-Manual_ES.pdf.
// nullopt when the name is not a manual file name.
std::optional<std::wstring> manualCode(const std::wstring& fileName)
{
    const std::wstring prefix = L"VirtualCrew-Manual";
    const std::wstring suffix = L".pdf";
    if (fileName.size() < prefix.size() + suffix.size()) {
        return std::nullopt;
    }
    auto lower = [](std::wstring t) {
        std::transform(t.begin(), t.end(), t.begin(), [](wchar_t c) { return (c >= L'A' && c <= L'Z') ? wchar_t(c + 32) : c; });
        return t;
    };
    if (lower(fileName.substr(0, prefix.size())) != lower(prefix) ||
        lower(fileName.substr(fileName.size() - suffix.size())) != suffix) {
        return std::nullopt;
    }
    const std::wstring middle = fileName.substr(prefix.size(), fileName.size() - prefix.size() - suffix.size());
    if (middle.empty()) {
        return std::wstring();
    }
    if (middle.size() < 2 || middle[0] != L'_') {
        return std::nullopt;
    }
    std::wstring code = middle.substr(1);
    for (wchar_t& c : code) {
        if (c >= L'a' && c <= L'z') {
            c = static_cast<wchar_t>(c - 32);
        } else if (!(c >= L'A' && c <= L'Z') && !(c >= L'0' && c <= L'9')) {
            return std::nullopt;
        }
    }
    return code == L"EN" ? std::wstring() : code;
}

std::wstring manualDescription(const std::wstring& fileName)
{
    const auto code = manualCode(fileName);
    if (!code || code->empty()) {
        return L"Virtual Crew user manual";
    }
    if (*code == L"ES") {
        return L"Manual de usuario de Virtual Crew";
    }
    return L"Virtual Crew user manual (" + *code + L")";
}

void report(const ProgressFn& progress, int percent, const std::wstring& step)
{
    if (progress) {
        progress(std::clamp(percent, 0, 100), step);
    }
}

fs::path absoluteNormal(const fs::path& p)
{
    std::error_code ec;
    fs::path a = fs::absolute(p, ec);
    return (ec ? p : a).lexically_normal();
}

std::wstring withoutTrailingSeparator(fs::path p)
{
    std::wstring s = p.wstring();
    while (s.size() > 3 && (s.back() == L'\\' || s.back() == L'/')) {
        s.pop_back();
    }
    return s;
}

bool isInside(const fs::path& file, const fs::path& dir)
{
    const fs::path parent = absoluteNormal(file).parent_path();
    return samePathText(withoutTrailingSeparator(parent), withoutTrailingSeparator(absoluteNormal(dir)));
}

std::wstring errorText(const std::error_code& ec)
{
    return utf8ToWide(ec.message());
}

// Folder names of Community must be plain names.
bool isPlainName(const std::wstring& name)
{
    return !name.empty() && name != L"." && name != L".." && name.find_first_of(L"\\/:*?\"<>|") == std::wstring::npos;
}

std::string backupSuffix() { return ".virtualcrew.bak"; }

struct ExeXmlOutcome {
    bool touched = false; // an entry of ours is in the file now
    bool created = false;
    fs::path backup;
};

// Removes our entry from exe.xml; deletes the file if we created it and nothing else is left.
void removeFromExeXml(const fs::path& exeXml, const std::wstring& expectedExe, bool createdByUs,
                      const fs::path& backup, OperationResult& result)
{
    std::error_code ec;
    if (!fs::exists(exeXml, ec)) {
        return;
    }
    const auto content = readFileBytes(exeXml);
    if (!content) {
        result.warnings.push_back(L"Cannot read " + exeXml.wstring());
        return;
    }
    const ExeXmlEdit edit = removeAddon(*content, kAddonName, expectedExe);
    if (edit.status == ExeXmlStatus::Error) {
        result.warnings.push_back(L"exe.xml not modified: " + utf8ToWide(edit.error));
        return;
    }
    if (edit.status != ExeXmlStatus::Removed) {
        return;
    }
    if (createdByUs && countAddons(edit.content) == 0) {
        fs::remove(exeXml, ec);
        if (!backup.empty()) {
            fs::remove(backup, ec);
        }
        result.notes.push_back(L"Removed " + exeXml.wstring() + L" (created by the installer)");
        return;
    }
    std::string err;
    if (!writeFileBytes(exeXml, edit.content, &err)) {
        result.warnings.push_back(L"Cannot update exe.xml: " + utf8ToWide(err));
        return;
    }
    result.notes.push_back(L"Removed the Virtual Crew entry from " + exeXml.wstring());
}

} // namespace

OperationResult runInstall(const void* payload, size_t payloadSize, const InstallOptions& options, const ProgressFn& progress)
{
    OperationResult result;
    auto fail = [&result](std::wstring message) {
        result.ok = false;
        result.error = std::move(message);
        return result;
    };

    if (options.installDir.empty()) {
        return fail(L"The install folder is empty.");
    }
    const fs::path installDir = absoluteNormal(options.installDir);
    if (!installDir.has_relative_path()) {
        return fail(L"Choose a folder, not a drive root, to install Virtual Crew.");
    }
    std::error_code ec;

    report(progress, 0, L"Checking the installation");
    if (platform::isVirtualCrewRunningFrom(installDir)) {
        result.appRunning = true;
        return fail(L"Virtual Crew is running. Quit it (tray icon, Quit) and try again.");
    }

    ZipArchive zip;
    {
        std::string err;
        if (!zip.open(payload, payloadSize, &err)) {
            return fail(L"Cannot read the installer payload: " + utf8ToWide(err));
        }
    }

    // classify the entries
    struct Item {
        const ZipEntry* entry;
        fs::path destination;
        std::wstring relative; // for the manifest (app files)
    };
    std::vector<Item> appItems;
    std::vector<Item> communityItems;
    std::set<std::wstring> communityFolders;
    bool toolbarSourceSkipped = false;
    uint64_t totalBytes = 0;
    const fs::path communityDir = options.communityDir.empty() ? fs::path() : absoluteNormal(options.communityDir);
    for (const auto& e : zip.entries()) {
        const std::string& n = e.name;
        if (n.rfind("toolbar-source/", 0) == 0) {
            toolbarSourceSkipped = true;
            continue;
        }
        if (e.isDirectory) {
            continue;
        }
        if (n.rfind("VirtualCrew/", 0) == 0) {
            const std::wstring rel = utf8ToWide(n.substr(12));
            appItems.push_back({&e, installDir / fs::path(rel), fs::path(rel).make_preferred().wstring()});
            totalBytes += e.size;
        } else if (n.rfind("Community/", 0) == 0) {
            const std::wstring rel = utf8ToWide(n.substr(10));
            const size_t slash = rel.find(L'/');
            if (slash == std::wstring::npos) {
                continue;
            }
            const std::wstring folder = rel.substr(0, slash);
            if (!isPlainName(folder)) {
                return fail(L"Unexpected folder in the payload: " + folder);
            }
            communityFolders.insert(folder);
            if (!communityDir.empty()) {
                communityItems.push_back({&e, communityDir / fs::path(rel), {}});
                totalBytes += e.size;
            }
        }
    }
    if (appItems.empty()) {
        return fail(L"The installer payload does not contain the application.");
    }

    // previous installation: remove its files (the app is not running), so that upgrades leave nothing stale
    InstallManifest previous;
    bool hasPrevious = false;
    if (const auto text = readFileBytes(installDir / kManifestFileName)) {
        if (const auto m = parseManifest(*text)) {
            previous = *m;
            hasPrevious = true;
        }
    }
    if (hasPrevious) {
        report(progress, 2, L"Removing the previous version");
        for (const auto& f : previous.files) {
            fs::remove(installDir / fs::path(f), ec);
        }
    }

    // application
    const fs::path exePath = installDir / L"virtualcrew.exe";
    uint64_t doneBytes = 0;
    auto extractAll = [&](const std::vector<Item>& items, const wchar_t* label, int from, int to) -> bool {
        for (const auto& item : items) {
            report(progress, from + static_cast<int>((to - from) * (totalBytes ? double(doneBytes) / double(totalBytes) : 1.0)),
                   std::wstring(label) + L" " + item.destination.filename().wstring());
            std::string err;
            if (!zip.extract(*item.entry, item.destination, &err)) {
                fail(L"Installation failed: " + utf8ToWide(err));
                return false;
            }
            doneBytes += item.entry->size;
        }
        return true;
    };
    if (!extractAll(appItems, L"Copying", 5, 80)) {
        return result;
    }
    result.notes.push_back((hasPrevious ? L"Replaced the previous version in " : L"Installed the application in ") +
                           installDir.wstring());

    // Community packages: replace the folders of the same name
    std::vector<std::wstring> installedFolders;
    if (!communityDir.empty() && !communityFolders.empty()) {
        for (const auto& folder : communityFolders) {
            report(progress, 5 + static_cast<int>(75 * (totalBytes ? double(doneBytes) / double(totalBytes) : 1.0)), L"Replacing " + folder);
            fs::remove_all(communityDir / folder, ec);
            if (ec) {
                return fail(L"Cannot replace " + (communityDir / folder).wstring() + L": " + errorText(ec));
            }
        }
        if (!extractAll(communityItems, L"Copying", 5, 80)) {
            return result;
        }
        for (const auto& folder : communityFolders) {
            installedFolders.push_back(folder);
            result.notes.push_back(L"Installed " + folder + L" in " + communityDir.wstring());
        }
    } else if (!communityFolders.empty()) {
        result.notes.push_back(L"MSFS Community folder not set: the Community packages were not installed.");
    }
    if (toolbarSourceSkipped && communityFolders.count(L"virtualcrew-toolbar") == 0) {
        result.notes.push_back(L"This installer has no built toolbar package (only its sources), so the toolbar panel was "
                               L"not installed. See INSTALL.txt in the zip to build it.");
    }

    // uninstaller
    report(progress, 85, L"Writing the uninstaller");
    if (!options.selfExe.empty()) {
        const fs::path target = installDir / kUninstallExeName;
        if (absoluteNormal(options.selfExe) != absoluteNormal(target)) {
            fs::copy_file(options.selfExe, target, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                result.warnings.push_back(L"Cannot create uninstall.exe: " + errorText(ec));
            }
        }
    }

    InstallManifest manifest;
    manifest.version = options.version;
    manifest.installDir = installDir.wstring();
    manifest.exePath = exePath.wstring();
    manifest.communityDir = installedFolders.empty() ? L"" : communityDir.wstring();
    manifest.communityFolders = installedFolders;
    for (const auto& item : appItems) {
        manifest.files.push_back(item.relative);
    }

    // exe.xml
    report(progress, 88, L"Registering with the simulator");
    const fs::path exeXml = options.exeXmlPath.empty() ? fs::path() : absoluteNormal(options.exeXmlPath);
    // an entry written by a previous installation in another exe.xml, or that the user now turns off
    if (hasPrevious && !previous.exeXmlPath.empty() && (!options.writeExeXml || !samePathText(previous.exeXmlPath, exeXml.wstring()))) {
        removeFromExeXml(previous.exeXmlPath, {}, previous.exeXmlCreated, previous.exeXmlBackup, result);
    }
    if (options.writeExeXml && !exeXml.empty()) {
        AddonSpec spec{kAddonName, exePath.wstring(), kAddonCommandLine};
        const auto existing = readFileBytes(exeXml);
        const bool existed = existing.has_value();
        ExeXmlEdit edit = mergeAddon(existing ? *existing : std::string(), spec);
        if (edit.status == ExeXmlStatus::Error) {
            result.warnings.push_back(L"exe.xml not modified: " + utf8ToWide(edit.error));
        } else {
            fs::path backup = exeXml;
            backup += utf8ToWide(backupSuffix());
            bool ok = true;
            std::string err;
            if (edit.status != ExeXmlStatus::Unchanged) {
                if (existed && !fs::exists(backup, ec)) {
                    fs::copy_file(exeXml, backup, ec);
                    if (ec) {
                        ok = false;
                        err = "cannot create the backup " + wideToUtf8(backup.wstring());
                    }
                }
                ok = ok && writeFileBytes(exeXml, edit.content, &err);
            }
            if (ok) {
                manifest.exeXmlPath = exeXml.wstring();
                manifest.exeXmlCreated = edit.status == ExeXmlStatus::Created ||
                                         (hasPrevious && previous.exeXmlCreated && samePathText(previous.exeXmlPath, exeXml.wstring()));
                if (fs::exists(backup, ec)) {
                    manifest.exeXmlBackup = backup.wstring();
                }
                result.notes.push_back(L"Virtual Crew will start with the simulator (" + exeXml.wstring() + L").");
            } else {
                result.warnings.push_back(L"Cannot update exe.xml: " + utf8ToWide(err));
            }
        }
    } else if (!options.writeExeXml) {
        result.notes.push_back(L"exe.xml not modified: Virtual Crew will not start with the simulator.");
    } else {
        result.notes.push_back(L"exe.xml not found: Virtual Crew will not start with the simulator.");
    }

    // shortcut
    if (!options.shortcutPath.empty()) {
        report(progress, 92, L"Creating the shortcut");
        std::wstring err;
        if (platform::createShortcut(options.shortcutPath, exePath, installDir, L"Virtual Crew", &err)) {
            manifest.shortcutPath = options.shortcutPath.wstring();
            result.notes.push_back(L"Start menu shortcut created.");
        } else {
            result.warnings.push_back(err);
        }
    }
    if (hasPrevious && manifest.shortcutPath.empty() && !previous.shortcutPath.empty()) {
        fs::remove(previous.shortcutPath, ec);
    }
    // shortcuts to the user manuals: the previous ones go, the current ones are created next to the application shortcut
    if (hasPrevious) {
        for (const auto& link : previous.manualShortcutPaths) {
            fs::remove(link, ec);
        }
    }
    if (!manifest.shortcutPath.empty()) {
        const fs::path linkDir = fs::path(manifest.shortcutPath).parent_path();
        for (const auto& manual : installedManuals(installDir)) {
            const fs::path link = linkDir / manualShortcutName(manual.filename().wstring());
            std::wstring err;
            if (platform::createShortcut(link, manual, installDir, manualDescription(manual.filename().wstring()), &err, false)) {
                manifest.manualShortcutPaths.push_back(link.wstring());
            } else {
                result.warnings.push_back(err);
            }
        }
        if (!manifest.manualShortcutPaths.empty()) {
            result.notes.push_back(L"Start menu shortcuts to the user manual created.");
        }
    }

    // registry
    if (options.writeRegistry) {
        report(progress, 95, L"Registering the uninstaller");
        std::wstring err;
        if (platform::writeUninstallEntry(makeUninstallEntry(options.version, installDir.wstring(), totalBytes), &err)) {
            manifest.registry = true;
        } else {
            result.warnings.push_back(err);
        }
    }

    report(progress, 98, L"Finishing");
    std::string err;
    if (!writeFileBytes(installDir / kManifestFileName, serializeManifest(manifest), &err)) {
        return fail(L"Cannot write install.ini: " + utf8ToWide(err));
    }
    report(progress, 100, L"Done");
    result.ok = true;
    result.exePath = exePath;
    return result;
}

OperationResult runUninstall(const UninstallOptions& options, const ProgressFn& progress)
{
    OperationResult result;
    auto fail = [&result](std::wstring message) {
        result.ok = false;
        result.error = std::move(message);
        return result;
    };
    if (options.installDir.empty()) {
        return fail(L"The install folder is unknown.");
    }
    const fs::path installDir = absoluteNormal(options.installDir);
    std::error_code ec;

    report(progress, 0, L"Reading the installation");
    const auto text = readFileBytes(installDir / kManifestFileName);
    const auto manifest = text ? parseManifest(*text) : std::nullopt;
    if (!manifest) {
        return fail(L"Virtual Crew is not installed in " + installDir.wstring() + L" (install.ini not found).");
    }
    if (platform::isVirtualCrewRunningFrom(installDir)) {
        result.appRunning = true;
        return fail(L"Virtual Crew is running. Quit it (tray icon, Quit) and try again.");
    }

    // exe.xml
    report(progress, 10, L"Updating exe.xml");
    const fs::path exeXml = !options.exeXmlOverride.empty() ? absoluteNormal(options.exeXmlOverride)
                                                            : fs::path(manifest->exeXmlPath);
    if (!exeXml.empty()) {
        removeFromExeXml(exeXml, manifest->exePath, manifest->exeXmlCreated, manifest->exeXmlBackup, result);
    }

    // Community packages
    report(progress, 25, L"Removing the Community packages");
    const fs::path communityDir = !options.communityOverride.empty() ? absoluteNormal(options.communityOverride)
                                                                     : fs::path(manifest->communityDir);
    if (!communityDir.empty()) {
        for (const auto& folder : manifest->communityFolders) {
            if (!isPlainName(folder)) {
                continue;
            }
            const fs::path target = communityDir / folder;
            if (fs::exists(target, ec)) {
                fs::remove_all(target, ec);
                if (ec) {
                    result.warnings.push_back(L"Cannot remove " + target.wstring() + L": " + errorText(ec));
                } else {
                    result.notes.push_back(L"Removed " + target.wstring());
                }
            }
        }
    }

    // files
    report(progress, 40, L"Removing the files");
    std::set<fs::path> dirs;
    size_t index = 0;
    for (const auto& rel : manifest->files) {
        const fs::path file = installDir / fs::path(rel);
        // never leave the install folder, whatever install.ini says
        if (rel.find(L"..") != std::wstring::npos) {
            continue;
        }
        fs::remove(file, ec);
        if (ec) {
            result.warnings.push_back(L"Cannot remove " + file.wstring() + L": " + errorText(ec));
        }
        for (fs::path d = file.parent_path(); d != installDir && d.has_relative_path() && d.wstring().size() > installDir.wstring().size();
             d = d.parent_path()) {
            dirs.insert(d);
        }
        if (++index % 20 == 0) {
            report(progress, 40 + static_cast<int>(40.0 * double(index) / double(manifest->files.size())), L"Removing the files");
        }
    }
    // deepest folders first; only empty folders go
    std::vector<fs::path> ordered(dirs.begin(), dirs.end());
    std::sort(ordered.begin(), ordered.end(), [](const fs::path& a, const fs::path& b) { return a.wstring().size() > b.wstring().size(); });
    for (const auto& d : ordered) {
        fs::remove(d, ec);
    }

    // shortcut, registry
    report(progress, 85, L"Removing the shortcut and the registry entry");
    if (!options.skipShortcut && !manifest->shortcutPath.empty()) {
        fs::remove(manifest->shortcutPath, ec);
    }
    if (!options.skipShortcut) {
        for (const auto& link : manifest->manualShortcutPaths) {
            fs::remove(link, ec);
        }
    }
    if (!options.skipRegistry && manifest->registry) {
        if (!platform::deleteUninstallEntry()) {
            result.warnings.push_back(L"Cannot remove the uninstall registry entry.");
        }
    }

    // install.ini, uninstall.exe and the folder
    report(progress, 95, L"Cleaning up");
    const fs::path uninstallExe = installDir / kUninstallExeName;
    const bool selfInside = !options.selfExe.empty() && isInside(options.selfExe, installDir);
    fs::remove(installDir / kManifestFileName, ec);
    if (selfInside) {
        platform::scheduleSelfDelete(absoluteNormal(options.selfExe), installDir);
        result.notes.push_back(L"The uninstaller deletes itself when it exits.");
    } else {
        fs::remove(uninstallExe, ec);
        fs::remove(installDir, ec); // only if empty
    }
    report(progress, 100, L"Done");
    result.ok = true;
    return result;
}

std::wstring manualShortcutName(const std::wstring& fileName)
{
    const auto code = manualCode(fileName);
    if (!code) {
        return {};
    }
    if (code->empty()) {
        return L"Virtual Crew User Manual.lnk";
    }
    if (*code == L"ES") {
        return L"Virtual Crew - Manual de usuario.lnk";
    }
    return L"Virtual Crew User Manual (" + *code + L").lnk";
}

std::vector<fs::path> installedManuals(const fs::path& dir)
{
    std::vector<fs::path> found;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code fileEc;
        if (it->is_regular_file(fileEc) && manualCode(it->path().filename().wstring())) {
            found.push_back(it->path());
        }
    }
    std::sort(found.begin(), found.end(), [](const fs::path& a, const fs::path& b) {
        const bool ea = manualCode(a.filename().wstring())->empty();
        const bool eb = manualCode(b.filename().wstring())->empty();
        return ea != eb ? ea : a.filename().wstring() < b.filename().wstring();
    });
    return found;
}

} // namespace vcsetup

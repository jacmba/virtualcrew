#include "core/Manifest.h"

#include "core/Text.h"

namespace vcsetup {

std::string serializeManifest(const InstallManifest& m)
{
    std::string out = "[VirtualCrew]\r\n";
    auto put = [&out](const char* key, const std::wstring& value) {
        out += key;
        out += '=';
        out += wideToUtf8(value);
        out += "\r\n";
    };
    put("version", m.version);
    put("installDir", m.installDir);
    put("exe", m.exePath);
    put("exeXml", m.exeXmlPath);
    put("exeXmlBackup", m.exeXmlBackup);
    put("exeXmlCreated", m.exeXmlCreated ? L"1" : L"0");
    put("communityDir", m.communityDir);
    for (const auto& f : m.communityFolders) {
        put("communityFolder", f);
    }
    put("shortcut", m.shortcutPath);
    for (const auto& f : m.manualShortcutPaths) {
        put("manualShortcut", f);
    }
    put("registry", m.registry ? L"1" : L"0");
    for (const auto& f : m.files) {
        put("file", f);
    }
    return out;
}

std::optional<InstallManifest> parseManifest(std::string_view text)
{
    if (text.size() >= 3 && text.substr(0, 3) == "\xEF\xBB\xBF") {
        text.remove_prefix(3);
    }
    InstallManifest m;
    bool header = false;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string_view::npos) {
            eol = text.size();
        }
        std::string line(text.substr(pos, eol - pos));
        pos = eol + 1;
        while (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == ';') {
            continue;
        }
        if (line == "[VirtualCrew]") {
            header = true;
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, eq);
        const std::wstring value = utf8ToWide(line.substr(eq + 1));
        if (key == "version") {
            m.version = value;
        } else if (key == "installDir") {
            m.installDir = value;
        } else if (key == "exe") {
            m.exePath = value;
        } else if (key == "exeXml") {
            m.exeXmlPath = value;
        } else if (key == "exeXmlBackup") {
            m.exeXmlBackup = value;
        } else if (key == "exeXmlCreated") {
            m.exeXmlCreated = value == L"1";
        } else if (key == "communityDir") {
            m.communityDir = value;
        } else if (key == "communityFolder") {
            m.communityFolders.push_back(value);
        } else if (key == "shortcut") {
            m.shortcutPath = value;
        } else if (key == "manualShortcut") {
            // repeated; manifests of 0.5/0.6 have a single key (possibly empty)
            if (!value.empty()) {
                m.manualShortcutPaths.push_back(value);
            }
        } else if (key == "registry") {
            m.registry = value == L"1";
        } else if (key == "file") {
            m.files.push_back(value);
        }
    }
    if (!header || m.installDir.empty()) {
        return std::nullopt;
    }
    return m;
}

} // namespace vcsetup

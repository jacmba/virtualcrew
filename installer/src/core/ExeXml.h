#pragma once
// Merge and removal of a <Launch.Addon> entry in the exe.xml of MSFS. String based: everything outside the
// entry stays byte-identical (other add-ons, comments, line endings, encoding).
#include <string>

namespace vcsetup {

struct AddonSpec {
    std::wstring name;        // <Name>
    std::wstring path;        // <Path>
    std::wstring commandLine; // <CommandLine>, omitted if empty
};

enum class ExeXmlStatus {
    Unchanged, // nothing to do (remove: no entry of ours; merge: identical entry already there)
    Inserted,
    Replaced,
    Removed,
    Created,
    Error,
};

struct ExeXmlEdit {
    ExeXmlStatus status = ExeXmlStatus::Unchanged;
    std::string content; // new file content (bytes, same encoding as the input)
    std::string error;
};

enum class XmlEncoding { Windows1252, Utf8, Utf16Unsupported };

// BOM, then the encoding="..." of the XML declaration; UTF-8 when there is none.
XmlEncoding detectEncoding(const std::string& content);

// Adds the entry before </SimBase.Document>, or replaces the entries with the same <Name>.
// Empty content creates a new file (Windows-1252, CRLF).
ExeXmlEdit mergeAddon(const std::string& content, const AddonSpec& spec);

// Removes the entries named `name`. If expectedPath is not empty, only the entries whose <Path> equals it.
ExeXmlEdit removeAddon(const std::string& content, const std::wstring& name, const std::wstring& expectedPath = {});

// Content of a new exe.xml with the entry.
std::string createExeXml(const AddonSpec& spec);

// Number of <Launch.Addon> entries (outside comments).
int countAddons(const std::string& content);

} // namespace vcsetup

#include "core/ExeXml.h"

#include "core/Text.h"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace vcsetup {

namespace {

using Range = std::pair<size_t, size_t>;

// Comments, CDATA sections and processing instructions: tags inside them do not count.
std::vector<Range> inactiveRanges(const std::string& s)
{
    std::vector<Range> ranges;
    size_t pos = 0;
    while (pos < s.size()) {
        const size_t lt = s.find('<', pos);
        if (lt == std::string::npos) {
            break;
        }
        const char* terminator = nullptr;
        size_t skip = 0;
        if (s.compare(lt, 4, "<!--") == 0) {
            terminator = "-->";
            skip = 4;
        } else if (s.compare(lt, 9, "<![CDATA[") == 0) {
            terminator = "]]>";
            skip = 9;
        } else if (s.compare(lt, 2, "<?") == 0) {
            terminator = "?>";
            skip = 2;
        }
        if (!terminator) {
            pos = lt + 1;
            continue;
        }
        size_t end = s.find(terminator, lt + skip);
        end = end == std::string::npos ? s.size() : end + std::string(terminator).size();
        ranges.emplace_back(lt, end);
        pos = end;
    }
    return ranges;
}

class Doc {
public:
    explicit Doc(const std::string& text) : s(text), inactive(inactiveRanges(text)) {}

    bool active(size_t pos) const
    {
        for (const auto& r : inactive) {
            if (pos >= r.first && pos < r.second) {
                return false;
            }
            if (r.first > pos) {
                break;
            }
        }
        return true;
    }

    // Next occurrence of `needle` outside comments whose following char is a delimiter (space, '>' or '/').
    size_t findTag(const std::string& needle, size_t from, size_t limit = std::string::npos) const
    {
        size_t pos = from;
        while ((pos = s.find(needle, pos)) != std::string::npos && pos < limit) {
            const size_t after = pos + needle.size();
            const char c = after < s.size() ? s[after] : '\0';
            const bool delimited = c == '>' || c == '/' || c == ' ' || c == '\t' || c == '\r' || c == '\n';
            if (delimited && active(pos)) {
                return pos;
            }
            ++pos;
        }
        return std::string::npos;
    }

    const std::string& s;
    std::vector<Range> inactive;
};

struct Block {
    size_t begin = 0;
    size_t end = 0; // one past '>'
    std::string name;
    std::string path;
};

size_t tagEnd(const std::string& s, size_t open)
{
    // end of a start tag: the first '>' outside quotes
    char quote = 0;
    for (size_t i = open; i < s.size(); ++i) {
        const char c = s[i];
        if (quote) {
            if (c == quote) {
                quote = 0;
            }
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '>') {
            return i;
        }
    }
    return std::string::npos;
}

std::string childText(const Doc& doc, const Block& b, const std::string& tag)
{
    const std::string open = "<" + tag;
    const size_t o = doc.findTag(open, b.begin, b.end);
    if (o == std::string::npos) {
        return {};
    }
    const size_t gt = tagEnd(doc.s, o);
    if (gt == std::string::npos || doc.s[gt - 1] == '/') {
        return {};
    }
    const size_t close = doc.s.find("</" + tag, gt);
    if (close == std::string::npos || close > b.end) {
        return {};
    }
    return doc.s.substr(gt + 1, close - gt - 1);
}

std::vector<Block> findAddons(const Doc& doc)
{
    std::vector<Block> blocks;
    size_t pos = 0;
    while (true) {
        const size_t open = doc.findTag("<Launch.Addon", pos);
        if (open == std::string::npos) {
            break;
        }
        const size_t gt = tagEnd(doc.s, open);
        if (gt == std::string::npos) {
            break;
        }
        Block b;
        b.begin = open;
        if (doc.s[gt - 1] == '/') {
            b.end = gt + 1; // self-closing
        } else {
            const size_t close = doc.findTag("</Launch.Addon", gt);
            if (close == std::string::npos) {
                break;
            }
            const size_t cgt = doc.s.find('>', close);
            if (cgt == std::string::npos) {
                break;
            }
            b.end = cgt + 1;
        }
        b.name = trim(childText(doc, b, "Name"));
        b.path = trim(childText(doc, b, "Path"));
        blocks.push_back(b);
        pos = b.end;
    }
    return blocks;
}

// ---- encoding ----

constexpr char16_t kCp1252High[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                       0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
                                       0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                       0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

int cp1252Byte(char32_t cp)
{
    if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF)) {
        return static_cast<int>(cp);
    }
    for (int i = 0; i < 32; ++i) {
        if (kCp1252High[i] != 0 && kCp1252High[i] == cp) {
            return 0x80 + i;
        }
    }
    return -1;
}

char32_t cp1252Char(unsigned char b)
{
    if (b >= 0x80 && b < 0xA0) {
        const char16_t c = kCp1252High[b - 0x80];
        return c ? c : 0xFFFD;
    }
    return b;
}

void appendUtf8(std::string& out, char32_t cp)
{
    out += wideToUtf8(cp >= 0x10000 ? std::wstring{static_cast<wchar_t>(0xD800 + ((cp - 0x10000) >> 10)),
                                                    static_cast<wchar_t>(0xDC00 + ((cp - 0x10000) & 0x3FF))}
                                    : std::wstring(1, static_cast<wchar_t>(cp)));
}

// Text -> bytes of the file for an XML text node: escapes & < >, characters outside the encoding as &#N;
std::string encodeForFile(const std::wstring& text, XmlEncoding enc)
{
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        char32_t cp = text[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < text.size() && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (static_cast<char32_t>(text[i + 1]) - 0xDC00);
            ++i;
        }
        if (cp == '&') {
            out += "&amp;";
        } else if (cp == '<') {
            out += "&lt;";
        } else if (cp == '>') {
            out += "&gt;";
        } else if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (enc == XmlEncoding::Utf8) {
            appendUtf8(out, cp);
        } else if (const int b = cp1252Byte(cp); b >= 0) {
            out.push_back(static_cast<char>(b));
        } else {
            out += "&#" + std::to_string(static_cast<unsigned>(cp)) + ";";
        }
    }
    return out;
}

// bytes of an XML text node -> text (entities and character references decoded)
std::wstring decodeFromFile(const std::string& bytes, XmlEncoding enc)
{
    std::wstring out;
    auto push = [&out](char32_t cp) {
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
        } else {
            out.push_back(static_cast<wchar_t>(cp));
        }
    };
    std::string pending; // bytes of a UTF-8 run
    auto flush = [&] {
        out += utf8ToWide(pending);
        pending.clear();
    };
    for (size_t i = 0; i < bytes.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(bytes[i]);
        if (c == '&') {
            const size_t semi = bytes.find(';', i);
            if (semi != std::string::npos && semi - i <= 10) {
                const std::string ent = bytes.substr(i + 1, semi - i - 1);
                char32_t cp = 0;
                bool ok = true;
                if (ent == "amp") {
                    cp = '&';
                } else if (ent == "lt") {
                    cp = '<';
                } else if (ent == "gt") {
                    cp = '>';
                } else if (ent == "quot") {
                    cp = '"';
                } else if (ent == "apos") {
                    cp = '\'';
                } else if (ent.size() > 1 && ent[0] == '#') {
                    const bool hex = ent[1] == 'x' || ent[1] == 'X';
                    const std::string digits = ent.substr(hex ? 2 : 1);
                    ok = !digits.empty();
                    for (char d : digits) {
                        int v = -1;
                        if (d >= '0' && d <= '9') {
                            v = d - '0';
                        } else if (hex && d >= 'a' && d <= 'f') {
                            v = d - 'a' + 10;
                        } else if (hex && d >= 'A' && d <= 'F') {
                            v = d - 'A' + 10;
                        }
                        if (v < 0) {
                            ok = false;
                            break;
                        }
                        cp = cp * (hex ? 16 : 10) + static_cast<char32_t>(v);
                    }
                } else {
                    ok = false;
                }
                if (ok) {
                    flush();
                    push(cp);
                    i = semi;
                    continue;
                }
            }
        }
        if (enc == XmlEncoding::Utf8) {
            pending.push_back(static_cast<char>(c));
        } else {
            push(cp1252Char(c));
        }
    }
    flush();
    return out;
}

// ---- layout ----

std::string detectEol(const std::string& s)
{
    const size_t crlf = s.find("\r\n");
    if (crlf != std::string::npos) {
        return "\r\n";
    }
    return s.find('\n') != std::string::npos ? "\n" : "\r\n";
}

size_t lineStart(const std::string& s, size_t pos)
{
    const size_t nl = pos == 0 ? std::string::npos : s.rfind('\n', pos - 1);
    return nl == std::string::npos ? 0 : nl + 1;
}

bool onlyBlank(const std::string& s, size_t b, size_t e)
{
    for (size_t i = b; i < e; ++i) {
        if (s[i] != ' ' && s[i] != '\t') {
            return false;
        }
    }
    return true;
}

// Extra indentation of the children of an existing entry, to imitate it.
std::string detectStep(const Doc& doc, const Block& b, const std::string& indent)
{
    const size_t n = doc.findTag("<Name", b.begin, b.end);
    if (n != std::string::npos) {
        const size_t ls = lineStart(doc.s, n);
        if (onlyBlank(doc.s, ls, n)) {
            const std::string lead = doc.s.substr(ls, n - ls);
            if (lead.size() > indent.size() && lead.compare(0, indent.size(), indent) == 0) {
                return lead.substr(indent.size());
            }
        }
    }
    return "  ";
}

// The lines of the entry; the first one has no indentation (it goes where the entry starts).
std::string renderBlock(const AddonSpec& spec, XmlEncoding enc, const std::string& indent, const std::string& eol,
                        const std::string& step = "  ")
{
    const std::string child = indent + step;
    std::string out = "<Launch.Addon>" + eol;
    out += child + "<Name>" + encodeForFile(spec.name, enc) + "</Name>" + eol;
    out += child + "<Disabled>False</Disabled>" + eol;
    out += child + "<Path>" + encodeForFile(spec.path, enc) + "</Path>" + eol;
    if (!spec.commandLine.empty()) {
        out += child + "<CommandLine>" + encodeForFile(spec.commandLine, enc) + "</CommandLine>" + eol;
    }
    out += indent + "</Launch.Addon>";
    return out;
}

bool isBlank(const std::string& s)
{
    return trim(s).empty();
}

} // namespace

XmlEncoding detectEncoding(const std::string& content)
{
    if (content.size() >= 3 && content.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        return XmlEncoding::Utf8;
    }
    if (content.size() >= 2 && ((content[0] == '\xFF' && content[1] == '\xFE') || (content[0] == '\xFE' && content[1] == '\xFF'))) {
        return XmlEncoding::Utf16Unsupported;
    }
    if (content.size() >= 4 && content[0] == '\0' && content[2] == '\0') {
        return XmlEncoding::Utf16Unsupported;
    }
    const size_t decl = content.find("<?xml");
    if (decl != std::string::npos) {
        const size_t endDecl = content.find("?>", decl);
        const std::string d = content.substr(decl, endDecl == std::string::npos ? 200 : endDecl - decl);
        const size_t e = d.find("encoding");
        if (e != std::string::npos) {
            const size_t q1 = d.find_first_of("\"'", e);
            const size_t q2 = q1 == std::string::npos ? q1 : d.find(d[q1], q1 + 1);
            if (q2 != std::string::npos) {
                const std::string name = d.substr(q1 + 1, q2 - q1 - 1);
                if (iequalsAscii(name, "utf-8") || iequalsAscii(name, "utf8")) {
                    return XmlEncoding::Utf8;
                }
                if (iequalsAscii(name, "utf-16") || iequalsAscii(name, "utf-16le") || iequalsAscii(name, "utf-16be")) {
                    return XmlEncoding::Utf16Unsupported;
                }
                return XmlEncoding::Windows1252;
            }
        }
    }
    return XmlEncoding::Utf8;
}

std::string createExeXml(const AddonSpec& spec)
{
    const std::string eol = "\r\n";
    std::string out = "<?xml version=\"1.0\" encoding=\"Windows-1252\"?>" + eol;
    out += "<SimBase.Document Type=\"Launch\" version=\"1,0\">" + eol;
    out += "  <Descr>Launch</Descr>" + eol;
    out += "  <Filename>EXE.xml</Filename>" + eol;
    out += "  <Disabled>False</Disabled>" + eol;
    out += "  <Launch.ManualLoad>False</Launch.ManualLoad>" + eol;
    out += "  " + renderBlock(spec, XmlEncoding::Windows1252, "  ", eol) + eol;
    out += "</SimBase.Document>" + eol;
    return out;
}

int countAddons(const std::string& content)
{
    const Doc doc(content);
    return static_cast<int>(findAddons(doc).size());
}

ExeXmlEdit mergeAddon(const std::string& content, const AddonSpec& spec)
{
    ExeXmlEdit result;
    if (isBlank(content)) {
        result.status = ExeXmlStatus::Created;
        result.content = createExeXml(spec);
        return result;
    }
    const XmlEncoding enc = detectEncoding(content);
    if (enc == XmlEncoding::Utf16Unsupported) {
        result.status = ExeXmlStatus::Error;
        result.error = "exe.xml is encoded in UTF-16, which is not supported";
        return result;
    }
    const Doc doc(content);
    const std::string eol = detectEol(content);
    const std::string specName = trim(encodeForFile(spec.name, enc));
    const std::vector<Block> blocks = findAddons(doc);

    std::vector<Block> ours;
    for (const auto& b : blocks) {
        if (iequalsAscii(b.name, specName)) {
            ours.push_back(b);
        }
    }

    std::string out = content;
    if (!ours.empty()) {
        // The first entry is replaced in place, the duplicates (ours) are removed. From the end so that the
        // positions stay valid.
        for (size_t k = ours.size(); k-- > 1;) {
            size_t b = ours[k].begin;
            size_t e = ours[k].end;
            const size_t ls = lineStart(out, b);
            if (onlyBlank(out, ls, b)) {
                size_t after = e;
                while (after < out.size() && (out[after] == ' ' || out[after] == '\t')) {
                    ++after;
                }
                if (out.compare(after, 2, "\r\n") == 0) {
                    e = after + 2;
                    b = ls;
                } else if (after < out.size() && out[after] == '\n') {
                    e = after + 1;
                    b = ls;
                }
            }
            out.erase(b, e - b);
        }
        const Block& first = ours[0];
        const size_t ls = lineStart(content, first.begin);
        const std::string indent = onlyBlank(content, ls, first.begin) ? content.substr(ls, first.begin - ls) : std::string("  ");
        const std::string block = renderBlock(spec, enc, indent, eol, detectStep(doc, first, indent));
        out.replace(first.begin, first.end - first.begin, block);
        result.status = out == content ? ExeXmlStatus::Unchanged : ExeXmlStatus::Replaced;
        result.content = out;
        return result;
    }

    // not there: insert before the last </SimBase.Document>
    size_t close = std::string::npos;
    for (size_t pos = 0;;) {
        const size_t p = doc.findTag("</SimBase.Document", pos);
        if (p == std::string::npos) {
            break;
        }
        close = p;
        pos = p + 1;
    }
    if (close == std::string::npos) {
        result.status = ExeXmlStatus::Error;
        result.error = "exe.xml has no </SimBase.Document> element";
        return result;
    }
    std::string indent = "  ";
    std::string step = "  ";
    if (!blocks.empty()) {
        const size_t ls = lineStart(content, blocks.back().begin);
        if (onlyBlank(content, ls, blocks.back().begin)) {
            indent = content.substr(ls, blocks.back().begin - ls);
            step = detectStep(doc, blocks.back(), indent);
        }
    }
    const size_t ls = lineStart(content, close);
    if (onlyBlank(content, ls, close)) {
        out.insert(ls, indent + renderBlock(spec, enc, indent, eol, step) + eol);
    } else {
        out.insert(close, eol + indent + renderBlock(spec, enc, indent, eol, step) + eol);
    }
    result.status = ExeXmlStatus::Inserted;
    result.content = out;
    return result;
}

ExeXmlEdit removeAddon(const std::string& content, const std::wstring& name, const std::wstring& expectedPath)
{
    ExeXmlEdit result;
    result.content = content;
    const XmlEncoding enc = detectEncoding(content);
    if (enc == XmlEncoding::Utf16Unsupported) {
        result.status = ExeXmlStatus::Error;
        result.error = "exe.xml is encoded in UTF-16, which is not supported";
        return result;
    }
    const Doc doc(content);
    const std::string specName = trim(encodeForFile(name, enc));
    std::vector<Block> ours;
    for (const auto& b : findAddons(doc)) {
        if (!iequalsAscii(b.name, specName)) {
            continue;
        }
        if (!expectedPath.empty() && !samePathText(decodeFromFile(b.path, enc), expectedPath)) {
            continue;
        }
        ours.push_back(b);
    }
    if (ours.empty()) {
        return result;
    }
    std::string out = content;
    for (size_t k = ours.size(); k-- > 0;) {
        size_t b = ours[k].begin;
        size_t e = ours[k].end;
        const size_t ls = lineStart(out, b);
        if (onlyBlank(out, ls, b)) {
            size_t after = e;
            while (after < out.size() && (out[after] == ' ' || out[after] == '\t')) {
                ++after;
            }
            if (out.compare(after, 2, "\r\n") == 0) {
                e = after + 2;
                b = ls;
            } else if (after < out.size() && out[after] == '\n') {
                e = after + 1;
                b = ls;
            } else if (after >= out.size()) {
                e = after;
                b = ls;
            }
        }
        out.erase(b, e - b);
    }
    result.status = ExeXmlStatus::Removed;
    result.content = out;
    return result;
}

} // namespace vcsetup

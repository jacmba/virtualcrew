#include "core/ExeXml.h"

#include <gtest/gtest.h>

using namespace vcsetup;

namespace {

const AddonSpec kSpec{L"Virtual Crew", L"C:\\Users\\me\\AppData\\Local\\Programs\\VirtualCrew\\virtualcrew.exe", L"--minimized"};

// exe.xml of another add-on, CRLF, Windows-1252, 4-space indentation
const std::string kOther =
    "<?xml version=\"1.0\" encoding=\"Windows-1252\"?>\r\n"
    "<SimBase.Document Type=\"Launch\" version=\"1,0\">\r\n"
    "    <Descr>Launch</Descr>\r\n"
    "    <Filename>EXE.xml</Filename>\r\n"
    "    <Disabled>False</Disabled>\r\n"
    "    <Launch.ManualLoad>False</Launch.ManualLoad>\r\n"
    "    <!-- <Launch.Addon><Name>Virtual Crew</Name><Path>C:\\commented.exe</Path></Launch.Addon> -->\r\n"
    "    <Launch.Addon>\r\n"
    "        <Name>Other Tool</Name>\r\n"
    "        <Disabled>False</Disabled>\r\n"
    "        <Path>C:\\Tools\\other.exe</Path>\r\n"
    "    </Launch.Addon>\r\n"
    "</SimBase.Document>\r\n";

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

} // namespace

TEST(ExeXml, CreatesANewFile)
{
    const ExeXmlEdit e = mergeAddon("", kSpec);
    EXPECT_EQ(e.status, ExeXmlStatus::Created);
    EXPECT_TRUE(contains(e.content, "encoding=\"Windows-1252\""));
    EXPECT_TRUE(contains(e.content, "<Name>Virtual Crew</Name>"));
    EXPECT_TRUE(contains(e.content, "<Path>C:\\Users\\me\\AppData\\Local\\Programs\\VirtualCrew\\virtualcrew.exe</Path>"));
    EXPECT_TRUE(contains(e.content, "<CommandLine>--minimized</CommandLine>"));
    EXPECT_EQ(countAddons(e.content), 1);
    EXPECT_EQ(e.content, createExeXml(kSpec));
}

TEST(ExeXml, InsertKeepsEverythingElseByteIdentical)
{
    const ExeXmlEdit e = mergeAddon(kOther, kSpec);
    ASSERT_EQ(e.status, ExeXmlStatus::Inserted);
    const size_t close = kOther.rfind("</SimBase.Document>");
    EXPECT_EQ(e.content.substr(0, close), kOther.substr(0, close));
    EXPECT_EQ(e.content.substr(e.content.size() - (kOther.size() - close)), kOther.substr(close));
    EXPECT_TRUE(contains(e.content, "    <Launch.Addon>\r\n        <Name>Virtual Crew</Name>\r\n"));
    EXPECT_EQ(countAddons(e.content), 2);
}

TEST(ExeXml, InsertIsIdempotent)
{
    const ExeXmlEdit first = mergeAddon(kOther, kSpec);
    const ExeXmlEdit second = mergeAddon(first.content, kSpec);
    EXPECT_EQ(second.status, ExeXmlStatus::Unchanged);
    EXPECT_EQ(second.content, first.content);
}

TEST(ExeXml, ReplacesTheEntryWithTheSameName)
{
    std::string content = mergeAddon(kOther, AddonSpec{L"Virtual Crew", L"C:\\old\\virtualcrew.exe", L""}).content;
    ASSERT_TRUE(contains(content, "C:\\old\\virtualcrew.exe"));
    const ExeXmlEdit e = mergeAddon(content, kSpec);
    EXPECT_EQ(e.status, ExeXmlStatus::Replaced);
    EXPECT_FALSE(contains(e.content, "C:\\old\\virtualcrew.exe"));
    EXPECT_TRUE(contains(e.content, "<CommandLine>--minimized</CommandLine>"));
    EXPECT_EQ(countAddons(e.content), 2);
    // the other add-on is untouched
    EXPECT_TRUE(contains(e.content, "        <Name>Other Tool</Name>\r\n        <Disabled>False</Disabled>\r\n        <Path>C:\\Tools\\other.exe</Path>\r\n"));
}

TEST(ExeXml, DuplicatesOfOursAreCollapsed)
{
    std::string content = mergeAddon(kOther, kSpec).content;
    const size_t close = content.rfind("</SimBase.Document>");
    const size_t start = content.rfind("    <Launch.Addon>\r\n        <Name>Virtual Crew");
    const std::string block = content.substr(start, close - start);
    content.insert(close, block); // second copy
    ASSERT_EQ(countAddons(content), 3);
    const ExeXmlEdit e = mergeAddon(content, kSpec);
    EXPECT_EQ(countAddons(e.content), 2);
}

TEST(ExeXml, IgnoresTheEntryInsideAComment)
{
    // the commented Virtual Crew entry of kOther must not be replaced nor counted
    const ExeXmlEdit e = mergeAddon(kOther, kSpec);
    EXPECT_TRUE(contains(e.content, "C:\\commented.exe"));
    EXPECT_EQ(countAddons(kOther), 1);
}

TEST(ExeXml, WorksWithLfAndTabs)
{
    const std::string lf =
        "<?xml version=\"1.0\" encoding=\"Windows-1252\"?>\n<SimBase.Document Type=\"Launch\" version=\"1,0\">\n"
        "\t<Launch.Addon>\n\t\t<Name>X</Name>\n\t\t<Path>C:\\x.exe</Path>\n\t</Launch.Addon>\n</SimBase.Document>";
    const ExeXmlEdit e = mergeAddon(lf, kSpec);
    ASSERT_EQ(e.status, ExeXmlStatus::Inserted);
    EXPECT_TRUE(contains(e.content, "\t<Launch.Addon>\n\t\t<Name>Virtual Crew</Name>\n"));
    EXPECT_FALSE(contains(e.content, "\r"));
    EXPECT_EQ(e.content.rfind("</SimBase.Document>"), e.content.size() - std::string("</SimBase.Document>").size());
}

TEST(ExeXml, InsertWhenTheClosingTagSharesALine)
{
    const std::string odd = "<?xml version=\"1.0\"?><SimBase.Document Type=\"Launch\"><Descr>x</Descr></SimBase.Document>";
    const ExeXmlEdit e = mergeAddon(odd, kSpec);
    ASSERT_EQ(e.status, ExeXmlStatus::Inserted);
    EXPECT_TRUE(contains(e.content, "<Descr>x</Descr>"));
    EXPECT_TRUE(contains(e.content, "<Name>Virtual Crew</Name>"));
    EXPECT_EQ(countAddons(e.content), 1);
    const ExeXmlEdit removed = removeAddon(e.content, L"Virtual Crew");
    EXPECT_EQ(removed.status, ExeXmlStatus::Removed);
    EXPECT_EQ(countAddons(removed.content), 0);
}

TEST(ExeXml, ErrorsWithoutTheDocumentElement)
{
    EXPECT_EQ(mergeAddon("<root/>", kSpec).status, ExeXmlStatus::Error);
}

TEST(ExeXml, Utf16IsNotSupported)
{
    const std::string utf16("\xFF\xFE<\0?\0", 6);
    EXPECT_EQ(detectEncoding(utf16), XmlEncoding::Utf16Unsupported);
    EXPECT_EQ(mergeAddon(utf16, kSpec).status, ExeXmlStatus::Error);
}

TEST(ExeXml, EncodingOfThePath)
{
    const AddonSpec accented{L"Virtual Crew", L"C:\\Users\\Jos\u00e9 & Co\\vc.exe", L""};
    // Windows-1252: one byte, XML escaped
    ExeXmlEdit w = mergeAddon(kOther, accented);
    EXPECT_TRUE(contains(w.content, "Jos\xE9 &amp; Co"));
    // characters outside 1252 become character references
    ExeXmlEdit r = mergeAddon(kOther, AddonSpec{L"Virtual Crew", L"C:\\\u7528\u6237\\vc.exe", L""});
    EXPECT_TRUE(contains(r.content, "&#29992;&#25143;"));
    // UTF-8 file
    std::string utf8 = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<SimBase.Document>\n</SimBase.Document>\n";
    ExeXmlEdit u = mergeAddon(utf8, accented);
    EXPECT_TRUE(contains(u.content, "Jos\xC3\xA9 &amp; Co"));
    // and the entry is recognized again to remove it
    EXPECT_EQ(removeAddon(w.content, L"Virtual Crew", accented.path).status, ExeXmlStatus::Removed);
    EXPECT_EQ(removeAddon(r.content, L"Virtual Crew", L"C:\\\u7528\u6237\\vc.exe").status, ExeXmlStatus::Removed);
    EXPECT_EQ(removeAddon(u.content, L"Virtual Crew", accented.path).status, ExeXmlStatus::Removed);
}

TEST(ExeXml, RemoveRestoresTheOriginal)
{
    const ExeXmlEdit added = mergeAddon(kOther, kSpec);
    const ExeXmlEdit removed = removeAddon(added.content, L"Virtual Crew");
    EXPECT_EQ(removed.status, ExeXmlStatus::Removed);
    EXPECT_EQ(removed.content, kOther);
}

TEST(ExeXml, RemoveLeavesOtherAddonsAndComments)
{
    const ExeXmlEdit removed = removeAddon(mergeAddon(kOther, kSpec).content, L"virtual crew");
    EXPECT_TRUE(contains(removed.content, "<Name>Other Tool</Name>"));
    EXPECT_TRUE(contains(removed.content, "C:\\commented.exe"));
    EXPECT_EQ(countAddons(removed.content), 1);
}

TEST(ExeXml, RemoveOnlyWhenThePathMatches)
{
    const std::string content = mergeAddon(kOther, kSpec).content;
    EXPECT_EQ(removeAddon(content, L"Virtual Crew", L"D:\\elsewhere\\virtualcrew.exe").status, ExeXmlStatus::Unchanged);
    EXPECT_EQ(removeAddon(content, L"Virtual Crew", L"c:/users/me/appdata/local/programs/virtualcrew/virtualcrew.exe").status,
              ExeXmlStatus::Removed);
}

TEST(ExeXml, RemoveWithoutOurEntryChangesNothing)
{
    const ExeXmlEdit e = removeAddon(kOther, L"Virtual Crew");
    EXPECT_EQ(e.status, ExeXmlStatus::Unchanged);
    EXPECT_EQ(e.content, kOther);
}

TEST(ExeXml, RemoveFromTheCreatedFileLeavesNoAddon)
{
    const ExeXmlEdit e = removeAddon(createExeXml(kSpec), L"Virtual Crew");
    EXPECT_EQ(e.status, ExeXmlStatus::Removed);
    EXPECT_EQ(countAddons(e.content), 0);
    EXPECT_TRUE(contains(e.content, "</SimBase.Document>"));
}

TEST(ExeXml, SelfClosingAndAttributedTags)
{
    const std::string content =
        "<SimBase.Document>\n  <Launch.Addon Foo=\"a>b\">\n    <Name> Virtual Crew </Name>\n    <Path>C:\\a.exe</Path>\n"
        "  </Launch.Addon>\n  <Launch.Addon/>\n</SimBase.Document>\n";
    EXPECT_EQ(countAddons(content), 2);
    const ExeXmlEdit e = mergeAddon(content, kSpec);
    EXPECT_EQ(e.status, ExeXmlStatus::Replaced);
    EXPECT_EQ(countAddons(e.content), 2);
    EXPECT_FALSE(contains(e.content, "C:\\a.exe"));
}

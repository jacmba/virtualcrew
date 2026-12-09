// Install and uninstall on temporary folders. The registry and the Start menu are never touched
// (writeRegistry = false, no shortcut).
#include "core/ExeXml.h"
#include "core/FileIo.h"
#include "core/Manifest.h"
#include "core/Text.h"
#include "engine/Engine.h"

#include <gtest/gtest.h>
#include <miniz.h>
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <vector>

using namespace vcsetup;
namespace fs = std::filesystem;

namespace {

class TempDir {
public:
    TempDir()
    {
        static int counter = 0;
        path = fs::temp_directory_path() / (L"vcsetup-engine-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++counter));
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempDir()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    fs::path path;
};

struct ZipBuilder {
    mz_zip_archive zw{};
    void* buf = nullptr;
    size_t size = 0;
    ZipBuilder() { mz_zip_writer_init_heap(&zw, 0, 0); }
    void add(const char* name, const std::string& data) { mz_zip_writer_add_mem(&zw, name, data.data(), data.size(), MZ_DEFAULT_LEVEL); }
    void finish()
    {
        mz_zip_writer_finalize_heap_archive(&zw, &buf, &size);
        mz_zip_writer_end(&zw);
    }
    ~ZipBuilder() { mz_free(buf); }
};

const char* const kOtherExeXml =
    "<?xml version=\"1.0\" encoding=\"Windows-1252\"?>\r\n"
    "<SimBase.Document Type=\"Launch\" version=\"1,0\">\r\n"
    "  <Descr>Launch</Descr>\r\n"
    "  <Launch.Addon>\r\n"
    "    <Name>Other Tool</Name>\r\n"
    "    <Path>C:\\Tools\\other.exe</Path>\r\n"
    "  </Launch.Addon>\r\n"
    "</SimBase.Document>\r\n";

struct Fixture {
    TempDir t;
    fs::path app = t.path / L"app";
    fs::path community = t.path / L"Community";
    fs::path exeXml = t.path / L"exe.xml";

    InstallOptions options() const
    {
        InstallOptions o;
        o.installDir = app;
        o.communityDir = community;
        o.exeXmlPath = exeXml;
        o.writeRegistry = false;
        o.version = L"1.2.3";
        return o;
    }
};

std::string read(const fs::path& p) { return readFileBytes(p).value_or("<missing>"); }

} // namespace

TEST(Engine, InstallsEverything)
{
    Fixture f;
    ZipBuilder z;
    z.add("VirtualCrew/virtualcrew.exe", "EXE");
    z.add("VirtualCrew/voices/en/male/hello.wav", "WAV");
    z.add("Community/virtualcrew-toolbar/manifest.json", "{}");
    z.add("Community/virtualcrew-efb/layout.json", "{}");
    z.add("INSTALL.txt", "doc");
    z.finish();
    // pre-existing Community folder content is replaced
    fs::create_directories(f.community / L"virtualcrew-toolbar");
    std::ofstream(f.community / L"virtualcrew-toolbar" / L"stale.txt") << "old";
    ASSERT_TRUE(writeFileBytes(f.exeXml, kOtherExeXml));

    InstallOptions o = f.options();
    o.selfExe = f.t.path / L"setup.exe";
    std::ofstream(o.selfExe) << "SETUP";
    std::vector<int> percents;
    const OperationResult r = runInstall(z.buf, z.size, o, [&percents](int p, const std::wstring&) { percents.push_back(p); });
    ASSERT_TRUE(r.ok) << wideToUtf8(r.error);

    EXPECT_EQ(read(f.app / L"virtualcrew.exe"), "EXE");
    EXPECT_EQ(read(f.app / L"voices" / L"en" / L"male" / L"hello.wav"), "WAV");
    EXPECT_FALSE(fs::exists(f.app / L"INSTALL.txt"));
    EXPECT_EQ(read(f.app / L"uninstall.exe"), "SETUP");
    EXPECT_EQ(read(f.community / L"virtualcrew-toolbar" / L"manifest.json"), "{}");
    EXPECT_EQ(read(f.community / L"virtualcrew-efb" / L"layout.json"), "{}");
    EXPECT_FALSE(fs::exists(f.community / L"virtualcrew-toolbar" / L"stale.txt"));
    EXPECT_FALSE(percents.empty());
    EXPECT_EQ(percents.back(), 100);
    for (size_t i = 1; i < percents.size(); ++i) {
        EXPECT_GE(percents[i], percents[i - 1]);
    }

    // exe.xml: ours added, the other add-on and the backup
    const std::string xml = read(f.exeXml);
    EXPECT_NE(xml.find("<Name>Other Tool</Name>"), std::string::npos);
    EXPECT_NE(xml.find("<Name>Virtual Crew</Name>"), std::string::npos);
    EXPECT_NE(xml.find("<CommandLine>--minimized</CommandLine>"), std::string::npos);
    EXPECT_NE(xml.find((f.app / L"virtualcrew.exe").string()), std::string::npos);
    EXPECT_EQ(read(f.t.path / L"exe.xml.virtualcrew.bak"), kOtherExeXml);

    const auto manifest = parseManifest(read(f.app / L"install.ini"));
    ASSERT_TRUE(manifest);
    EXPECT_EQ(manifest->version, L"1.2.3");
    EXPECT_EQ(manifest->communityFolders.size(), 2u);
    EXPECT_FALSE(manifest->exeXmlCreated);
    EXPECT_FALSE(manifest->registry);

    // a second install is idempotent and keeps the first backup
    const OperationResult again = runInstall(z.buf, z.size, o);
    ASSERT_TRUE(again.ok);
    EXPECT_EQ(read(f.exeXml), xml);
    EXPECT_EQ(read(f.t.path / L"exe.xml.virtualcrew.bak"), kOtherExeXml);

    // uninstall: everything ours is gone, the other add-on stays, the folder is removed
    UninstallOptions u;
    u.installDir = f.app;
    u.skipRegistry = true;
    u.skipShortcut = true;
    const OperationResult ur = runUninstall(u);
    ASSERT_TRUE(ur.ok);
    EXPECT_FALSE(fs::exists(f.app));
    EXPECT_FALSE(fs::exists(f.community / L"virtualcrew-toolbar"));
    EXPECT_FALSE(fs::exists(f.community / L"virtualcrew-efb"));
    EXPECT_EQ(read(f.exeXml), kOtherExeXml);
}

TEST(Engine, CreatesExeXmlAndDeletesItOnUninstall)
{
    Fixture f;
    ZipBuilder z;
    z.add("VirtualCrew/virtualcrew.exe", "EXE");
    z.finish();
    ASSERT_TRUE(runInstall(z.buf, z.size, f.options()).ok);
    const std::string xml = read(f.exeXml);
    EXPECT_NE(xml.find("encoding=\"Windows-1252\""), std::string::npos);
    EXPECT_EQ(countAddons(xml), 1);
    EXPECT_FALSE(fs::exists(f.t.path / L"exe.xml.virtualcrew.bak"));

    UninstallOptions u;
    u.installDir = f.app;
    u.skipRegistry = true;
    ASSERT_TRUE(runUninstall(u).ok);
    EXPECT_FALSE(fs::exists(f.exeXml));
    EXPECT_FALSE(fs::exists(f.app));
}

TEST(Engine, SkipsToolbarSourceAndSaysSo)
{
    Fixture f;
    ZipBuilder z;
    z.add("VirtualCrew/virtualcrew.exe", "EXE");
    z.add("toolbar-source/VirtualCrewToolbar.xml", "<x/>");
    z.finish();
    const OperationResult r = runInstall(z.buf, z.size, f.options());
    ASSERT_TRUE(r.ok);
    EXPECT_FALSE(fs::exists(f.community / L"virtualcrew-toolbar"));
    EXPECT_FALSE(fs::exists(f.app / L"toolbar-source"));
    bool said = false;
    for (const auto& n : r.notes) {
        said = said || n.find(L"toolbar") != std::wstring::npos;
    }
    EXPECT_TRUE(said);
}

TEST(Engine, OptionsOffTouchNothingOutside)
{
    Fixture f;
    ZipBuilder z;
    z.add("VirtualCrew/virtualcrew.exe", "EXE");
    z.add("Community/virtualcrew-efb/layout.json", "{}");
    z.finish();
    InstallOptions o = f.options();
    o.writeExeXml = false;
    o.communityDir.clear();
    ASSERT_TRUE(runInstall(z.buf, z.size, o).ok);
    EXPECT_FALSE(fs::exists(f.exeXml));
    EXPECT_FALSE(fs::exists(f.community));
    EXPECT_TRUE(fs::exists(f.app / L"virtualcrew.exe"));
}

TEST(Engine, UpgradeRemovesStaleFiles)
{
    Fixture f;
    {
        ZipBuilder z;
        z.add("VirtualCrew/virtualcrew.exe", "EXE1");
        z.add("VirtualCrew/old.dll", "OLD");
        z.finish();
        ASSERT_TRUE(runInstall(z.buf, z.size, f.options()).ok);
    }
    // a file of the user stays
    std::ofstream(f.app / L"mine.txt") << "mine";
    ZipBuilder z2;
    z2.add("VirtualCrew/virtualcrew.exe", "EXE2");
    z2.finish();
    const OperationResult upgraded = runInstall(z2.buf, z2.size, f.options());
    ASSERT_TRUE(upgraded.ok);
    bool replaced = false;
    for (const auto& n : upgraded.notes) {
        replaced = replaced || n.find(L"Replaced the previous version") != std::wstring::npos;
    }
    EXPECT_TRUE(replaced);
    EXPECT_EQ(read(f.app / L"virtualcrew.exe"), "EXE2");
    EXPECT_FALSE(fs::exists(f.app / L"old.dll"));
    EXPECT_TRUE(fs::exists(f.app / L"mine.txt"));
    // uninstall leaves the user's file and therefore the folder
    UninstallOptions u;
    u.installDir = f.app;
    u.skipRegistry = true;
    ASSERT_TRUE(runUninstall(u).ok);
    EXPECT_TRUE(fs::exists(f.app / L"mine.txt"));
    EXPECT_FALSE(fs::exists(f.app / L"virtualcrew.exe"));
    EXPECT_FALSE(fs::exists(f.app / L"install.ini"));
}

TEST(Engine, FailsCleanlyOnBadInput)
{
    Fixture f;
    const std::string junk(64, 'q');
    const OperationResult bad = runInstall(junk.data(), junk.size(), f.options());
    EXPECT_FALSE(bad.ok);
    EXPECT_FALSE(bad.error.empty());
    EXPECT_FALSE(runInstall(nullptr, 0, f.options()).ok);

    InstallOptions none = f.options();
    none.installDir.clear();
    EXPECT_FALSE(runInstall(junk.data(), junk.size(), none).ok);

    UninstallOptions u;
    u.installDir = f.t.path / L"nothing-here";
    const OperationResult ur = runUninstall(u);
    EXPECT_FALSE(ur.ok);
}

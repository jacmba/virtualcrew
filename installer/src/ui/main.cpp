// Entry point: silent mode (/S) or the wizard.
#include "Wizard.h"

#include "core/Args.h"
#include "core/Manifest.h"
#include "core/MsfsDetect.h"
#include "core/Text.h"
#include "engine/Engine.h"
#include "engine/Platform.h"
#include "vc_version.h"

#include <windows.h>

#include <objbase.h>
#include <commctrl.h>
#include <shellapi.h>

#include <fstream>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::wstring versionText() { return vcsetup::utf8ToWide(VC_VERSION_STR); }

} // namespace

namespace {

class Log {
public:
    explicit Log(const vcsetup::CommandLine& cl)
    {
        fs::path path = cl.log ? fs::path(*cl.log) : vcsetup::platform::knownFolder(vcsetup::platform::KnownFolder::Temp) / L"VirtualCrewSetup.log";
        out_.open(path, std::ios::app);
    }
    void line(const std::wstring& text)
    {
        if (out_) {
            out_ << vcsetup::wideToUtf8(text) << "\r\n";
            out_.flush();
        }
    }

private:
    std::ofstream out_;
};

void logProgress(Log& log, int percent, const std::wstring& step)
{
    // one line per step, not per copied file
    if (step.rfind(L"Copying", 0) != 0 && step != L"Removing the files") {
        log.line(std::to_wstring(percent) + L"% " + step);
    }
}

int runSilentInstall(const vcsetup::CommandLine& cl, Log& log)
{
    using namespace vcsetup;
    const ui::Payload payload = ui::loadPayload(cl);
    if (!payload.data) {
        log.line(L"ERROR: " + payload.error);
        return 2;
    }
    InstallOptions o;
    o.version = versionText();
    o.installDir = cl.dir ? fs::path(*cl.dir) : ui::defaultInstallDir();
    o.selfExe = platform::currentExePath();
    o.writeRegistry = !cl.noRegistry;
    if (!cl.noShortcut) {
        o.shortcutPath = ui::startMenuShortcutPath();
    }
    const auto installs = detectMsfs(platform::knownFolder(platform::KnownFolder::LocalAppData),
                                     platform::knownFolder(platform::KnownFolder::RoamingAppData));
    // an override replaces the detection of that item only
    if (cl.community) {
        o.communityDir = *cl.community;
    } else if (!installs.empty()) {
        o.communityDir = installs.front().community;
    }
    if (cl.noExeXml) {
        o.writeExeXml = false;
    } else if (cl.exeXml) {
        o.exeXmlPath = *cl.exeXml;
    } else if (!installs.empty()) {
        o.exeXmlPath = installs.front().exeXml;
    }

    const OperationResult r = runInstall(payload.data, payload.size, o, [&log](int p, const std::wstring& step) {
        logProgress(log, p, step);
    });
    for (const auto& n : r.notes) {
        log.line(L"note: " + n);
    }
    for (const auto& w : r.warnings) {
        log.line(L"warning: " + w);
    }
    if (!r.ok) {
        log.line(L"ERROR: " + r.error);
        return r.appRunning ? 3 : 1;
    }
    log.line(L"Installed in " + o.installDir.wstring());
    return 0;
}

int runSilentUninstall(const vcsetup::CommandLine& cl, Log& log)
{
    using namespace vcsetup;
    UninstallOptions o;
    o.installDir = ui::resolveUninstallDir(cl);
    o.selfExe = platform::currentExePath();
    o.skipRegistry = cl.noRegistry;
    o.skipShortcut = cl.noShortcut;
    if (cl.exeXml) {
        o.exeXmlOverride = *cl.exeXml;
    }
    if (cl.community) {
        o.communityOverride = *cl.community;
    }
    const OperationResult r = runUninstall(o, [&log](int p, const std::wstring& step) {
        logProgress(log, p, step);
    });
    for (const auto& n : r.notes) {
        log.line(L"note: " + n);
    }
    for (const auto& w : r.warnings) {
        log.line(L"warning: " + w);
    }
    if (!r.ok) {
        log.line(L"ERROR: " + r.error);
        return r.appRunning ? 3 : 1;
    }
    log.line(L"Uninstalled from " + o.installDir.wstring());
    return 0;
}

std::vector<std::wstring> commandLineArguments()
{
    std::vector<std::wstring> args;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            args.emplace_back(argv[i]);
        }
        LocalFree(argv);
    }
    return args;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    using namespace vcsetup;
    try {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const bool coInit = SUCCEEDED(hr);
        INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
        InitCommonControlsEx(&icc);

        const CommandLine cl = parseCommandLine(commandLineArguments());
        const bool asUninstaller = cl.uninstall || iequals(platform::currentExePath().filename().wstring(), kUninstallExeName);
        int code = 0;
        if (cl.preview) {
            code = ui::runPreview(instance, cl);
        } else if (cl.silent) {
            Log log(cl);
            code = asUninstaller ? runSilentUninstall(cl, log) : runSilentInstall(cl, log);
        } else if (asUninstaller) {
            code = ui::runUninstallInteractive(cl);
        } else {
            code = ui::runWizard(instance, cl);
        }
        if (coInit) {
            CoUninitialize();
        }
        return code;
    } catch (const std::exception& e) {
        const std::wstring text = L"Unexpected error: " + utf8ToWide(e.what());
        MessageBoxW(nullptr, text.c_str(), L"Virtual Crew Setup", MB_OK | MB_ICONERROR);
        return 1;
    } catch (...) {
        MessageBoxW(nullptr, L"Unexpected error.", L"Virtual Crew Setup", MB_OK | MB_ICONERROR);
        return 1;
    }
}

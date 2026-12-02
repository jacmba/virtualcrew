#include "Wizard.h"

#include "core/FileIo.h"
#include "core/Manifest.h"
#include "core/MsfsDetect.h"
#include "core/Text.h"
#include "engine/Platform.h"
#include "resource.h"
#include "vc_version.h"

#include <commctrl.h>
#include <shobjidl.h>

#include <memory>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace vcsetup::ui {

namespace {

const wchar_t* const kTitle = L"Virtual Crew Setup";
constexpr UINT WM_APP_PROGRESS = WM_APP + 1; // wParam: percent, lParam: std::wstring* (owned by the handler)
constexpr UINT WM_APP_DONE = WM_APP + 2;     // lParam: OperationResult* (owned by the handler)

std::wstring versionText() { return utf8ToWide(VC_VERSION_STR); }

std::wstring getText(HWND hwnd, int id)
{
    const HWND ctl = GetDlgItem(hwnd, id);
    const int len = GetWindowTextLengthW(ctl);
    std::wstring s(static_cast<size_t>(len) + 1, L'\0');
    GetWindowTextW(ctl, s.data(), len + 1);
    s.resize(static_cast<size_t>(len));
    return s;
}

bool isChecked(HWND hwnd, int id) { return IsDlgButtonChecked(hwnd, id) == BST_CHECKED; }

// ---- folder picker ----

std::wstring browseForFolder(HWND owner, const std::wstring& initial)
{
    std::wstring result;
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return result;
    }
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    if (!initial.empty()) {
        IShellItem* folder = nullptr;
        // the closest existing parent as the starting folder
        fs::path p(initial);
        std::error_code ec;
        while (!p.empty() && !fs::exists(p, ec) && p.has_parent_path() && p.parent_path() != p) {
            p = p.parent_path();
        }
        if (SUCCEEDED(SHCreateItemFromParsingName(p.c_str(), nullptr, IID_PPV_ARGS(&folder))) && folder) {
            dialog->SetFolder(folder);
            folder->Release();
        }
    }
    if (SUCCEEDED(dialog->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->GetResult(&item)) && item) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                result = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    dialog->Release();
    return result;
}

// ---- the wizard ----

enum Page { PageWelcome, PageOptions, PageProgress, PageFinish };

struct Wizard {
    HWND hwnd = nullptr;
    CommandLine cl;
    Payload payload;
    Page page = PageWelcome;
    bool installing = false;
    std::thread worker;
    std::vector<MsfsInstall> installs;
    int simSelection = 0; // index in installs, or installs.size() for "other"
    InstallOptions options;
    fs::path installedExe;
    UINT dpi = 96;
    HFONT font = nullptr;
    HFONT titleFont = nullptr;
};

const int kWelcomeControls[] = {IDC_WELCOME_TEXT};
const int kOptionsControls[] = {IDC_SIM_LABEL, IDC_SIM_COMBO, IDC_DIR_LABEL, IDC_DIR_EDIT, IDC_DIR_BROWSE, IDC_COMM_LABEL,
                                IDC_COMM_EDIT, IDC_COMM_BROWSE, IDC_DETECT_NOTE, IDC_CHK_EXEXML, IDC_CHK_SHORTCUT};
const int kProgressControls[] = {IDC_STEP_TEXT, IDC_PROGRESS};
const int kFinishControls[] = {IDC_FINISH_TEXT, IDC_CHK_LAUNCH};

void showControls(HWND hwnd, const int* ids, size_t count, bool show)
{
    for (size_t i = 0; i < count; ++i) {
        ShowWindow(GetDlgItem(hwnd, ids[i]), show ? SW_SHOW : SW_HIDE);
    }
}

#define VC_SHOW(hwnd, arr, show) showControls(hwnd, arr, sizeof(arr) / sizeof(arr[0]), show)

void setTitle(Wizard& w, const wchar_t* text) { SetDlgItemTextW(w.hwnd, IDC_TITLE, text); }

void updateSimulatorControls(Wizard& w)
{
    const bool detected = w.simSelection < static_cast<int>(w.installs.size());
    if (detected) {
        const MsfsInstall& m = w.installs[static_cast<size_t>(w.simSelection)];
        SetDlgItemTextW(w.hwnd, IDC_COMM_EDIT, m.community.c_str());
        std::wstring note = L"Detected from " + m.userCfg.wstring();
        if (!m.communityFromUserCfg) {
            note += L" (InstalledPackagesPath not found: default Community folder)";
        }
        SetDlgItemTextW(w.hwnd, IDC_DETECT_NOTE, note.c_str());
    } else {
        SetDlgItemTextW(w.hwnd, IDC_DETECT_NOTE,
                        w.installs.empty() ? L"MSFS 2024 was not detected. You can choose its Community folder with Browse "
                                             L"(optional); Virtual Crew cannot start with the simulator then."
                                           : L"Other: choose the Community folder with Browse. exe.xml is not modified.");
    }
    EnableWindow(GetDlgItem(w.hwnd, IDC_CHK_EXEXML), detected);
    if (!detected) {
        CheckDlgButton(w.hwnd, IDC_CHK_EXEXML, BST_UNCHECKED);
    } else if (!w.cl.noExeXml) {
        CheckDlgButton(w.hwnd, IDC_CHK_EXEXML, BST_CHECKED);
    }
}

void showPage(Wizard& w, Page page)
{
    w.page = page;
    VC_SHOW(w.hwnd, kWelcomeControls, page == PageWelcome);
    VC_SHOW(w.hwnd, kOptionsControls, page == PageOptions);
    VC_SHOW(w.hwnd, kProgressControls, page == PageProgress);
    VC_SHOW(w.hwnd, kFinishControls, page == PageFinish);
    const HWND back = GetDlgItem(w.hwnd, IDC_BACK);
    const HWND next = GetDlgItem(w.hwnd, IDC_NEXT);
    const HWND cancel = GetDlgItem(w.hwnd, IDCANCEL);
    ShowWindow(back, page == PageOptions ? SW_SHOW : SW_HIDE);
    ShowWindow(cancel, page == PageFinish ? SW_HIDE : SW_SHOW);
    EnableWindow(next, page != PageProgress);
    EnableWindow(cancel, page != PageProgress);
    switch (page) {
    case PageWelcome:
        setTitle(w, L"Welcome to Virtual Crew");
        SetWindowTextW(next, L"Next >");
        break;
    case PageOptions:
        setTitle(w, L"Installation options");
        SetWindowTextW(next, L"Install");
        break;
    case PageProgress:
        setTitle(w, L"Installing Virtual Crew");
        break;
    case PageFinish:
        setTitle(w, L"Installation complete");
        SetWindowTextW(next, L"Finish");
        break;
    }
    SendMessageW(w.hwnd, DM_SETDEFID, IDC_NEXT, 0);
}

void applyFont(HWND hwnd, HFONT font)
{
    EnumChildWindows(
        hwnd,
        [](HWND child, LPARAM lp) -> BOOL {
            SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(lp), TRUE);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(font));
}

void createFonts(Wizard& w)
{
    if (w.font) {
        DeleteObject(w.font);
    }
    if (w.titleFont) {
        DeleteObject(w.titleFont);
    }
    NONCLIENTMETRICSW ncm{sizeof(ncm)};
    LOGFONTW lf{};
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, w.dpi)) {
        lf = ncm.lfMessageFont;
    } else {
        lf.lfHeight = -MulDiv(9, static_cast<int>(w.dpi), 72);
        wcscpy_s(lf.lfFaceName, L"Segoe UI");
    }
    w.font = CreateFontIndirectW(&lf);
    LOGFONTW title = lf;
    title.lfWeight = FW_SEMIBOLD;
    title.lfHeight = lf.lfHeight * 14 / 10;
    w.titleFont = CreateFontIndirectW(&title);
    applyFont(w.hwnd, w.font);
    SendDlgItemMessageW(w.hwnd, IDC_TITLE, WM_SETFONT, reinterpret_cast<WPARAM>(w.titleFont), TRUE);
}

void rescaleChildren(Wizard& w, UINT oldDpi, UINT newDpi)
{
    struct Ctx {
        HWND parent;
        UINT oldDpi;
        UINT newDpi;
    } ctx{w.hwnd, oldDpi, newDpi};
    EnumChildWindows(
        w.hwnd,
        [](HWND child, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<Ctx*>(lp);
            if (GetParent(child) != c->parent) {
                return TRUE;
            }
            RECT r;
            GetWindowRect(child, &r);
            POINT tl{r.left, r.top};
            ScreenToClient(c->parent, &tl);
            const int x = MulDiv(tl.x, static_cast<int>(c->newDpi), static_cast<int>(c->oldDpi));
            const int y = MulDiv(tl.y, static_cast<int>(c->newDpi), static_cast<int>(c->oldDpi));
            const int cw = MulDiv(r.right - r.left, static_cast<int>(c->newDpi), static_cast<int>(c->oldDpi));
            const int ch = MulDiv(r.bottom - r.top, static_cast<int>(c->newDpi), static_cast<int>(c->oldDpi));
            SetWindowPos(child, nullptr, x, y, cw, ch, SWP_NOZORDER | SWP_NOACTIVATE);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
}

std::wstring finishText(const Wizard& w, const OperationResult& r)
{
    std::wstring t = L"Virtual Crew " + versionText() + L" was installed in:\r\n" + w.options.installDir.wstring() + L"\r\n\r\n";
    for (const auto& n : r.notes) {
        t += L"- " + n + L"\r\n";
    }
    for (const auto& x : r.warnings) {
        t += L"- Warning: " + x + L"\r\n";
    }
    t += L"\r\nRestart the simulator to load the Community packages. Your settings are stored in %LOCALAPPDATA%\\VirtualCrew.";
    return t;
}

void startInstall(Wizard& w)
{
    InstallOptions o;
    o.version = versionText();
    o.installDir = fs::path(trimW(getText(w.hwnd, IDC_DIR_EDIT)));
    const std::wstring community = trimW(getText(w.hwnd, IDC_COMM_EDIT));
    o.communityDir = fs::path(community);
    const bool detected = w.simSelection < static_cast<int>(w.installs.size());
    o.writeExeXml = isChecked(w.hwnd, IDC_CHK_EXEXML) && detected;
    if (detected) {
        o.exeXmlPath = w.installs[static_cast<size_t>(w.simSelection)].exeXml;
    }
    if (w.cl.exeXml) {
        o.exeXmlPath = *w.cl.exeXml;
    }
    if (isChecked(w.hwnd, IDC_CHK_SHORTCUT)) {
        o.shortcutPath = startMenuShortcutPath();
    }
    o.writeRegistry = !w.cl.noRegistry;
    o.selfExe = platform::currentExePath();
    w.options = o;

    showPage(w, PageProgress);
    SetDlgItemTextW(w.hwnd, IDC_STEP_TEXT, L"Starting...");
    SendDlgItemMessageW(w.hwnd, IDC_PROGRESS, PBM_SETPOS, 0, 0);
    w.installing = true;

    if (w.worker.joinable()) {
        w.worker.join();
    }
    const HWND hwnd = w.hwnd;
    const Payload* payload = &w.payload;
    w.worker = std::thread([hwnd, payload, o]() {
        auto result = std::make_unique<OperationResult>();
        try {
            *result = runInstall(payload->data, payload->size, o, [hwnd](int percent, const std::wstring& step) {
                PostMessageW(hwnd, WM_APP_PROGRESS, static_cast<WPARAM>(percent), reinterpret_cast<LPARAM>(new std::wstring(step)));
            });
        } catch (const std::exception& e) {
            result->ok = false;
            result->error = L"Unexpected error: " + utf8ToWide(e.what());
        } catch (...) {
            result->ok = false;
            result->error = L"Unexpected error.";
        }
        PostMessageW(hwnd, WM_APP_DONE, 0, reinterpret_cast<LPARAM>(result.release()));
    });
}

bool validateOptions(Wizard& w)
{
    const std::wstring dir = trimW(getText(w.hwnd, IDC_DIR_EDIT));
    if (dir.empty() || !fs::path(dir).is_absolute() || !fs::path(dir).has_relative_path()) {
        MessageBoxW(w.hwnd, L"Enter a full folder path for the installation, for example "
                            L"C:\\Users\\<you>\\AppData\\Local\\Programs\\VirtualCrew.",
                    kTitle, MB_OK | MB_ICONWARNING);
        return false;
    }
    const std::wstring community = trimW(getText(w.hwnd, IDC_COMM_EDIT));
    if (!community.empty()) {
        std::error_code ec;
        if (!fs::path(community).is_absolute()) {
            MessageBoxW(w.hwnd, L"Enter a full path for the Community folder, or leave it empty.", kTitle, MB_OK | MB_ICONWARNING);
            return false;
        }
        if (!fs::is_directory(community, ec)) {
            const std::wstring q = L"The Community folder does not exist:\n" + community + L"\n\nCreate it?";
            if (MessageBoxW(w.hwnd, q.c_str(), kTitle, MB_YESNO | MB_ICONQUESTION) != IDYES) {
                return false;
            }
        }
    }
    return true;
}

void onDone(Wizard& w, std::unique_ptr<OperationResult> result)
{
    if (w.worker.joinable()) {
        w.worker.join();
    }
    w.installing = false;
    if (result->ok) {
        w.installedExe = result->exePath;
        SetDlgItemTextW(w.hwnd, IDC_FINISH_TEXT, finishText(w, *result).c_str());
        CheckDlgButton(w.hwnd, IDC_CHK_LAUNCH, BST_CHECKED);
        showPage(w, PageFinish);
        return;
    }
    if (result->appRunning) {
        const int answer = MessageBoxW(w.hwnd,
                                       L"Virtual Crew is running from the install folder.\n\nQuit it (tray icon, Quit) and press "
                                       L"Retry.",
                                       kTitle, MB_RETRYCANCEL | MB_ICONWARNING);
        if (answer == IDRETRY) {
            startInstall(w);
            return;
        }
    } else {
        MessageBoxW(w.hwnd, result->error.c_str(), kTitle, MB_OK | MB_ICONERROR);
    }
    showPage(w, PageOptions);
}

void onNext(Wizard& w)
{
    switch (w.page) {
    case PageWelcome:
        showPage(w, PageOptions);
        break;
    case PageOptions:
        if (validateOptions(w)) {
            startInstall(w);
        }
        break;
    case PageFinish:
        if (isChecked(w.hwnd, IDC_CHK_LAUNCH) && !w.installedExe.empty()) {
            if (!platform::launchProgram(w.installedExe, w.installedExe.parent_path())) {
                MessageBoxW(w.hwnd, L"Virtual Crew could not be started.", kTitle, MB_OK | MB_ICONWARNING);
            }
        }
        EndDialog(w.hwnd, 0);
        break;
    case PageProgress:
        break;
    }
}

void initDialog(Wizard& w)
{
    w.dpi = GetDpiForWindow(w.hwnd);
    createFonts(w);

    SetDlgItemTextW(w.hwnd, IDC_WELCOME_TEXT,
                    (L"This wizard installs Virtual Crew " + versionText() +
                     L", the virtual cabin crew for MSFS 2024.\r\n\r\n"
                     L"It installs the application for your user (no administrator rights), the toolbar panel and the EFB app "
                     L"in the simulator's Community folder, and can start Virtual Crew together with the simulator.\r\n\r\n"
                     L"Close the simulator and Virtual Crew before continuing.")
                        .c_str());

    w.installs = detectMsfs(platform::knownFolder(platform::KnownFolder::LocalAppData),
                            platform::knownFolder(platform::KnownFolder::RoamingAppData));
    const HWND combo = GetDlgItem(w.hwnd, IDC_SIM_COMBO);
    for (const auto& m : w.installs) {
        const std::wstring label = L"MSFS 2024 - " + m.label + L" (" + m.dataDir.wstring() + L")";
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
    SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Other / not detected"));
    w.simSelection = 0;
    SendMessageW(combo, CB_SETCURSEL, 0, 0);

    SetDlgItemTextW(w.hwnd, IDC_DIR_EDIT, (w.cl.dir ? fs::path(*w.cl.dir) : defaultInstallDir()).c_str());
    CheckDlgButton(w.hwnd, IDC_CHK_SHORTCUT, w.cl.noShortcut ? BST_UNCHECKED : BST_CHECKED);
    updateSimulatorControls(w);
    if (w.cl.community) {
        SetDlgItemTextW(w.hwnd, IDC_COMM_EDIT, w.cl.community->c_str());
    }
    SendDlgItemMessageW(w.hwnd, IDC_PROGRESS, PBM_SETRANGE32, 0, 100);
    showPage(w, PageWelcome);
}

INT_PTR CALLBACK dialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* w = reinterpret_cast<Wizard*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_INITDIALOG:
        w = reinterpret_cast<Wizard*>(lp);
        w->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, lp);
        initDialog(*w);
        return TRUE;
    case WM_COMMAND:
        if (!w) {
            break;
        }
        switch (LOWORD(wp)) {
        case IDC_NEXT:
            onNext(*w);
            return TRUE;
        case IDC_BACK:
            if (w->page == PageOptions) {
                showPage(*w, PageWelcome);
            }
            return TRUE;
        case IDCANCEL:
            if (!w->installing) {
                EndDialog(hwnd, 1);
            }
            return TRUE;
        case IDC_DIR_BROWSE: {
            const std::wstring p = browseForFolder(hwnd, getText(hwnd, IDC_DIR_EDIT));
            if (!p.empty()) {
                // keep the folder name Virtual Crew inside a generic folder? No: the chosen folder is used as is
                SetDlgItemTextW(hwnd, IDC_DIR_EDIT, p.c_str());
            }
            return TRUE;
        }
        case IDC_COMM_BROWSE: {
            const std::wstring p = browseForFolder(hwnd, getText(hwnd, IDC_COMM_EDIT));
            if (!p.empty()) {
                SetDlgItemTextW(hwnd, IDC_COMM_EDIT, p.c_str());
            }
            return TRUE;
        }
        case IDC_SIM_COMBO:
            if (HIWORD(wp) == CBN_SELCHANGE) {
                w->simSelection = static_cast<int>(SendDlgItemMessageW(hwnd, IDC_SIM_COMBO, CB_GETCURSEL, 0, 0));
                updateSimulatorControls(*w);
                return TRUE;
            }
            break;
        default:
            break;
        }
        break;
    case WM_APP_PROGRESS: {
        std::unique_ptr<std::wstring> step(reinterpret_cast<std::wstring*>(lp));
        if (w && w->installing) {
            SendDlgItemMessageW(hwnd, IDC_PROGRESS, PBM_SETPOS, wp, 0);
            SetDlgItemTextW(hwnd, IDC_STEP_TEXT, step->c_str());
        }
        return TRUE;
    }
    case WM_APP_DONE:
        if (w) {
            onDone(*w, std::unique_ptr<OperationResult>(reinterpret_cast<OperationResult*>(lp)));
        } else {
            delete reinterpret_cast<OperationResult*>(lp);
        }
        return TRUE;
    case WM_DPICHANGED:
        if (w) {
            const UINT newDpi = HIWORD(wp);
            const RECT* r = reinterpret_cast<const RECT*>(lp);
            rescaleChildren(*w, w->dpi, newDpi);
            w->dpi = newDpi;
            createFonts(*w);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return TRUE;
    case WM_CLOSE:
        if (w && !w->installing) {
            EndDialog(hwnd, 1);
        }
        return TRUE;
    case WM_DESTROY:
        if (w) {
            if (w->font) {
                DeleteObject(w->font);
                w->font = nullptr;
            }
            if (w->titleFont) {
                DeleteObject(w->titleFont);
                w->titleFont = nullptr;
            }
        }
        break;
    default:
        break;
    }
    return FALSE;
}

} // namespace

Payload loadPayload(const CommandLine& cl)
{
    Payload p;
    if (cl.payload) {
        auto bytes = readFileBytes(fs::path(*cl.payload));
        if (!bytes) {
            p.error = L"Cannot read the payload " + *cl.payload;
            return p;
        }
        p.storage = std::move(*bytes);
        p.data = p.storage.data();
        p.size = p.storage.size();
        return p;
    }
    const HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_PAYLOAD), RT_RCDATA);
    if (!res) {
        p.error = L"This installer has no payload (development build).";
        return p;
    }
    const HGLOBAL loaded = LoadResource(nullptr, res);
    p.data = loaded ? LockResource(loaded) : nullptr;
    p.size = SizeofResource(nullptr, res);
    if (!p.data || p.size == 0) {
        p.data = nullptr;
        p.error = L"Cannot load the installer payload.";
    }
    return p;
}

fs::path defaultInstallDir()
{
    return platform::knownFolder(platform::KnownFolder::LocalAppData) / L"Programs" / L"VirtualCrew";
}

fs::path startMenuShortcutPath()
{
    return platform::knownFolder(platform::KnownFolder::StartMenuPrograms) / L"Virtual Crew.lnk";
}

fs::path resolveUninstallDir(const CommandLine& cl)
{
    if (cl.dir) {
        return fs::path(*cl.dir);
    }
    const fs::path self = platform::currentExePath();
    std::error_code ec;
    if (fs::exists(self.parent_path() / kManifestFileName, ec)) {
        return self.parent_path();
    }
    if (const auto location = platform::readInstallLocation()) {
        return fs::path(*location);
    }
    return {};
}

int runWizard(HINSTANCE instance, const CommandLine& cl)
{
    auto wizard = std::make_unique<Wizard>();
    wizard->cl = cl;
    wizard->payload = loadPayload(cl);
    if (!wizard->payload.data) {
        MessageBoxW(nullptr, wizard->payload.error.c_str(), kTitle, MB_OK | MB_ICONERROR);
        return 2;
    }
    const INT_PTR result = DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_WIZARD), nullptr, dialogProc, reinterpret_cast<LPARAM>(wizard.get()));
    if (wizard->worker.joinable()) {
        wizard->worker.join();
    }
    if (result == -1) {
        MessageBoxW(nullptr, L"The installer window could not be created.", kTitle, MB_OK | MB_ICONERROR);
        return 1;
    }
    return static_cast<int>(result);
}

int runUninstallInteractive(const CommandLine& cl)
{
    const fs::path dir = resolveUninstallDir(cl);
    if (dir.empty()) {
        MessageBoxW(nullptr, L"Virtual Crew installation not found.", kTitle, MB_OK | MB_ICONERROR);
        return 1;
    }
    const std::wstring question = L"Remove Virtual Crew from this computer?\n\n" + dir.wstring() +
                                  L"\n\nThe toolbar panel, the EFB app and the exe.xml entry are removed too. Your settings in "
                                  L"%LOCALAPPDATA%\\VirtualCrew are kept.";
    if (MessageBoxW(nullptr, question.c_str(), L"Uninstall Virtual Crew", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
        return 1;
    }
    UninstallOptions o;
    o.installDir = dir;
    o.selfExe = platform::currentExePath();
    o.skipRegistry = cl.noRegistry;
    o.skipShortcut = cl.noShortcut;
    if (cl.exeXml) {
        o.exeXmlOverride = *cl.exeXml;
    }
    if (cl.community) {
        o.communityOverride = *cl.community;
    }
    OperationResult r;
    for (;;) {
        r = runUninstall(o);
        if (!r.ok && r.appRunning) {
            if (MessageBoxW(nullptr, L"Virtual Crew is running.\n\nQuit it (tray icon, Quit) and press Retry.", L"Uninstall Virtual Crew",
                            MB_RETRYCANCEL | MB_ICONWARNING) == IDRETRY) {
                continue;
            }
            return 1;
        }
        break;
    }
    if (!r.ok) {
        MessageBoxW(nullptr, r.error.c_str(), L"Uninstall Virtual Crew", MB_OK | MB_ICONERROR);
        return 1;
    }
    std::wstring done = L"Virtual Crew was removed.";
    for (const auto& x : r.warnings) {
        done += L"\n\nWarning: " + x;
    }
    done += L"\n\nYour settings in %LOCALAPPDATA%\\VirtualCrew were kept. Delete that folder if you do not need them.";
    MessageBoxW(nullptr, done.c_str(), L"Uninstall Virtual Crew", MB_OK | MB_ICONINFORMATION);
    return 0;
}

} // namespace vcsetup::ui

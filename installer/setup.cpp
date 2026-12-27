// XiaoU Desk Setup / Uninstaller - native Win32, no third-party runtime.
// Build: see build_setup.bat
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>
#include <commctrl.h>
#include <gdiplus.h>
#include <winver.h>
#include <shlwapi.h>
#include <string>
#include <vector>
#include <algorithm>
#include "../src/xui.hpp"

#pragma comment(lib, "shell32.lib")

#define IDR_PAYLOAD   201
#define IDR_APPICON   202
#define IDI_APPICON   101

#define IDC_DIR_EDIT   1001
#define IDC_BROWSE     1002
#define IDC_DESKTOP    1003
#define IDC_STARTMENU  1004
#define IDC_AUTOSTART  1005
#define IDC_INSTALL    1006
#define IDC_CANCEL     1007
#define IDC_LAUNCH     1008

static const wchar_t* APP_NAME  = L"XiaoU Desk";
static const wchar_t* APP_VER   = L"1.3.0";
static const wchar_t* PUBLISHER = L"XiaoU Studio";
static const wchar_t* UNINST_KEY =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\XiaoU Desk";
static const wchar_t* RUN_KEY =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* RUN_VALUE = L"DesktopButler"; // kept in sync with app's set_auto_start

static HINSTANCE gInst;
static HWND gDlg;
static ULONG_PTR gGdiToken;
static int  gStage = 0;          // 0 = options, 1 = installing, 2 = done
static std::wstring gDir;
static std::wstring gStatus;

enum InstallState {
    INSTALL_FRESH = 0,
    INSTALL_UPGRADE,
    INSTALL_SAME,
    INSTALL_NEWER
};
static InstallState gState = INSTALL_FRESH;
static std::wstring gInstalledVer;

// ---------------------------------------------------------------------------
static std::wstring exe_path() {
    wchar_t buf[MAX_PATH * 2]; GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    return buf;
}
static std::wstring parent_of(const std::wstring& p) {
    size_t k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? L"" : p.substr(0, k);
}
static std::wstring join(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    return a + (a.back() == L'\\' || a.back() == L'/' ? L"" : L"\\") + b;
}
static bool iequals(std::wstring a, std::wstring b) {
    std::transform(a.begin(), a.end(), a.begin(), ::towlower);
    std::transform(b.begin(), b.end(), b.begin(), ::towlower);
    return a == b;
}
static std::wstring default_dir() {
    wchar_t* local = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) {
        std::wstring s = join(local, L"XiaoU Desk"); CoTaskMemFree(local); return s;
    }
    return join(parent_of(exe_path()), L"XiaoU Desk");
}
static std::wstring known_path(REFKNOWNFOLDERID id) {
    wchar_t* p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) {
        std::wstring s = p; CoTaskMemFree(p); return s;
    }
    return L"";
}
static void ensure_dir(const std::wstring& d) { SHCreateDirectoryExW(nullptr, d.c_str(), nullptr); }

static bool reg_set_str(HKEY root, const wchar_t* sub, const wchar_t* name, const std::wstring& val) {
    HKEY k = nullptr;
    if (RegCreateKeyExW(root, sub, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return false;
    LONG r = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                           (DWORD)(val.size() + 1) * sizeof(wchar_t));
    RegCloseKey(k); return r == ERROR_SUCCESS;
}
static bool reg_set_dword(HKEY root, const wchar_t* sub, const wchar_t* name, DWORD val) {
    HKEY k = nullptr;
    if (RegCreateKeyExW(root, sub, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return false;
    LONG r = RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
    RegCloseKey(k); return r == ERROR_SUCCESS;
}
static std::wstring reg_get_str(HKEY root, const wchar_t* sub, const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return L"";
    DWORD sz = 0, type = 0;
    RegQueryValueExW(k, name, nullptr, &type, nullptr, &sz);
    std::wstring out;
    if (type == REG_SZ && sz >= sizeof(wchar_t)) {
        std::vector<wchar_t> b(sz / sizeof(wchar_t) + 1, 0);
        if (RegQueryValueExW(k, name, nullptr, &type, (BYTE*)b.data(), &sz) == ERROR_SUCCESS)
            out = b.data();
    }
    RegCloseKey(k); return out;
}
static void reg_del_value(HKEY root, const wchar_t* sub, const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
        RegDeleteValueW(k, name); RegCloseKey(k);
    }
}
static void reg_del_key(HKEY root, const wchar_t* sub) { RegDeleteKeyW(root, sub); }

static std::wstring file_version_of(const std::wstring& path) {
    DWORD handle = 0;
    DWORD size = GetFileVersionInfoSizeW(path.c_str(), &handle);
    if (!size) return L"";
    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return L"";
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\", (LPVOID*)&fi, &len) || !fi ||
        len < sizeof(VS_FIXEDFILEINFO)) return L"";
    unsigned a = HIWORD(fi->dwFileVersionMS);
    unsigned b = LOWORD(fi->dwFileVersionMS);
    unsigned c = HIWORD(fi->dwFileVersionLS);
    unsigned d = LOWORD(fi->dwFileVersionLS);
    if (d == 0)
        return std::to_wstring(a) + L"." + std::to_wstring(b) + L"." + std::to_wstring(c);
    return std::to_wstring(a) + L"." + std::to_wstring(b) + L"." +
           std::to_wstring(c) + L"." + std::to_wstring(d);
}

static void parse_version(const std::wstring& s, unsigned out[4]) {
    for (int i = 0; i < 4; ++i) out[i] = 0;
    int idx = 0;
    unsigned cur = 0;
    bool inNum = false;
    for (wchar_t c : s) {
        if (c >= L'0' && c <= L'9') {
            cur = cur * 10 + (unsigned)(c - L'0');
            inNum = true;
        } else {
            if (inNum) {
                if (idx < 4) out[idx++] = cur;
                cur = 0;
                inNum = false;
            }
            if (idx >= 4) break;
        }
    }
    if (inNum && idx < 4) out[idx++] = cur;
}

static int compare_versions(const std::wstring& a, const std::wstring& b) {
    unsigned av[4], bv[4];
    parse_version(a, av);
    parse_version(b, bv);
    for (int i = 0; i < 4; ++i) {
        if (av[i] < bv[i]) return -1;
        if (av[i] > bv[i]) return 1;
    }
    return 0;
}

// Read the installed app's own VERSIONINFO first (authoritative), then fall
// back to the uninstall registry value. This also catches manual/portable copies
// placed in the default install folder without an uninstall entry.
static void detect_installation() {
    std::wstring regDir = reg_get_str(HKEY_CURRENT_USER, UNINST_KEY, L"InstallLocation");
    std::wstring regVer = reg_get_str(HKEY_CURRENT_USER, UNINST_KEY, L"DisplayVersion");
    std::wstring dir = regDir.empty() ? default_dir() : regDir;
    std::wstring exe = join(dir, L"XiaoUDesk.exe");
    bool exeExists = GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES;
    std::wstring ver = exeExists ? file_version_of(exe) : L"";
    if (ver.empty()) ver = regVer;
    bool found = exeExists || !regVer.empty() || !regDir.empty();

    gInstalledVer = ver;
    gState = found ? INSTALL_UPGRADE : INSTALL_FRESH;
    gDir = found ? dir : default_dir();
    // Without the actual installed exe we treat this as a repair/overwrite, not
    // "already installed", so the user can restore a missing program file.
    if (found && exeExists && !ver.empty()) {
        int cmp = compare_versions(ver, APP_VER);
        if (cmp < 0) gState = INSTALL_UPGRADE;
        else if (cmp == 0) gState = INSTALL_SAME;
        else gState = INSTALL_NEWER;
    }

    gStatus.clear();
    if (gState == INSTALL_UPGRADE) {
        gStatus = ver.empty()
            ? std::wstring(L"检测到已安装程序，将覆盖安装到 v") + APP_VER
            : std::wstring(L"检测到已安装 v") + ver + L"，将升级到 v" + APP_VER;
    } else if (gState == INSTALL_SAME) {
        gStatus = std::wstring(L"已经安装 v") + APP_VER + L"，无需重复安装";
    } else if (gState == INSTALL_NEWER) {
        gStatus = std::wstring(L"已安装更高版本 v") + ver + L"，当前安装包为 v" + APP_VER;
    }
}

static bool app_is_running() {
    return FindWindowW(L"DesktopButlerNativeMain", nullptr) != nullptr ||
           FindWindowW(L"DesktopButlerNativeSettings", nullptr) != nullptr ||
           FindWindowW(L"DesktopButlerNativeAdd", nullptr) != nullptr;
}

// The old version may not have the single-instance mutex, so use the app's
// top-level window classes to close it gracefully before overwriting the exe.
static bool close_running_app(HWND owner) {
    HWND mainWnd = FindWindowW(L"DesktopButlerNativeMain", nullptr);
    HWND settingsWnd = FindWindowW(L"DesktopButlerNativeSettings", nullptr);
    HWND addWnd = FindWindowW(L"DesktopButlerNativeAdd", nullptr);
    if (!mainWnd && !settingsWnd && !addWnd) return true;
    int r = MessageBoxW(owner,
        L"XiaoU Desk 正在运行。\n\n安装 / 升级前需要先关闭它。是否现在关闭并继续？",
        L"XiaoU Desk 正在运行", MB_YESNO | MB_ICONQUESTION);
    if (r != IDYES) return false;
    DWORD pid = 0;
    HWND anyWnd = mainWnd ? mainWnd : (settingsWnd ? settingsWnd : addWnd);
    if (anyWnd) GetWindowThreadProcessId(anyWnd, &pid);
    HANDLE proc = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
    if (addWnd) PostMessageW(addWnd, WM_CLOSE, 0, 0);
    if (settingsWnd) PostMessageW(settingsWnd, WM_CLOSE, 0, 0);
    if (mainWnd) PostMessageW(mainWnd, WM_CLOSE, 0, 0);
    if (proc) {
        DWORD wr = WaitForSingleObject(proc, 6000);
        CloseHandle(proc);
        if (wr == WAIT_OBJECT_0) {
            Sleep(250);
            return true;
        }
    }
    for (int i = 0; i < 60; ++i) {
        Sleep(100);
        if (!app_is_running()) {
            Sleep(250);
            return true;
        }
    }
    MessageBoxW(owner,
        L"未能自动关闭正在运行的程序。\n\n请从系统托盘退出 XiaoU Desk 后再重试。",
        L"无法继续", MB_OK | MB_ICONWARNING);
    return false;
}

// ---------------------------------------------------------------------------
static bool extract_resource(int id, const std::wstring& dest, std::wstring* why = nullptr) {
    HRSRC h = FindResourceW(gInst, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!h) { if (why) *why = L"资源缺失"; return false; }
    HGLOBAL hg = LoadResource(gInst, h);
    if (!hg) { if (why) *why = L"资源加载失败"; return false; }
    void* p = LockResource(hg);
    DWORD n = SizeofResource(gInst, h);
    if (!p || !n) { if (why) *why = L"资源数据为空"; return false; }
    HANDLE f = CreateFileW(dest.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        if (why) *why = L"打开文件失败（错误 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }
    DWORD written = 0; BOOL ok = WriteFile(f, p, n, &written, nullptr);
    DWORD wrErr = ok ? 0 : GetLastError();
    CloseHandle(f);
    if (!ok || written != n) {
        if (why) *why = L"写入文件失败（错误 " + std::to_wstring(wrErr) + L"）";
        return false;
    }
    return true;
}
static bool create_shortcut(const std::wstring& lnk, const std::wstring& target,
                            const std::wstring& desc, const std::wstring& args = L"") {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW, (void**)&sl))) return false;
    sl->SetPath(target.c_str());
    if (!args.empty()) sl->SetArguments(args.c_str());
    sl->SetWorkingDirectory(parent_of(target).c_str());
    sl->SetDescription(desc.c_str());
    sl->SetIconLocation(target.c_str(), 0);
    IPersistFile* pf = nullptr;
    bool ok = SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf));
    if (ok) { ok = SUCCEEDED(pf->Save(lnk.c_str(), TRUE)); pf->Release(); }
    sl->Release();
    return ok;
}
static bool checked(int id) {
    return xui::checked(GetDlgItem(gDlg, id));
}
static std::wstring dlg_text(int id) {
    HWND c = GetDlgItem(gDlg, id);
    int n = GetWindowTextLengthW(c);
    std::wstring s(n + 1, L'\0');
    GetWindowTextW(c, s.data(), n + 1); s.resize(n);
    return s;
}
static void set_status(const std::wstring& s) { gStatus = s; InvalidateRect(gDlg, nullptr, FALSE); }

// ---------------------------------------------------------------------------
static bool do_install() {
    gDir = dlg_text(IDC_DIR_EDIT);
    // strip trailing spaces / quotes
    while (!gDir.empty() && (gDir.back() == L' ' || gDir.back() == L'"')) gDir.pop_back();
    if (gDir.empty()) gDir = default_dir();
    ensure_dir(gDir);

    std::wstring mainExe = join(gDir, L"XiaoUDesk.exe");
    std::wstring iconFile = join(gDir, L"XiaoUDesk.ico");
    std::wstring uninstaller = join(gDir, L"uninstall.exe");

    set_status(L"正在释放程序文件…");
    std::wstring why;
    if (!extract_resource(IDR_PAYLOAD, mainExe, &why)) {
        set_status(L"释放主程序失败：" + why);
        return false;
    }
    extract_resource(IDR_APPICON, iconFile);

    // copy this setup as the uninstaller
    if (!iequals(exe_path(), uninstaller))
        CopyFileW(exe_path().c_str(), uninstaller.c_str(), FALSE);

    set_status(L"正在创建快捷方式…");
    std::wstring desc = std::wstring(APP_NAME) + L" · 小U桌面";
    if (checked(IDC_DESKTOP)) {
        std::wstring d = known_path(FOLDERID_Desktop);
        if (!d.empty()) create_shortcut(join(d, L"XiaoU Desk.lnk"), mainExe, desc);
    }
    if (checked(IDC_STARTMENU)) {
        std::wstring d = known_path(FOLDERID_Programs);
        if (!d.empty()) {
            ensure_dir(d);
            create_shortcut(join(d, L"XiaoU Desk.lnk"), mainExe, desc);
            create_shortcut(join(d, L"卸载 XiaoU Desk.lnk"), uninstaller,
                            L"卸载 XiaoU Desk", L"/uninstall");
        }
    }

    set_status(L"正在写入卸载信息…");
    reg_set_str(HKEY_CURRENT_USER, UNINST_KEY, L"DisplayName", APP_NAME);
    reg_set_str(HKEY_CURRENT_USER, UNINST_KEY, L"DisplayVersion", APP_VER);
    reg_set_str(HKEY_CURRENT_USER, UNINST_KEY, L"Publisher", PUBLISHER);
    reg_set_str(HKEY_CURRENT_USER, UNINST_KEY, L"DisplayIcon", mainExe + L",0");
    reg_set_str(HKEY_CURRENT_USER, UNINST_KEY, L"InstallLocation", gDir);
    reg_set_str(HKEY_CURRENT_USER, UNINST_KEY, L"UninstallString",
                L"\"" + uninstaller + L"\" /uninstall");
    reg_set_str(HKEY_CURRENT_USER, UNINST_KEY, L"HelpLink",
                L"https://github.com/XiaoUL/XiaoU-Desk");
    reg_set_str(HKEY_CURRENT_USER, UNINST_KEY, L"URLInfoAbout",
                L"https://github.com/XiaoUL/XiaoU-Desk");
    reg_set_dword(HKEY_CURRENT_USER, UNINST_KEY, L"NoModify", 1);
    reg_set_dword(HKEY_CURRENT_USER, UNINST_KEY, L"NoRepair", 1);
    DWORD kb = 0;
    // real size on disk
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (GetFileAttributesExW(mainExe.c_str(), GetFileExInfoStandard, &fa))
        kb = (DWORD)((fa.nFileSizeHigh * (MAXDWORD + 1.0) + fa.nFileSizeLow) / 1024);
    reg_set_dword(HKEY_CURRENT_USER, UNINST_KEY, L"EstimatedSize", kb);

    if (checked(IDC_AUTOSTART))
        reg_set_str(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE, L"\"" + mainExe + L"\"");

    return true;
}

static void delete_tree_files(const std::wstring& dir) {
    std::wstring pat = join(dir, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring p = join(dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                delete_tree_files(p); RemoveDirectoryW(p.c_str());
            } else DeleteFileW(p.c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

static bool run_uninstall_dialog();

static void do_uninstall_clean(const std::wstring& dir) {
    if (!run_uninstall_dialog()) return;

    // stop a running instance politely (close its windows), do not kill Explorer
    HWND w = FindWindowExW(nullptr, nullptr, L"DesktopButlerNativeMain", nullptr);
    if (w) PostMessageW(w, WM_CLOSE, 0, 0);

    std::wstring desk = known_path(FOLDERID_Desktop);
    std::wstring prog = known_path(FOLDERID_Programs);
    if (!desk.empty()) DeleteFileW(join(desk, L"XiaoU Desk.lnk").c_str());
    if (!prog.empty()) {
        DeleteFileW(join(prog, L"XiaoU Desk.lnk").c_str());
        DeleteFileW(join(prog, L"卸载 XiaoU Desk.lnk").c_str());
    }
    reg_del_value(HKEY_CURRENT_USER, RUN_KEY, RUN_VALUE);
    reg_del_key(HKEY_CURRENT_USER, UNINST_KEY);
    SHDeleteKeyW(HKEY_CURRENT_USER,
                 L"Software\\Classes\\DesktopBackground\\Shell\\XiaoUDesk");
    delete_tree_files(dir);
    RemoveDirectoryW(dir.c_str());

    MessageBoxW(nullptr,
        L"XiaoU Desk 已卸载。\n\n桌面布局配置保留在 %APPDATA%\\DesktopButler-Native\\，\n收纳库文件保留在 %LOCALAPPDATA%\\DesktopButler-Native\\Library\\。\n如需一并清除可手动删除这两个文件夹。",
        L"卸载完成", MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------------------
// GDI+ painting (banner + background + status), standard controls on top
static const int W = 540, H = 400;

static void rounded(Gdiplus::GraphicsPath& p, Gdiplus::REAL x, Gdiplus::REAL y,
                    Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL r) {
    using namespace Gdiplus;
    p.AddArc(x, y, 2*r, 2*r, 180, 90);
    p.AddArc(x+w-2*r, y, 2*r, 2*r, 270, 90);
    p.AddArc(x+w-2*r, y+h-2*r, 2*r, 2*r, 0, 90);
    p.AddArc(x, y+h-2*r, 2*r, 2*r, 90, 90);
    p.CloseFigure();
}

static void paint(HDC hdc) {
    using namespace Gdiplus;
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

    SolidBrush bg(Color(255, 246, 248, 252));
    g.FillRectangle(&bg, 0, 0, W, H);

    // banner
    LinearGradientBrush ban(Point(0, 0), Point(W, 118),
                            Color(255, 47, 123, 246), Color(255, 139, 63, 214));
    g.FillRectangle(&ban, 0, 0, W, 118);
    // soft glow
    SolidBrush glow(Color(38, 255, 255, 255));
    GraphicsPath gp; rounded(gp, -60, -70, 260, 200, 100); g.FillPath(&glow, &gp);

    // logo from embedded icon
    HICON hi = (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                56, 56, LR_DEFAULTCOLOR);
    if (hi) {
        Bitmap* bmp = Bitmap::FromHICON(hi);
        if (bmp) { g.DrawImage(bmp, Rect(28, 30, 56, 56)); delete bmp; }
        DestroyIcon(hi);
    }
    Font f1(L"Microsoft YaHei UI", 20.0f, FontStyleBold, UnitPixel);
    Font f2(L"Microsoft YaHei UI", 10.0f, FontStyleRegular, UnitPixel);
    SolidBrush white(Color(255, 255, 255, 255));
    SolidBrush pale(Color(220, 235, 245, 255));
    g.DrawString(L"XiaoU Desk", -1, &f1, PointF(100, 30), &white);
    std::wstring subtitle = L"小U桌面  ·  v";
    subtitle += APP_VER;
    subtitle += L"  ·  ";
    if (gState == INSTALL_UPGRADE) {
        if (gInstalledVer.empty()) {
            subtitle += L"升级安装";
        } else {
            subtitle += L"从 v";
            subtitle += gInstalledVer;
            subtitle += L" 升级";
        }
    } else if (gState == INSTALL_SAME) {
        subtitle += L"已经安装";
    } else if (gState == INSTALL_NEWER) {
        subtitle += L"已安装更高版本";
    } else {
        subtitle += L"by XiaoU Studio";
    }
    g.DrawString(subtitle.c_str(), -1, &f2, PointF(102, 62), &pale);

    Font fs(L"Microsoft YaHei UI", 10.0f, FontStyleRegular, UnitPixel);
    SolidBrush txt(Color(255, 30, 41, 59));
    SolidBrush sub(Color(255, 120, 132, 150));
    SolidBrush accent(Color(255, 76, 110, 235));

    Font fn(L"Microsoft YaHei UI", 10.5f, FontStyleRegular, UnitPixel);
    Font f3(L"Microsoft YaHei UI", 9.5f, FontStyleRegular, UnitPixel);
    if (gStage == 2) {
        SolidBrush okbg(Color(255, 232, 248, 240));
        GraphicsPath card; rounded(card, 28, 150, W-56, 140, 12);
        g.FillPath(&okbg, &card);
        Font fbig(L"Microsoft YaHei UI", 16.0f, FontStyleBold, UnitPixel);
        g.DrawString(gState == INSTALL_UPGRADE ? L"✔  升级完成" : L"✔  安装完成",
                     -1, &fbig, PointF(48, 172), &txt);
        g.DrawString(L"程序已安装到：", -1, &fn, PointF(48, 212), &sub);
        g.DrawString(gDir.c_str(), -1, &fn, PointF(48, 234), &txt);
        g.DrawString(L"可在开始菜单、控制面板的“卸载程序”中卸载。",
                     -1, &f3, PointF(48, 262), &sub);
    } else if (gState == INSTALL_SAME || gState == INSTALL_NEWER) {
        SolidBrush okbg(Color(255, 232, 248, 240));
        GraphicsPath card; rounded(card, 28, 150, W-56, 150, 12);
        g.FillPath(&okbg, &card);
        Font fbig(L"Microsoft YaHei UI", 16.0f, FontStyleBold, UnitPixel);
        g.DrawString(gState == INSTALL_SAME ? L"✔  已经安装" : L"已安装更高版本",
                     -1, &fbig, PointF(48, 170), &txt);
        std::wstring detail = gState == INSTALL_SAME
            ? std::wstring(L"当前已经安装 v") + APP_VER + L"，无需重复安装。"
            : std::wstring(L"当前已经安装 v") + gInstalledVer +
              L"，安装包 v" + APP_VER + L" 不会覆盖更高版本。";
        g.DrawString(detail.c_str(), -1, &fn, PointF(48, 206), &sub);
        g.DrawString(L"安装位置：", -1, &fn, PointF(48, 232), &sub);
        g.DrawString(gDir.c_str(), -1, &fn, PointF(48, 252), &txt);
        g.DrawString(L"如需重新安装，请先卸载当前版本后再运行安装程序。",
                     -1, &f3, PointF(48, 278), &sub);
    } else {
        // section labels
        Font fl(L"Microsoft YaHei UI", 10.5f, FontStyleBold, UnitPixel);
        g.FillRectangle(&accent, 28, 140, 3, 15);
        g.DrawString(L"\u5b89\u88c5\u4f4d\u7f6e", -1, &fl, PointF(38, 137), &txt);
        g.FillRectangle(&accent, 28, 224, 3, 15);
        g.DrawString(L"\u9009\u9879", -1, &fl, PointF(38, 221), &txt);
        if (!gStatus.empty())
            g.DrawString(gStatus.c_str(), -1, &fs, PointF(30, 322), &sub);
        Font f4(L"Microsoft YaHei UI", 9.0f, FontStyleRegular, UnitPixel);
        g.DrawString(L"MIT License  \u00b7  \u514d\u8d39\u5f00\u6e90  \u00b7  \u65e0\u5e7f\u544a\u3001\u65e0\u6346\u7ed1\u3001\u4e0d\u4e0a\u4f20\u6570\u636e",
                     -1, &f4, PointF(30, 372), &sub);
    }
}

static HWND ctl(const wchar_t* cls, const wchar_t* text, DWORD style,
                int x, int y, int w, int h, int id) {
    return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, h, gDlg, (HMENU)(INT_PTR)id, gInst, nullptr);
}

static void build_controls() {
    xui::init(gInst);
    HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    auto font = [&](HWND c) { SendMessageW(c, WM_SETFONT, (WPARAM)hf, TRUE); };

    // Owner-draw buttons so every button shares the rounded theme.
    auto obtn = [&](const wchar_t* t, int x, int y, int w, int h, int id) {
        HWND b = ctl(L"BUTTON", t, BS_OWNERDRAW | WS_TABSTOP, x, y, w, h, id);
        font(b); return b;
    };

    HWND e = ctl(L"EDIT", gDir.c_str(), ES_AUTOHSCROLL,
                 28, 166, 400, 26, IDC_DIR_EDIT);
    font(e);
    SendMessageW(e, EM_LIMITTEXT, 512, 0);
    xui::style_edit(e);
    obtn(L"\u6d4f\u89c8\u2026", 438, 166, 74, 26, IDC_BROWSE);

    // On upgrade the desktop shortcut may already have been moved into the
    // organizer's library. Re-creating it would add a duplicate after the app
    // ingests the desktop again, so don't offer it on upgrade.
    xui::checkbox(gDlg, IDC_DESKTOP,
                  gState == INSTALL_UPGRADE ? L"升级时不重复创建桌面快捷方式" : L"创建桌面快捷方式",
                  28, 250, 230, 24);
    xui::checkbox(gDlg, IDC_STARTMENU, L"\u6dfb\u52a0\u5230\u5f00\u59cb\u83dc\u5355", 270, 250, 240, 24);
    xui::checkbox(gDlg, IDC_AUTOSTART,  L"\u5f00\u673a\u81ea\u52a8\u542f\u52a8", 28, 280, 230, 24);
    xui::set_check(GetDlgItem(gDlg, IDC_DESKTOP), gState != INSTALL_UPGRADE);
    xui::set_check(GetDlgItem(gDlg, IDC_STARTMENU), true);
    if (gState == INSTALL_UPGRADE)
        EnableWindow(GetDlgItem(gDlg, IDC_DESKTOP), FALSE);

    obtn(L"\u7acb\u5373\u5b89\u88c5", 330, 336, 100, 32, IDC_INSTALL);
    obtn(L"\u53d6\u6d88", 440, 336, 72, 32, IDC_CANCEL);
    // hidden until done
    HWND lch = obtn(L"\u7acb\u5373\u542f\u52a8", 330, 336, 100, 32, IDC_LAUNCH);
    ShowWindow(lch, SW_HIDE);
}

// Text + primary flag for each owner-draw button id.
static const wchar_t* obtn_text(int id) {
    switch (id) {
    case IDC_BROWSE: return L"浏览…";
    case IDC_INSTALL: return gState == INSTALL_UPGRADE ? L"立即升级" : L"立即安装";
    case IDC_CANCEL:
        if (gStage == 2) return L"完成";
        return (gState == INSTALL_SAME || gState == INSTALL_NEWER) ? L"关闭" : L"取消";
    case IDC_LAUNCH: return L"启动软件";
    }
    return L"";
}
static bool obtn_primary(int id) {
    return id == IDC_INSTALL || id == IDC_LAUNCH;
}

static void show_stage(int st) {
    gStage = st;
    int ids[] = { IDC_DIR_EDIT, IDC_BROWSE, IDC_DESKTOP, IDC_STARTMENU,
                  IDC_AUTOSTART, IDC_INSTALL, IDC_CANCEL, IDC_LAUNCH };
    for (int id : ids) ShowWindow(GetDlgItem(gDlg, id), SW_HIDE);
    if (st == 0) {
        if (gState == INSTALL_SAME || gState == INSTALL_NEWER) {
            ShowWindow(GetDlgItem(gDlg, IDC_LAUNCH), SW_SHOW);
            ShowWindow(GetDlgItem(gDlg, IDC_CANCEL), SW_SHOW);
        } else {
            for (int id : { IDC_DIR_EDIT, IDC_BROWSE, IDC_DESKTOP, IDC_STARTMENU,
                            IDC_AUTOSTART, IDC_INSTALL, IDC_CANCEL })
                ShowWindow(GetDlgItem(gDlg, id), SW_SHOW);
        }
    } else if (st == 2) {
        ShowWindow(GetDlgItem(gDlg, IDC_LAUNCH), SW_SHOW);
        ShowWindow(GetDlgItem(gDlg, IDC_CANCEL), SW_SHOW);
        SetWindowTextW(GetDlgItem(gDlg, IDC_CANCEL), L"\u5b8c\u6210");
    }
    InvalidateRect(gDlg, nullptr, TRUE);
}

static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
        // double buffer
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bm = CreateCompatibleBitmap(dc, W, H);
        HGDIOBJ old = SelectObject(mem, bm);
        paint(mem);
        BitBlt(dc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bm); DeleteDC(mem);
        EndPaint(hwnd, &ps); return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, RGB(246, 248, 252)); SetBkMode(dc, OPAQUE);
        SetTextColor(dc, RGB(30, 41, 59));
        static HBRUSH br = CreateSolidBrush(RGB(246, 248, 252));
        return (LRESULT)br;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp; SetBkColor(dc, RGB(255, 255, 255)); SetBkMode(dc, OPAQUE);
        SetTextColor(dc, RGB(30, 41, 59));
        static HBRUSH eb = CreateSolidBrush(RGB(255, 255, 255));
        return (LRESULT)eb;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (!d || d->CtlType != ODT_BUTTON) return TRUE;
        RECT wr{}; GetWindowRect(d->hwndItem, &wr);
        POINT cp{}; GetCursorPos(&cp);
        bool hover = PtInRect(&wr, cp) != 0;
        bool down = (d->itemState & ODS_SELECTED) != 0;
        int id = (int)d->CtlID;
        xui::paint_button(d->hDC, d->rcItem, obtn_text(id), obtn_primary(id),
                         hover, down, (d->itemState & ODS_FOCUS) != 0);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_BROWSE: {
            wchar_t path[MAX_PATH] = {0};
            BROWSEINFOW bi{}; bi.hwndOwner = hwnd;
            bi.lpszTitle = L"\u9009\u62e9\u5b89\u88c5\u6587\u4ef6\u5939";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                if (SHGetPathFromIDListW(pidl, path))
                    SetWindowTextW(GetDlgItem(hwnd, IDC_DIR_EDIT), path);
                CoTaskMemFree(pidl);
            }
            return 0;
        }
        case IDC_CANCEL:
            if (gStage == 2) { /* done */ }
            DestroyWindow(hwnd); return 0;
        case IDC_INSTALL: {
            if (gState == INSTALL_SAME || gState == INSTALL_NEWER) return 0;
            if (!close_running_app(hwnd)) return 0;
            show_stage(1);
            set_status(gState == INSTALL_UPGRADE ? L"正在升级…" : L"正在安装…");
            bool ok = do_install();
            std::wstring failStatus = gStatus;
            if (ok) { show_stage(2); }
            else {
                show_stage(0);
                set_status(!failStatus.empty() ? failStatus : (gState == INSTALL_UPGRADE
                    ? L"升级失败，请检查目录权限后重试"
                    : L"安装失败，请检查目录权限后重试"));
            }
            return 0;
        }
        case IDC_LAUNCH: {
            std::wstring exe = join(gDir, L"XiaoUDesk.exe");
            ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, gDir.c_str(), SW_SHOWNORMAL);
            DestroyWindow(hwnd); return 0;
        }
        }
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int run_setup() {
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = Proc;
    wc.hInstance = gInst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                  0, 0, LR_DEFAULTCOLOR | LR_DEFAULTSIZE);
    wc.lpszClassName = L"XiaoUDeskSetupWnd";
    RegisterClassExW(&wc);

    detect_installation();
    const wchar_t* title = L"XiaoU Desk 安装程序";
    if (gState == INSTALL_UPGRADE) title = L"XiaoU Desk 升级程序";
    else if (gState == INSTALL_SAME || gState == INSTALL_NEWER) title = L"XiaoU Desk 已安装";
    RECT adj{ 0, 0, W, H };
    AdjustWindowRectEx(&adj, WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_VISIBLE, FALSE,
                       WS_EX_DLGMODALFRAME);
    int tw = adj.right - adj.left, th = adj.bottom - adj.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    gDlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"XiaoUDeskSetupWnd",
        title,
        WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_VISIBLE,
        (sw - tw) / 2, (sh - th) / 2, tw, th, nullptr, nullptr, gInst, nullptr);
    if (!gDlg) return 1;
    build_controls();
    show_stage(0);
    ShowWindow(gDlg, SW_SHOW); SetForegroundWindow(gDlg);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(gDlg, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Custom uninstall confirmation window (no system MessageBox).
static const int UW = 460, UH = 300;
static HWND gUnDlg = nullptr;
static bool gUnResult = false;

static void paint_uninstall(HDC hdc) {
    using namespace Gdiplus;
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    SolidBrush bg(Color(255, 246, 248, 252));
    g.FillRectangle(&bg, 0, 0, UW, UH);
    LinearGradientBrush ban(Point(0, 0), Point(UW, 100),
                            Color(255, 47, 123, 246), Color(255, 139, 63, 214));
    g.FillRectangle(&ban, 0, 0, UW, 100);
    SolidBrush glow(Color(38, 255, 255, 255));
    GraphicsPath gp; rounded(gp, -50, -60, 240, 180, 90); g.FillPath(&glow, &gp);
    HICON hi = (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                 48, 48, LR_DEFAULTCOLOR);
    if (hi) { Bitmap* b = Bitmap::FromHICON(hi);
        if (b) { g.DrawImage(b, Rect(28, 26, 48, 48)); delete b; } DestroyIcon(hi); }
    Font f1(L"Microsoft YaHei UI", 18.0f, FontStyleBold, UnitPixel);
    Font f2(L"Microsoft YaHei UI", 9.5f, FontStyleRegular, UnitPixel);
    SolidBrush white(Color(255, 255, 255, 255));
    SolidBrush pale(Color(220, 235, 245, 255));
    g.DrawString(L"卸载 XiaoU Desk", -1, &f1, PointF(90, 28), &white);
    g.DrawString(L"v1.3.0  ·  by XiaoU Studio", -1, &f2, PointF(92, 58), &pale);

    SolidBrush card(Color(255, 255, 255, 255));
    GraphicsPath cp; rounded(cp, 28, 122, UW - 56, 116, 12);
    g.FillPath(&card, &cp);
    Pen edge(Color(255, 227, 233, 243), 1.0f); g.DrawPath(&edge, &cp);
    Font fh(L"Microsoft YaHei UI", 12.5f, FontStyleBold, UnitPixel);
    Font fb(L"Microsoft YaHei UI", 10.5f, FontStyleRegular, UnitPixel);
    SolidBrush txt(Color(255, 30, 41, 59));
    SolidBrush sub(Color(255, 108, 120, 138));
    g.DrawString(L"确定要卸载吗？", -1, &fh, PointF(46, 142), &txt);
    g.DrawString(L"程序文件与快捷方式会被移除，桌面布局配置和收纳库会保留。",
                 -1, &fb, PointF(46, 174), &sub);
    g.DrawString(L"配置目录：%APPDATA%\\DesktopButler-Native\\",
                 -1, &fb, PointF(46, 198), &sub);
    g.DrawString(L"收纳库：%LOCALAPPDATA%\\DesktopButler-Native\\Library\\",
                 -1, &fb, PointF(46, 222), &sub);
    Font f3(L"Microsoft YaHei UI", 9.0f, FontStyleRegular, UnitPixel);
    g.DrawString(L"MIT License  ·  免费开源  ·  感谢使用", -1, &f3, PointF(30, 266), &sub);
}

static LRESULT CALLBACK UnProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bm = CreateCompatibleBitmap(dc, UW, UH);
        HGDIOBJ old = SelectObject(mem, bm);
        paint_uninstall(mem);
        BitBlt(dc, 0, 0, UW, UH, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old); DeleteObject(bm); DeleteDC(mem);
        EndPaint(hwnd, &ps); return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        RECT wr{}; GetWindowRect((HWND)d->hwndItem, &wr);
        POINT cp{}; GetCursorPos(&cp);
        bool hover = PtInRect(&wr, cp);
        bool down = (d->itemState & ODS_SELECTED) != 0;
        bool primary = (int)d->CtlID == 9002;
        xui::paint_button(d->hDC, d->rcItem, primary ? L"确认卸载" : L"取消",
                          primary, hover, down, (d->itemState & ODS_FOCUS) != 0);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == 9001) { gUnResult = false; DestroyWindow(hwnd); }
        if (LOWORD(wp) == 9002) { gUnResult = true; DestroyWindow(hwnd); }
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { gUnResult = false; DestroyWindow(hwnd); }
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool run_uninstall_dialog() {
    xui::init(gInst);
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc); wc.lpfnWndProc = UnProc;
    wc.hInstance = gInst; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                  0, 0, LR_DEFAULTCOLOR | LR_DEFAULTSIZE);
    wc.lpszClassName = L"XiaoUDeskUninstallWnd";
    RegisterClassExW(&wc);
    RECT adj{ 0, 0, UW, UH };
    AdjustWindowRectEx(&adj, WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_VISIBLE, FALSE,
                       WS_EX_DLGMODALFRAME);
    int tw = adj.right - adj.left, th = adj.bottom - adj.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    gUnDlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"XiaoUDeskUninstallWnd",
        L"XiaoU Desk 卸载程序", WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_VISIBLE,
        (sw - tw) / 2, (sh - th) / 2, tw, th, nullptr, nullptr, gInst, nullptr);
    if (!gUnDlg) return false;
    HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    auto mk = [&](const wchar_t* t, int x, int id) {
        HWND b = CreateWindowExW(0, L"BUTTON", t,
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
            x, 250, 100, 32, gUnDlg, (HMENU)(INT_PTR)id, gInst, nullptr);
        SendMessageW(b, WM_SETFONT, (WPARAM)hf, TRUE);
    };
    mk(L"取消", UW - 236, 9001);
    mk(L"确认卸载", UW - 128, 9002);
    ShowWindow(gUnDlg, SW_SHOW); SetForegroundWindow(gUnDlg);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(gUnDlg, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return gUnResult;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR cmd, int) {
    gInst = hInst;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    InitCommonControls();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Gdiplus::GdiplusStartupInput gsi; Gdiplus::GdiplusStartup(&gGdiToken, &gsi, nullptr);

    std::wstring args = cmd ? cmd : L"";
    std::transform(args.begin(), args.end(), args.begin(), ::towlower);

    int rc = 0;
    if (args.find(L"/uninstall-clean") != std::wstring::npos) {
        // /uninstall-clean "<dir>" : this copy lives in %TEMP%, safe to delete install dir
        std::wstring dir = reg_get_str(HKEY_CURRENT_USER, UNINST_KEY, L"InstallLocation");
        if (!dir.empty()) do_uninstall_clean(dir);
        MoveFileExW(exe_path().c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    } else if (args.find(L"/uninstall") != std::wstring::npos) {
        // relaunch a copy from %TEMP% so the install dir can be removed
        std::wstring dir = reg_get_str(HKEY_CURRENT_USER, UNINST_KEY, L"InstallLocation");
        if (dir.empty()) dir = parent_of(exe_path());
        wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
        std::wstring copy = join(tmp, L"XiaoUDesk-Uninstaller.exe");
        CopyFileW(exe_path().c_str(), copy.c_str(), FALSE);
        std::wstring cl = L"\"" + copy + L"\" /uninstall-clean";
        STARTUPINFOW si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
        std::vector<wchar_t> buf(cl.begin(), cl.end()); buf.push_back(0);
        CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr,
                      nullptr, &si, &pi);
        if (pi.hThread) CloseHandle(pi.hThread);
        if (pi.hProcess) CloseHandle(pi.hProcess);
    } else {
        rc = run_setup();
    }
    Gdiplus::GdiplusShutdown(gGdiToken);
    CoUninitialize();
    return rc;
}

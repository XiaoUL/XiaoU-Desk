#include "desktop.hpp"
#include <shlobj.h>
#include <shobjidl.h>
#include <shlguid.h>
#include <exdisp.h>
#include <gdiplus.h>
#include <algorithm>
#include <cwchar>
#include <map>

namespace desk {
namespace {

// IID_IImageList (46eb5926-582e-4017-9fdf-e8998daa0950)
static const GUID IID_IImageList_ =
    { 0x46eb5926, 0x582e, 0x4017, { 0x9f, 0xdf, 0xe8, 0x99, 0x8d, 0xaa, 0x09, 0x50 } };

HWND find_defview() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    HWND dv = progman ? FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr) : nullptr;
    if (!dv) {
        HWND worker = nullptr;
        while ((worker = FindWindowExW(nullptr, worker, L"WorkerW", nullptr))) {
            HWND d = FindWindowExW(worker, nullptr, L"SHELLDLL_DefView", nullptr);
            if (d) { dv = d; break; }
        }
    }
    return dv;
}

HWND find_listview() {
    HWND dv = find_defview();
    return dv ? FindWindowExW(dv, nullptr, L"SysListView32", L"FolderView") : nullptr;
}

std::wstring lower(std::wstring s) {
    for (wchar_t& c : s) c = (wchar_t)towlower(c);
    return s;
}

std::wstring ext_of(const std::wstring& p) {
    size_t d = p.rfind(L'.');
    return d == std::wstring::npos ? L"" : lower(p.substr(d));
}

std::string read_bytes(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    DWORD size = GetFileSize(f, nullptr);
    std::string out;
    if (size > 0 && size < 64 * 1024) {
        out.resize(size);
        DWORD got = 0;
        if (!ReadFile(f, out.data(), size, &got, nullptr)) out.clear();
        else out.resize(got);
    }
    CloseHandle(f);
    return out;
}

// .url files are ANSI/UTF-8 INI-like text; keys are always ASCII.
std::wstring url_field(const std::wstring& path, const char* key) {
    std::string raw = read_bytes(path);
    std::string k(key);
    for (char& c : k) c = (char)tolower((unsigned char)c);
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t end = raw.find('\n', pos);
        if (end == std::string::npos) end = raw.size();
        std::string line = raw.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string lk = line.substr(0, eq);
        for (char& c : lk) c = (char)tolower((unsigned char)c);
        if (lk != k) continue;
        std::string val = line.substr(eq + 1);
        while (!val.empty() && val.front() == ' ') val.erase(val.begin());
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"')
            val = val.substr(1, val.size() - 2);
        int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                   val.c_str(), (int)val.size(), nullptr, 0);
        if (n > 0) {
            std::wstring w(n, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, val.c_str(), (int)val.size(), w.data(), n);
            return w;
        }
        n = MultiByteToWideChar(CP_ACP, 0, val.c_str(), (int)val.size(), nullptr, 0);
        std::wstring w(n > 0 ? n : 0, L'\0');
        if (n > 0) MultiByteToWideChar(CP_ACP, 0, val.c_str(), (int)val.size(), w.data(), n);
        return w;
    }
    return {};
}

// Resolve the target of a .lnk via IShellLink. Returns empty on failure.
std::wstring link_target(const std::wstring& path) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW, (void**)&sl)) || !sl) return {};
    IPersistFile* pf = nullptr;
    std::wstring out;
    if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf)) && pf) {
        if (SUCCEEDED(pf->Load(path.c_str(), STGM_READ))) {
            wchar_t buf[MAX_PATH * 2]{};
            WIN32_FIND_DATAW fd{};
            if (SUCCEEDED(sl->GetPath(buf, MAX_PATH * 2, &fd, SLGP_SHORTPATH)) && buf[0])
                out = buf;
            wchar_t args[512]{};
            if (SUCCEEDED(sl->GetArguments(args, 512)) && args[0])
                out += L" " + std::wstring(args);
            wchar_t wd[MAX_PATH]{};
            if (SUCCEEDED(sl->GetWorkingDirectory(wd, MAX_PATH)) && wd[0])
                out += L" " + std::wstring(wd);
        }
        pf->Release();
    }
    sl->Release();
    return out;
}

HICON default_icon() {
    static HICON ico = nullptr;
    if (ico) return ico;
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(L"app.exe", FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi),
                       SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES))
        ico = sfi.hIcon;
    if (!ico) ico = (HICON)LoadImageW(nullptr, IDI_APPLICATION, IMAGE_ICON, 0, 0,
                                      LR_SHARED | LR_DEFAULTSIZE);
    return ico;
}

} // namespace

static bool is_preview_image(const std::wstring& path);
static HICON image_thumbnail_icon(const std::wstring& path);

// Get the shell folder view that belongs to the desktop. The desktop icons
// themselves live in Explorer's process, so IFolderView2 is the only supported
// way to move an icon to a specific screen position.
static IFolderView2* desktop_folder_view() {
    IShellWindows* sw = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER,
                                IID_IShellWindows, (void**)&sw)) || !sw)
        return nullptr;

    IFolderView2* result = nullptr;
    VARIANT vloc{};
    vloc.vt = VT_I4;
    vloc.lVal = CSIDL_DESKTOP;
    VARIANT vempty{};
    vempty.vt = VT_EMPTY;
    long hwnd = 0;
    IDispatch* disp = nullptr;
    if (SUCCEEDED(sw->FindWindowSW(&vloc, &vempty, SWC_DESKTOP, &hwnd,
                                   SWFO_NEEDDISPATCH, &disp))) {
        IShellBrowser* browser = nullptr;
        IServiceProvider* sp = nullptr;
        if (SUCCEEDED(sw->QueryInterface(IID_IServiceProvider, (void**)&sp)) && sp) {
            sp->QueryService(SID_STopLevelBrowser, IID_IShellBrowser, (void**)&browser);
            sp->Release();
        }
        if (!browser && disp &&
            SUCCEEDED(disp->QueryInterface(IID_IServiceProvider, (void**)&sp)) && sp) {
            sp->QueryService(SID_STopLevelBrowser, IID_IShellBrowser, (void**)&browser);
            sp->Release();
        }
        if (browser) {
            IShellView* view = nullptr;
            if (SUCCEEDED(browser->QueryActiveShellView(&view)) && view) {
                view->QueryInterface(IID_IFolderView2, (void**)&result);
                view->Release();
            }
            browser->Release();
        }
        if (disp) disp->Release();
    }
    sw->Release();
    return result;
}

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
}

std::string wide_to_utf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::vector<std::wstring> enum_desktop_files_in(const std::wstring& dir) {
    std::vector<std::wstring> out;
    if (dir.empty()) return out;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        // Match what Explorer normally shows on the desktop: skip hidden /
        // system entries, desktop.ini, temp Office lock files and Thumbs.db.
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
        std::wstring lname = lower(name);
        if (lname == L"desktop.ini" || lname == L"thumbs.db") continue;
        if (lname.rfind(L"~$", 0) == 0) continue;
        out.push_back(dir + L"\\" + name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

std::vector<std::wstring> enum_desktop_files() {
    std::vector<std::wstring> out;
    wchar_t buf[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOP, nullptr, SHGFP_TYPE_CURRENT, buf))) {
        auto v = enum_desktop_files_in(buf);
        out.insert(out.end(), v.begin(), v.end());
    }
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_COMMON_DESKTOPDIRECTORY, nullptr, SHGFP_TYPE_CURRENT, buf))) {
        auto v = enum_desktop_files_in(buf);
        out.insert(out.end(), v.begin(), v.end());
    }
    std::sort(out.begin(), out.end(), [](const std::wstring& a, const std::wstring& b) {
        return lower(display_name(a)) < lower(display_name(b));
    });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::wstring display_name(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    std::wstring name = (slash == std::wstring::npos) ? path : path.substr(slash + 1);
    std::wstring low = lower(name);
    for (const wchar_t* ext : { L".lnk", L".url", L".exe", L".bat", L".cmd" }) {
        std::wstring e(ext);
        if (low.size() > e.size() && low.compare(low.size() - e.size(), e.size(), e) == 0) {
            name.resize(name.size() - e.size());
            break;
        }
    }
    return name;
}

std::wstring classify_evidence(const std::wstring& path) {
    std::wstring e = display_name(path);
    std::wstring ext = ext_of(path);
    if (ext == L".url") {
        std::wstring u = url_field(path, "URL");
        std::wstring ic = url_field(path, "IconFile");
        if (!u.empty()) e += L" " + u;
        if (!ic.empty()) e += L" " + ic;
    } else if (ext == L".lnk") {
        std::wstring t = link_target(path);
        if (!t.empty()) e += L" " + t;
    } else {
        e += L" " + path;
    }
    return e;
}

// Icon of a .lnk taken from its explicit icon location, then from its target.
// Explorer does the same, but only while it can still reach those paths; a
// shortcut to a removed program silently degrades to the blank shortcut icon.
HICON icon_from_lnk(const std::wstring& path) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW, (void**)&sl)) || !sl) return nullptr;
    HICON out = nullptr;
    IPersistFile* pf = nullptr;
    if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf)) && pf) {
        if (SUCCEEDED(pf->Load(path.c_str(), STGM_READ))) {
            wchar_t loc[MAX_PATH * 2]{};
            int idx = 0;
            if (SUCCEEDED(sl->GetIconLocation(loc, MAX_PATH * 2, &idx)) && loc[0]) {
                wchar_t expanded[MAX_PATH * 2]{};
                LPCWSTR src = loc;
                if (wcschr(loc, L'%') && ExpandEnvironmentStringsW(loc, expanded, MAX_PATH * 2) > 0)
                    src = expanded;
                HICON big = nullptr, small = nullptr;
                if (ExtractIconExW(src, idx, &big, &small, 1) && big) out = big;
                if (small) DestroyIcon(small);
            }
            if (!out) {
                wchar_t target[MAX_PATH * 2]{};
                WIN32_FIND_DATAW fd{};
                if (SUCCEEDED(sl->GetPath(target, MAX_PATH * 2, &fd, SLGP_RAWPATH)) && target[0]) {
                    HICON big = nullptr, small = nullptr;
                    if (ExtractIconExW(target, 0, &big, &small, 1) && big) out = big;
                    if (small) DestroyIcon(small);
                }
            }
        }
        pf->Release();
    }
    sl->Release();
    return out;
}

HICON icon_for(const std::wstring& path) {
    static std::map<std::wstring, HICON> cache;
    auto it = cache.find(path);
    if (it != cache.end() && it->second) return it->second;

    HICON icon = nullptr;

    // .url / Internet Shortcut: use its explicit IconFile when present.
    // Steam, Epic and Battle.net game shortcuts are all .url files with
    // URL=steam://rungameid/... plus an IconFile pointing at the game exe.
    if (ext_of(path) == L".url") {
        std::wstring iconFile = url_field(path, "IconFile");
        std::wstring idx = url_field(path, "IconIndex");
        int index = idx.empty() ? 0 : (int)wcstol(idx.c_str(), nullptr, 10);
        if (!iconFile.empty()) {
            HICON big = nullptr, small = nullptr;
            UINT n = ExtractIconExW(iconFile.c_str(), index, &big, &small, 1);
            if (n && big) icon = big;
            if (small) DestroyIcon(small);
        }
        if (!icon) {
            // steam://rungameid/<id> -> fall back to the Steam client icon
            std::wstring url = lower(url_field(path, "URL"));
            if (url.find(L"steam://") != std::wstring::npos) {
                std::wstring steam = url_field(path, "IconFile");
                if (steam.empty()) {
                    wchar_t pf[MAX_PATH]{};
                    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILESX86, nullptr,
                                                   SHGFP_TYPE_CURRENT, pf)))
                        steam = std::wstring(pf) + L"\\Steam\\steam.exe";
                }
                if (!steam.empty()) {
                    HICON big = nullptr, small = nullptr;
                    if (ExtractIconExW(steam.c_str(), 0, &big, &small, 1) && big) icon = big;
                    if (small) DestroyIcon(small);
                }
            }
        }
    }

    if (!icon && is_preview_image(path))
        icon = image_thumbnail_icon(path);

    // .lnk: try its own icon location before asking the shell, which answers
    // with the generic shortcut icon whenever the target cannot be reached.
    if (!icon && ext_of(path) == L".lnk")
        icon = icon_from_lnk(path);

    if (!icon) {
        SHFILEINFOW sfi{};
        DWORD_PTR r = SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX);
        if (r) {
            HIMAGELIST himl = nullptr;
            if (SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, IID_IImageList_, (void**)&himl)) && himl)
                icon = ImageList_GetIcon(himl, sfi.iIcon, ILD_TRANSPARENT);
        }
    }
    if (!icon) {
        SHFILEINFOW s2{};
        if (SHGetFileInfoW(path.c_str(), 0, &s2, sizeof(s2), SHGFI_ICON | SHGFI_LARGEICON))
            icon = s2.hIcon;
    }
    // .lnk with a custom icon location the shell did not resolve
    if (!icon && ext_of(path) == L".lnk") {
        IShellLinkW* sl = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_IShellLinkW, (void**)&sl)) && sl) {
            IPersistFile* pf = nullptr;
            if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf)) && pf) {
                if (SUCCEEDED(pf->Load(path.c_str(), STGM_READ))) {
                    wchar_t ip[MAX_PATH * 2]{}; int ii = 0;
                    if (SUCCEEDED(sl->GetIconLocation(ip, MAX_PATH * 2, &ii)) && ip[0]) {
                        HICON big = nullptr, small = nullptr;
                        if (ExtractIconExW(ip, ii, &big, &small, 1) && big) icon = big;
                        if (small) DestroyIcon(small);
                    }
                }
                pf->Release();
            }
            sl->Release();
        }
    }
    if (!icon) icon = default_icon();
    if (icon) cache[path] = icon;
    return icon;
}

// Extensions the built-in viewer can decode with GDI+ (plus the shell's own
// decoders when a system default handler exists).
bool is_image_path(const std::wstring& path) {
    std::wstring e = ext_of(path);
    if (e == L".png" || e == L".apng" || e == L".jpg" || e == L".jpeg" || e == L".jpe" ||
        e == L".jfif" || e == L".gif" || e == L".bmp" || e == L".dib" || e == L".ico" ||
        e == L".tif" || e == L".tiff" || e == L".webp")
        return true;
    return false;
}

// Spawn a command line and wait for nothing. Used for the fallbacks below.
static bool spawn_detached(const std::wstring& cmd) {
    if (cmd.empty()) return false;
    std::wstring mutableCmd = cmd;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
}

bool launch(const std::wstring& path) {
    if (path.empty()) return false;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;

    // 1. The normal route: let the shell pick the registered default handler.
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = path.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&sei)) return true;
    const DWORD shellErr = GetLastError();

    std::wstring sys;
    {
        wchar_t buf[MAX_PATH]{};
        if (GetSystemDirectoryW(buf, MAX_PATH)) sys = buf;
    }

    // 2. A registered default handler can be recorded but missing (the app was
    //    uninstalled, a store app was removed). Images get a concrete fallback
    //    chain so a PNG still opens on a machine with no photo app at all.
    if (is_image_path(path)) {
        if (!sys.empty()) {
            // Windows Photo Viewer, still shipped as shimgvw.dll.
            if (spawn_detached(L"\"" + sys + L"\\rundll32.exe\" \"" + sys +
                               L"\\shimgvw.dll\",ImageView_Fullscreen \"" + path + L"\""))
                return true;
            // Explorer's own preview still works when the association is broken.
            if (spawn_detached(L"\"" + sys + L"\\explorer.exe\" \"" + path + L"\""))
                return true;
        }
    }

    // 3. Anything else: hand it to explorer.exe, which resolves associations
    //    through a different path than ShellExecuteEx.
    if (!sys.empty())
        if (spawn_detached(L"\"" + sys + L"\\explorer.exe\" \"" + path + L"\""))
            return true;

    SetLastError(shellErr);
    return false;
}

void reveal(const std::wstring& path) {
    // Normalize forward slashes / doubled separators left by older configs.
    std::wstring normPath = path;
    {
        std::wstring buf(32768, L'\0');
        DWORD n = GetFullPathNameW(path.c_str(), (DWORD)buf.size(), buf.data(), nullptr);
        if (n > 0 && n < buf.size()) {
            buf.resize(n);
            normPath = std::move(buf);
        }
    }
    // Prefer the shell API over "explorer.exe /select": it is the same path
    // Explorer uses and handles long paths / unusual characters reliably.
    PIDLIST_ABSOLUTE full = nullptr;
    SFGAOF attrs = 0;
    if (SUCCEEDED(SHParseDisplayName(normPath.c_str(), nullptr, &full, 0, &attrs)) && full) {
        PIDLIST_ABSOLUTE folder = ILClone(full);
        if (folder) {
            ILRemoveLastID(folder);
            PCUITEMID_CHILD child = ILFindLastID(full);
            HRESULT hr = SHOpenFolderAndSelectItems(folder, 1, &child, 0);
            ILFree(folder);
            if (SUCCEEDED(hr)) {
                ILFree(full);
                return;
            }
        }
        ILFree(full);
    }
    // Some shell configurations reject SHOpenFolderAndSelectItems (for
    // example, access denied) even though Explorer itself can still open the
    // parent directory. Open the folder as a reliable fallback.
    size_t slash = normPath.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        std::wstring parent = normPath.substr(0, slash);
        if (!parent.empty()) {
            std::wstring cmd = L"\"C:\\Windows\\explorer.exe\" \"" + parent + L"\"";
            std::wstring mutableCmd = cmd;
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi{};
            if (CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, 0,
                               nullptr, nullptr, &si, &pi)) {
                if (pi.hThread) CloseHandle(pi.hThread);
                if (pi.hProcess) CloseHandle(pi.hProcess);
                return;
            }
        }
    }
    // Last resort: ask Explorer to reveal and select the item.
    std::wstring arg = L"/select,\"" + normPath + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
}

bool native_icons_visible() {
    HWND lv = find_listview();
    return lv && IsWindowVisible(lv);
}

void set_native_icons_visible(bool visible) {
    HWND dv = find_defview();
    HWND lv = find_listview();
    if (!dv || !lv) return;
    auto shown = [&]() { return IsWindowVisible(lv) != FALSE; };
    if (shown() == visible) return;
    for (int i = 0; i < 2 && shown() != visible; ++i) {
        DWORD_PTR res = 0;
        SendMessageTimeoutW(dv, WM_COMMAND, 0x7402, 0, SMTO_ABORTIFHUNG, 500, &res);
        Sleep(150);
    }
    if (shown() != visible) ShowWindow(lv, visible ? SW_SHOW : SW_HIDE);

    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced",
            0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        DWORD v = visible ? 0 : 1;
        RegSetValueExW(key, L"HideIcons", 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
        RegCloseKey(key);
    }
}

static bool is_preview_image(const std::wstring& path) {
    static const wchar_t* exts[] = {
        L".jpg", L".jpeg", L".jpe", L".jfif", L".png", L".apng", L".gif",
        L".bmp", L".webp", L".tif", L".tiff", L".psd", L".psb", L".svg",
        L".avif", L".heic", L".heif", L".ico", L".tga", L".dds", L".jp2",
        L".j2k", L".raw", L".cr2", L".nef", L".dng"
    };
    std::wstring e = ext_of(path);
    for (const wchar_t* x : exts) if (e == x) return true;
    return false;
}

// Ask the shell for a real thumbnail, then letterbox it into a square HICON so
// the tile renderer can keep drawing icons without a second code path.
static HICON image_thumbnail_icon(const std::wstring& path) {
    IShellItemImageFactory* factory = nullptr;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr,
                                           IID_IShellItemImageFactory, (void**)&factory)) || !factory)
        return nullptr;
    SIZE want{ 128, 128 };
    HBITMAP hbm = nullptr;
    HRESULT hr = factory->GetImage(want, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &hbm);
    factory->Release();
    if (FAILED(hr) || !hbm) return nullptr;

    Gdiplus::Bitmap* src = Gdiplus::Bitmap::FromHBITMAP(hbm, nullptr);
    if (!src || src->GetWidth() <= 0 || src->GetHeight() <= 0) {
        if (src) delete src;
        DeleteObject(hbm);
        return nullptr;
    }
    const int side = 128;
    Gdiplus::Bitmap canvas(side, side, PixelFormat32bppARGB);
    HICON icon = nullptr;
    if (canvas.GetLastStatus() == Gdiplus::Ok) {
        Gdiplus::Graphics g(&canvas);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        float sw = (float)src->GetWidth();
        float sh = (float)src->GetHeight();
        float scale = std::min((float)side / sw, (float)side / sh);
        float dw = sw * scale, dh = sh * scale;
        g.DrawImage(src, (float)(side - dw) / 2.0f, (float)(side - dh) / 2.0f, dw, dh);
        if (canvas.GetHICON(&icon) != Gdiplus::Ok) icon = nullptr;
    }
    delete src;
    DeleteObject(hbm);
    return icon;
}

bool is_empty_desktop_point(POINT pt) {
    HWND under = WindowFromPoint(pt);
    wchar_t cls[128]{};
    GetClassNameW(under, cls, 128);
    return std::wstring(cls) == L"SysListView32" || std::wstring(cls) == L"SHELLDLL_DefView" ||
           std::wstring(cls) == L"Progman" || std::wstring(cls) == L"WorkerW";
}

bool is_desktop_icon_point(POINT pt) {
    // When native icons are hidden, cells still exist in Explorer's view, but
    // the user cannot be clicking a visible icon.
    if (!native_icons_visible()) return false;
    HWND lv = find_listview();
    if (!lv) return false;
    POINT client = pt;
    ScreenToClient(lv, &client);
    IFolderView2* fv = desktop_folder_view();
    if (!fv) return false;

    POINT spacing{};
    if (FAILED(fv->GetSpacing(&spacing)) || spacing.x <= 0 || spacing.y <= 0) {
        spacing.x = GetSystemMetrics(SM_CXICONSPACING);
        spacing.y = GetSystemMetrics(SM_CYICONSPACING);
    }
    if (spacing.x <= 0) spacing.x = 76;
    if (spacing.y <= 0) spacing.y = 98;

    bool hit = false;
    IShellItemArray* arr = nullptr;
    if (SUCCEEDED(fv->Items(SVGIO_ALLVIEW, IID_IShellItemArray, (void**)&arr)) && arr) {
        DWORD count = 0;
        arr->GetCount(&count);
        for (DWORD i = 0; i < count && !hit; ++i) {
            IShellItem* item = nullptr;
            if (FAILED(arr->GetItemAt(i, &item)) || !item) continue;
            SFGAOF attrs = 0;
            bool hidden = SUCCEEDED(item->GetAttributes(SFGAO_HIDDEN, &attrs)) &&
                          (attrs & SFGAO_HIDDEN) != 0;
            if (!hidden) {
                PIDLIST_ABSOLUTE pidl = nullptr;
                if (SUCCEEDED(SHGetIDListFromObject(item, &pidl)) && pidl) {
                    POINT pos{};
                    if (SUCCEEDED(fv->GetItemPosition(ILFindLastID(pidl), &pos)) &&
                        client.x >= pos.x && client.x < pos.x + spacing.x &&
                        client.y >= pos.y && client.y < pos.y + spacing.y)
                        hit = true;
                    CoTaskMemFree(pidl);
                }
            }
            item->Release();
        }
        arr->Release();
    }
    fv->Release();
    return hit;
}

bool position_desktop_icons(const std::vector<std::wstring>& paths, POINT screenPoint) {
    if (paths.empty()) return false;
    HWND lv = find_listview();
    POINT client = screenPoint;
    if (lv) ScreenToClient(lv, &client);
    RECT viewRect{ 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (lv) GetClientRect(lv, &viewRect);

    // Explorer sometimes needs a moment to add the moved files to the desktop
    // view. Retry briefly; the actual icon move is not allowed to fail silently
    // just because the shell was still refreshing.
    for (int attempt = 0; attempt < 20; ++attempt) {
        IFolderView2* fv = desktop_folder_view();
        if (!fv) { Sleep(60); continue; }
        IShellItemArray* arr = nullptr;
        if (FAILED(fv->Items(SVGIO_ALLVIEW, IID_IShellItemArray, (void**)&arr)) || !arr) {
            fv->Release();
            Sleep(60);
            continue;
        }

        std::map<std::wstring, PIDLIST_ABSOLUTE> found;
        DWORD count = 0;
        arr->GetCount(&count);
        for (DWORD i = 0; i < count; ++i) {
            IShellItem* item = nullptr;
            if (FAILED(arr->GetItemAt(i, &item)) || !item) continue;
            PWSTR fullPath = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &fullPath)) && fullPath) {
                std::wstring key = lower(fullPath);
                if (!found.count(key)) {
                    PIDLIST_ABSOLUTE pidl = nullptr;
                    if (SUCCEEDED(SHGetIDListFromObject(item, &pidl)) && pidl)
                        found[key] = pidl;
                }
                CoTaskMemFree(fullPath);
            }
            item->Release();
        }
        arr->Release();

        POINT spacing{};
        if (FAILED(fv->GetSpacing(&spacing)) || spacing.x <= 0 || spacing.y <= 0) {
            spacing.x = GetSystemMetrics(SM_CXICONSPACING);
            spacing.y = GetSystemMetrics(SM_CYICONSPACING);
        }
        if (spacing.x <= 0) spacing.x = 80;
        if (spacing.y <= 0) spacing.y = 80;

        int cols = paths.size() <= 1 ? 1 : (paths.size() <= 4 ? 2 : 3);
        int baseX = client.x - spacing.x / 2;
        int baseY = client.y - spacing.y / 2;
        int maxX = std::max((int)viewRect.left, (int)viewRect.right - (int)spacing.x);
        int maxY = std::max((int)viewRect.top, (int)viewRect.bottom - (int)spacing.y);

        std::vector<PIDLIST_ABSOLUTE> owned;
        std::vector<PCUITEMID_CHILD> children;
        std::vector<POINT> points;
        size_t foundCount = 0;
        for (size_t i = 0; i < paths.size(); ++i) {
            auto it = found.find(lower(paths[i]));
            if (it == found.end()) continue;
            owned.push_back(it->second);
            children.push_back(ILFindLastID(it->second));
            int c = (int)i % cols;
            int r = (int)i / cols;
            POINT p{ baseX + c * spacing.x, baseY + r * spacing.y };
            p.x = (LONG)std::clamp((int)p.x, (int)viewRect.left, maxX);
            p.y = (LONG)std::clamp((int)p.y, (int)viewRect.top, maxY);
            points.push_back(p);
            ++foundCount;
        }

        bool positioned = false;
        if (!children.empty()) {
            positioned = SUCCEEDED(fv->SelectAndPositionItems(
                (UINT)children.size(), children.data(), points.data(), SVSI_POSITIONITEM));
        }
        for (PIDLIST_ABSOLUTE p : owned) CoTaskMemFree(p);
        for (const auto& kv : found) {
            if (std::find(owned.begin(), owned.end(), kv.second) == owned.end())
                CoTaskMemFree(kv.second);
        }
        fv->Release();
        if (positioned && foundCount == paths.size()) return true;
        if (foundCount == 0) Sleep(60);
    }
    return false;
}

// ---------------------------------------------------------------------------
// Real shell context menu
// ---------------------------------------------------------------------------
void ShellMenu::release() {
    IContextMenu3* c3 = (IContextMenu3*)cm3;
    IContextMenu* c = (IContextMenu*)cm;
    if (c3 && c3 != (IContextMenu3*)c) c3->Release();
    if (c) c->Release();
    IShellFolder* f = (IShellFolder*)folder;
    if (f) f->Release();
    if (full) CoTaskMemFree(full);
    cm = cm3 = folder = child = full = nullptr;
}

bool ShellMenu::handle(UINT msg, WPARAM wp, LPARAM lp, LRESULT* result) {
    IContextMenu3* c3 = (IContextMenu3*)cm3;
    if (c3) {
        LRESULT r = 0;
        if (SUCCEEDED(c3->HandleMenuMsg2(msg, wp, lp, &r))) {
            if (result) *result = r;
            return true;
        }
    }
    IContextMenu2* c2 = nullptr;
    IContextMenu* c = (IContextMenu*)cm;
    if (c && SUCCEEDED(c->QueryInterface(IID_IContextMenu2, (void**)&c2))) {
        c2->HandleMenuMsg(msg, wp, lp);
        c2->Release();
        return true;
    }
    return false;
}

void ShellMenu::invoke(HWND owner, UINT id) {
    IContextMenu* c = (IContextMenu*)cm;
    if (!c || id < base || id >= base + 1000) return;
    CMINVOKECOMMANDINFOEX ci{};
    ci.cbSize = sizeof(ci);
    ci.fMask = CMIC_MASK_UNICODE | CMIC_MASK_PTINVOKE;
    ci.hwnd = owner;
    ci.lpVerbW = MAKEINTRESOURCEW(id - base);
    ci.lpVerb = MAKEINTRESOURCEA(id - base);
    ci.nShow = SW_SHOWNORMAL;
    GetCursorPos(&ci.ptInvoke);
    c->InvokeCommand((CMINVOKECOMMANDINFO*)&ci);
}

bool ShellMenu::verb_is(UINT id, const wchar_t* verb) const {
    IContextMenu* c = (IContextMenu*)cm;
    if (!c || !verb || id < base || id >= base + 1000) return false;
    wchar_t buf[128]{};
    if (FAILED(c->GetCommandString(id - base, GCS_VERBW, nullptr,
                                   (LPSTR)buf, 127)))
        return false;
    return _wcsicmp(buf, verb) == 0;
}

bool build_shell_menu(HMENU menu, const std::wstring& path, UINT base, ShellMenu& out) {
    out = ShellMenu{};
    out.base = base;
    PIDLIST_ABSOLUTE full = nullptr;
    SFGAOF attrs = 0;
    if (FAILED(SHParseDisplayName(path.c_str(), nullptr, &full, 0, &attrs)) || !full) return false;
    IShellFolder* folder = nullptr;
    PCUITEMID_CHILD child = nullptr;
    if (FAILED(SHBindToParent(full, IID_IShellFolder, (void**)&folder, &child)) || !folder) {
        CoTaskMemFree(full);
        return false;
    }
    IContextMenu* cm = nullptr;
    HRESULT hr = folder->GetUIObjectOf(nullptr, 1, &child, IID_IContextMenu, nullptr, (void**)&cm);
    if (FAILED(hr) || !cm) {
        folder->Release(); CoTaskMemFree(full);
        return false;
    }
    const UINT last = base + 1000;
    hr = cm->QueryContextMenu(menu, 0, base, last, CMF_NORMAL | CMF_EXPLORE);
    if (FAILED(hr)) {
        cm->Release(); folder->Release(); CoTaskMemFree(full);
        return false;
    }
    IContextMenu3* c3 = nullptr;
    if (SUCCEEDED(cm->QueryInterface(IID_IContextMenu3, (void**)&c3)) && c3) out.cm3 = c3;
    else out.cm3 = cm;   // HandleMenuMsg via IContextMenu2 fallback
    out.cm = cm;
    out.folder = folder;
    out.child = (void*)child;
    out.full = full;
    return true;
}

bool build_shell_menu(HMENU menu, const std::vector<std::wstring>& paths, UINT base, ShellMenu& out) {
    if (paths.empty()) return false;
    if (paths.size() == 1) return build_shell_menu(menu, paths[0], base, out);

    out = ShellMenu{};
    out.base = base;
    std::vector<PIDLIST_ABSOLUTE> pidls;
    pidls.reserve(paths.size());
    for (const auto& p : paths) {
        PIDLIST_ABSOLUTE full = nullptr;
        SFGAOF attrs = 0;
        if (SUCCEEDED(SHParseDisplayName(p.c_str(), nullptr, &full, 0, &attrs)) && full)
            pidls.push_back(full);
    }
    if (pidls.empty()) return false;

    IShellItemArray* items = nullptr;
    HRESULT hr = SHCreateShellItemArrayFromIDLists((UINT)pidls.size(),
        (PCIDLIST_ABSOLUTE_ARRAY)pidls.data(), &items);
    IContextMenu* cm = nullptr;
    if (SUCCEEDED(hr) && items)
        hr = items->BindToHandler(nullptr, BHID_SFUIObject, IID_IContextMenu, (void**)&cm);
    if (FAILED(hr) || !cm) {
        if (cm) cm->Release();
        if (items) items->Release();
        for (auto p : pidls) ILFree(p);
        return false;
    }

    hr = cm->QueryContextMenu(menu, 0, base, base + 1000, CMF_NORMAL | CMF_EXPLORE);
    if (FAILED(hr)) {
        cm->Release();
        items->Release();
        for (auto p : pidls) ILFree(p);
        return false;
    }
    IContextMenu3* c3 = nullptr;
    if (SUCCEEDED(cm->QueryInterface(IID_IContextMenu3, (void**)&c3)) && c3) out.cm3 = c3;
    else out.cm3 = cm;
    out.cm = cm;
    if (items) items->Release();
    for (auto p : pidls) ILFree(p);
    return true;
}

bool build_desktop_menu(HMENU menu, UINT base, ShellMenu& out) {
    out = ShellMenu{};
    out.base = base;
    IShellFolder* desktop = nullptr;
    if (FAILED(SHGetDesktopFolder(&desktop)) || !desktop) return false;
    IContextMenu* cm = nullptr;
    HRESULT hr = desktop->CreateViewObject(nullptr, IID_IContextMenu, (void**)&cm);
    desktop->Release();
    if (FAILED(hr) || !cm) return false;
    hr = cm->QueryContextMenu(menu, 0, base, base + 1000, CMF_NORMAL | CMF_EXPLORE);
    if (FAILED(hr)) { cm->Release(); return false; }
    IContextMenu3* c3 = nullptr;
    if (SUCCEEDED(cm->QueryInterface(IID_IContextMenu3, (void**)&c3)) && c3) out.cm3 = c3;
    else out.cm3 = cm;
    out.cm = cm;
    return true;
}

HICON small_icon_for(const std::wstring& path) {
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON))
        return sfi.hIcon;
    return nullptr;
}

bool auto_start_enabled() {
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS)
        return false;
    wchar_t buf[MAX_PATH]{};
    DWORD sz = sizeof(buf), type = 0;
    LONG r = RegQueryValueExW(k, L"DesktopButler", nullptr, &type, (BYTE*)buf, &sz);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

void set_auto_start(bool on) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS)
        return;
    if (on) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\"";
        RegSetValueExW(k, L"DesktopButler", 0, REG_SZ, (const BYTE*)cmd.c_str(),
                       (DWORD)((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(k, L"DesktopButler");
    }
    RegCloseKey(k);
}

static void reg_set_sz(HKEY key, const wchar_t* name, const std::wstring& value) {
    RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(),
                   (DWORD)((value.size() + 1) * sizeof(wchar_t)));
}

static void add_desktop_verb(HKEY shell, const wchar_t* keyName,
                             const wchar_t* label, const std::wstring& command) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(shell, keyName, 0, nullptr, 0, KEY_WRITE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS)
        return;
    reg_set_sz(key, L"MUIVerb", label);
    HKEY cmd = nullptr;
    if (RegCreateKeyExW(key, L"command", 0, nullptr, 0, KEY_WRITE, nullptr,
                        &cmd, nullptr) == ERROR_SUCCESS) {
        reg_set_sz(cmd, nullptr, command);
        RegCloseKey(cmd);
    }
    RegCloseKey(key);
}

void register_desktop_context_menu() {
    wchar_t exe[32768]{};
    GetModuleFileNameW(nullptr, exe, 32768);
    std::wstring exePath = exe;
    std::wstring icon = L"\"" + exePath + L"\",0";

    // Ensure the intermediate keys exist; HKCU\Software\Classes exists by
    // default on all modern Windows versions.
    HKEY base = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,
            L"Software\\Classes\\DesktopBackground", 0, nullptr, 0, KEY_WRITE,
            nullptr, &base, nullptr) != ERROR_SUCCESS)
        return;
    RegCloseKey(base);
    if (RegCreateKeyExW(HKEY_CURRENT_USER,
            L"Software\\Classes\\DesktopBackground\\Shell", 0, nullptr, 0, KEY_WRITE,
            nullptr, &base, nullptr) != ERROR_SUCCESS)
        return;
    RegCloseKey(base);

    HKEY menu = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER,
            L"Software\\Classes\\DesktopBackground\\Shell\\XiaoUDesk", 0, nullptr, 0,
            KEY_WRITE, nullptr, &menu, nullptr) != ERROR_SUCCESS)
        return;
    reg_set_sz(menu, nullptr, L"XiaoU Desk");
    reg_set_sz(menu, L"MUIVerb", L"XiaoU Desk");
    reg_set_sz(menu, L"SubCommands", L"");
    reg_set_sz(menu, L"Icon", icon);
    reg_set_sz(menu, L"Position", L"Top");

    HKEY shell = nullptr;
    if (RegCreateKeyExW(menu, L"shell", 0, nullptr, 0, KEY_WRITE, nullptr,
                        &shell, nullptr) == ERROR_SUCCESS) {
        add_desktop_verb(shell, L"01show", L"打开 XiaoU Desk",
                         L"\"" + exePath + L"\" /show");
        add_desktop_verb(shell, L"02settings", L"打开设置…",
                         L"\"" + exePath + L"\" /settings");
        add_desktop_verb(shell, L"03collect", L"收纳桌面项目到软件",
                         L"\"" + exePath + L"\" /collect");
        add_desktop_verb(shell, L"04library", L"打开收纳库",
                         L"\"" + exePath + L"\" /library");
        add_desktop_verb(shell, L"05restore", L"全部移出到桌面…",
                         L"\"" + exePath + L"\" /restore");
        RegCloseKey(shell);
    }
    RegCloseKey(menu);
}

} // namespace desk

#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <string>
#include <vector>

namespace desk {

// Convert UTF-8 <-> UTF-16.
std::wstring utf8_to_wide(const std::string& s);
std::string wide_to_utf8(const std::wstring& s);

// Real files and folders on the desktop (user + public), sorted by name.
// Hidden/system shell entries and desktop.ini are skipped.
std::vector<std::wstring> enum_desktop_files();
// Same enumeration for one specific desktop root (used for custom libraries).
std::vector<std::wstring> enum_desktop_files_in(const std::wstring& dir);

// Short display label for a path (extension stripped).
std::wstring display_name(const std::wstring& path);

// Evidence string used by the classifier: display name + .lnk target + .url URL.
// Lets Steam/Epic/WeChat/Office shortcuts be recognised even when the label is generic.
std::wstring classify_evidence(const std::wstring& path);

// Cached HICON for a file / shortcut, 48x48 when available. Do not destroy.
HICON icon_for(const std::wstring& path);

// Launch a shortcut or file with the shell's default verb.
bool launch(const std::wstring& path);

// Open the folder that contains the file and select it.
void reveal(const std::wstring& path);

// Hide / show native desktop icons (toggles Explorer's own state, no restart).
void set_native_icons_visible(bool visible);
bool native_icons_visible();

// Position the desktop icons for the given files at a screen point (the icons
// are centered on that point). Used when the user drags an item out of a frame
// onto the desktop so Explorer does not restore its old desktop position.
bool position_desktop_icons(const std::vector<std::wstring>& paths, POINT screenPoint);

// Screen point is over the bare desktop (used for double-click pure mode).
bool is_empty_desktop_point(POINT pt);
bool is_desktop_icon_point(POINT pt);

// Real Windows shell context menu for a file, merged into an existing popup menu.
// Commands occupy ids [base, base+1000). Forward menu messages through handle().
struct ShellMenu {
    void* cm = nullptr;      // IContextMenu*
    void* cm3 = nullptr;     // IContextMenu3* (may equal cm)
    void* folder = nullptr;  // IShellFolder*
    void* child = nullptr;   // LPCITEMID_CHILD
    void* full = nullptr;    // PIDLIST_ABSOLUTE
    UINT base = 0;
    void release();
    bool handle(UINT msg, WPARAM wp, LPARAM lp, LRESULT* result);
    void invoke(HWND owner, UINT id);
    // True when a Shell menu id maps to the given verb (for example
    // "opencontaining" = "打开文件所在的位置").
    bool verb_is(UINT id, const wchar_t* verb) const;
};

bool build_shell_menu(HMENU menu, const std::wstring& path, UINT base, ShellMenu& out);
// Multi-selection shell menu. Uses the Shell item array so the same menu applies
// to every selected item (Open / Cut / Copy / Delete / Properties / extensions).
bool build_shell_menu(HMENU menu, const std::vector<std::wstring>& paths, UINT base, ShellMenu& out);
// Desktop/folder-background shell menu ("New", "View", "Refresh", "Paste"...).
bool build_desktop_menu(HMENU menu, UINT base, ShellMenu& out);

// Small (16x16) system icon for a path, for menu bitmaps. Caller destroys.
HICON small_icon_for(const std::wstring& path);

// Set/unset "run at logon" (HKCU\...\Run).
bool auto_start_enabled();
void set_auto_start(bool on);

// Register the "XiaoU Desk" submenu on the desktop background context menu
// (HKCU\Software\Classes\DesktopBackground\Shell). The commands use the app's
// /show, /settings, /collect, /library and /restore switches.
void register_desktop_context_menu();

} // namespace desk

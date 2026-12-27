#include "settings.hpp"
#include "desktop.hpp"
#include "ui.hpp"
#include "xui.hpp"
#include "resource.h"
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace settings {
namespace {

using namespace Gdiplus;

const wchar_t* CLASS_SETTINGS = L"DesktopButlerNativeSettings";

// --- pages ---------------------------------------------------------------
enum {
    PAGE_APPEARANCE = 0,
    PAGE_GROUPS,
    PAGE_GENERAL,
    PAGE_SPONSOR,
    PAGE_ABOUT,
    PAGE_CREATOR,
    PAGE_COUNT
};

const wchar_t* PAGE_TITLE[PAGE_COUNT] = {
    L"外观", L"分类规则", L"常规", L"赞助支持", L"关于", L"创作者"
};
const wchar_t* PAGE_SUB[PAGE_COUNT] = {
    L"主题、颜色、透明度与网格，都在这里调整",
    L"分组与关键词决定图标会被放进哪个收纳框",
    L"启动行为、桌面图标与配置文件",
    L"让这个小工具走得更远",
    L"版本、技术与许可信息",
    L"关于这个项目背后的故事"
};
const wchar_t* NAV_BADGE[PAGE_COUNT] = {
    L"\u5916", L"\u7c7b", L"\u5e38", L"\u8d5e", L"\u5173", L"\u521b"
};

// --- palette ------------------------------------------------------------
const DWORD C_ACCENT   = 0x4C8BF6;
const DWORD C_TEXT     = 0x1E293B;
const DWORD C_SUB      = 0x6B7A90;
const DWORD C_BORDER   = 0xE3E9F3;
const DWORD C_BG_TOP   = 0xF7F9FD;
const DWORD C_BG_BOT   = 0xEDF2FA;
const DWORD C_NAV_TOP  = 0x1C2638;
const DWORD C_NAV_BOT  = 0x111826;
const DWORD C_CARD     = 0xFFFFFF;

// --- geometry ------------------------------------------------------------
const int W = 900, H = 620;
const int NAV_W = 200;
const int CARD_X = 208, CARD_Y = 96, CARD_W = 668, CARD_H = 444;
const int CONTENT_X = 228;          // card inner left
const int CONTENT_R = 856;          // card inner right
const int NAV_Y0 = 108, NAV_STEP = 46, NAV_ITEM_H = 42;

// --- control ids ---------------------------------------------------------
enum {
    IDC_FRAME_CB = 2101, IDC_APPLY_ALL = 2102,
    IDC_THEME_CB = 2103, IDC_COLOR_BTN = 2104,
    IDC_OPACITY = 2105, IDC_OP_LABEL = 2106,
    IDC_ICON_CB = 2107, IDC_COLS_ED = 2108, IDC_ROWS_ED = 2109,
    IDC_GROUP_LB = 2110, IDC_GROUP_NEW = 2111, IDC_GROUP_DEL = 2112,
    IDC_GROUP_NAME = 2113, IDC_KEYWORDS = 2114, IDC_CLASSIFY = 2115,
    IDC_HIDE_NATIVE = 2116, IDC_AUTOSTART = 2117,
    IDC_OK = 2118, IDC_CANCEL = 2119, IDC_APPLY = 2120,
    IDC_OPEN_CONFIG = 2130, IDC_OPEN_HELP = 2131,
    IDC_SPONSOR_README = 2132, IDC_SPONSOR_COPY = 2133,
    IDC_ABOUT_CONFIG = 2134, IDC_OPEN_SOURCE = 2135,
    IDC_SNAP = 2136, IDC_ANIM = 2137,
    IDC_AI_ENABLED = 2138, IDC_AI_ENDPOINT = 2139, IDC_AI_MODEL = 2140,
    IDC_AI_KEY = 2141, IDC_AI_TEST = 2142,
    IDC_SCALE_CB = 2143, IDC_DESKTOP_ONLY = 2144,
    IDC_RULES_EXPORT = 2145, IDC_RULES_IMPORT = 2146, IDC_RULES_RESET = 2147,
    IDC_AUTO_INGEST = 2148
};
const UINT_PTR IDT_HOVER = 78;   // polls the cursor so hover never flickers
const UINT_PTR IDT_ANIM = 79;    // 16 ms tick for page / hover transitions
const float PAGE_ANIM_MS = 190.0f;
const float PAGE_SLIDE_PX = 16.0f;

AppConfig* gCfg = nullptr;
Hooks gHooks;
HINSTANCE gInst = nullptr;
HWND gDlg = nullptr;
int gFrame = 0;
int gGroup = 0;
int gPage = PAGE_APPEARANCE;
int gBuildPage = PAGE_APPEARANCE;
int gNavHover = -1, gNavDown = -1;
HWND gBtnHover = nullptr;
HFONT gFont = nullptr;
HBRUSH gWhiteBrush = nullptr;
HBRUSH gFieldBrush = nullptr;
std::wstring gOrigName;
struct CtlInfo {
    int id;
    int page;        // page index, or -1 for always-visible footer
    POINT base;      // resting position in the dialog client area
};
std::vector<CtlInfo> gCtlPage;
bool gAnimTimerOn = false;
bool gPageAnimActive = false;
int gPageAnimFrom = PAGE_APPEARANCE;
DWORD gPageAnimT0 = 0;
int gPageOffset = 0;
float gNavHoverAnim[PAGE_COUNT] = {};

// --- small drawing helpers -----------------------------------------------
Color col(DWORD rgb, BYTE a = 255) {
    return Color(a, (BYTE)((rgb >> 16) & 0xFF), (BYTE)((rgb >> 8) & 0xFF), (BYTE)(rgb & 0xFF));
}

void rounded(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w, h) / 2);
    p.AddArc(x, y, 2 * r, 2 * r, 180, 90);
    p.AddArc(x + w - 2 * r, y, 2 * r, 2 * r, 270, 90);
    p.AddArc(x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90);
    p.AddArc(x, y + h - 2 * r, 2 * r, 2 * r, 90, 90);
    p.CloseFigure();
}

void rr(Graphics& g, REAL x, REAL y, REAL w, REAL h, REAL r, Color c) {
    GraphicsPath p; rounded(p, x, y, w, h, r);
    SolidBrush b(c); g.FillPath(&b, &p);
}
void rr_line(Graphics& g, REAL x, REAL y, REAL w, REAL h, REAL r, Color c, REAL width = 1.0f) {
    GraphicsPath p; rounded(p, x, y, w, h, r);
    Pen pen(c, width); g.DrawPath(&pen, &p);
}
void ln(Graphics& g, REAL x1, REAL y1, REAL x2, REAL y2, DWORD rgb, BYTE a = 255, REAL width = 1.0f) {
    Pen pen(col(rgb, a), width);
    g.DrawLine(&pen, x1, y1, x2, y2);
}

void txt(Graphics& g, const std::wstring& s, REAL x, REAL y, REAL w, REAL h,
         REAL size, bool bold, DWORD rgb, StringAlignment align = StringAlignmentNear,
         bool noWrap = false, BYTE alpha = 255) {
    if (s.empty()) return;
    Font f(L"Microsoft YaHei UI", size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush b(col(rgb, alpha));
    StringFormat sf;
    sf.SetAlignment(align);
    sf.SetLineAlignment(StringAlignmentNear);
    if (noWrap) {
        sf.SetFormatFlags(StringFormatFlagsNoWrap);
        sf.SetTrimming(StringTrimmingEllipsisCharacter);
    }
    g.DrawString(s.c_str(), (INT)s.size(), &f, RectF(x, y, w, h), &sf, &b);
}
void badge(Graphics& g, const std::wstring& s, REAL x, REAL y,
           REAL w, REAL h, REAL r, Color bg, REAL size) {
    rr(g, x, y, w, h, r, bg);
    Font f(L"Microsoft YaHei UI", size, FontStyleBold, UnitPixel);
    SolidBrush b(col(0xFFFFFF));
    StringFormat sf;
    sf.SetAlignment(StringAlignmentCenter);
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(s.c_str(), (INT)s.size(), &f, RectF(x, y, w, h), &sf, &b);
}
void section(Graphics& g, REAL y, const std::wstring& name) {
    rr(g, CONTENT_X, y + 3, 3, 15, 2, col(C_ACCENT));
    txt(g, name, CONTENT_X + 12, y, 400, 22, 11.5f, true, C_TEXT);
}
void hint(Graphics& g, REAL y, const std::wstring& s) {
    txt(g, s, CONTENT_X, y, (REAL)(CONTENT_R - CONTENT_X), 22, 9.5f, false, C_SUB,
        StringAlignmentNear, true);
}

void minicard(Graphics& g, REAL x, REAL y, REAL w, REAL h,
              const wchar_t* icon, const wchar_t* title,
              const std::vector<std::wstring>& lines) {
    rr(g, x, y, w, h, 11, Color(255, 244, 248, 255));
    rr_line(g, x + 0.5f, y + 0.5f, w - 1, h - 1, 11, col(C_BORDER), 1.0f);
    badge(g, icon, x + 14, y + 12, 22, 22, 6, col(C_ACCENT), 10.0f);
    txt(g, title, x + 40, y + 13, w - 50, 20, 10.5f, true, C_TEXT);
    REAL ly = y + 38;
    for (const auto& s : lines) {
        txt(g, s, x + 16, ly, w - 30, 18, 9.0f, false, C_SUB, StringAlignmentNear, true);
        ly += 17;
    }
}

void info_row(Graphics& g, REAL y, const wchar_t* k, const wchar_t* v) {
    txt(g, k, CONTENT_X, y, 92, 20, 9.5f, false, C_SUB);
    txt(g, v, CONTENT_X + 98, y, 520, 20, 10.5f, false, C_TEXT, StringAlignmentNear, true);
    ln(g, CONTENT_X, y + 23, CONTENT_R, y + 23, C_BORDER, 170);
}

// --- control helpers ----------------------------------------------------
HWND ctl(const wchar_t* cls, const wchar_t* text_, DWORD style,
         int x, int y, int w, int h, int id) {
    if (id == 0) id = 5000 + (int)gCtlPage.size();   // unique id for plain labels
    HWND c = CreateWindowExW(0, cls, text_, WS_CHILD | WS_VISIBLE | style,
        x, y, w, h, gDlg, (HMENU)(INT_PTR)id, gInst, nullptr);
    if (c && gFont) SendMessageW(c, WM_SETFONT, (WPARAM)gFont, TRUE);
    if (c) {
        if (cls && (wcscmp(cls, L"EDIT") == 0 || wcscmp(cls, L"COMBOBOX") == 0 ||
                    wcscmp(cls, L"LISTBOX") == 0))
            xui::style_edit(c);
        gCtlPage.push_back({ id, gBuildPage, { x, y } });
        ShowWindow(c, (gBuildPage == -1 || gBuildPage == PAGE_APPEARANCE) ? SW_SHOW : SW_HIDE);
    }
    return c;
}
HWND C(int id) { return GetDlgItem(gDlg, id); }
HWND label(const wchar_t* text_, int x, int y, int w, int h = 22, int id = 0) {
    return ctl(L"STATIC", text_, SS_LEFT | SS_CENTERIMAGE, x, y, w, h, id);
}
HWND button(const wchar_t* text_, int x, int y, int w, int h, int id, bool primary = false) {
    (void)primary;
    return ctl(L"BUTTON", text_, BS_OWNERDRAW | WS_TABSTOP, x, y, w, h, id);
}
HWND checkbox(const wchar_t* text_, int x, int y, int w, int h, int id) {
    HWND c = xui::checkbox(gDlg, id, text_, x, y, w, h);
    if (c) {
        gCtlPage.push_back({ id, gBuildPage, { x, y } });
        ShowWindow(c, (gBuildPage == -1 || gBuildPage == PAGE_APPEARANCE) ? SW_SHOW : SW_HIDE);
    }
    return c;
}

int sel(HWND c) { return (int)SendMessageW(c, CB_GETCURSEL, 0, 0); }
std::wstring text(HWND c) {
    wchar_t b[1024]{}; GetWindowTextW(c, b, 1024); return b;
}
bool checked(int id) { return xui::checked(C(id)); }

const wchar_t* btn_text(int id) {
    switch (id) {
    case IDC_OK: return L"确定";
    case IDC_CANCEL: return L"取消";
    case IDC_APPLY: return L"应用";
    case IDC_COLOR_BTN: return L"自定义颜色";
    case IDC_GROUP_NEW: return L"＋ 新建";
    case IDC_GROUP_DEL: return L"－ 删除";
    case IDC_CLASSIFY: return L"按规则重新分类";
    case IDC_RULES_EXPORT: return L"导出规则";
    case IDC_RULES_IMPORT: return L"导入规则";
    case IDC_RULES_RESET: return L"恢复默认";
    case IDC_OPEN_CONFIG: return L"打开配置目录";
    case IDC_OPEN_HELP: return L"查看使用说明";
    case IDC_SPONSOR_README: return L"查看项目说明";
    case IDC_SPONSOR_COPY: return L"复制分享文案";
    case IDC_ABOUT_CONFIG: return L"打开配置目录";
    case IDC_OPEN_SOURCE: return L"打开源码目录";
    case IDC_AI_TEST: return L"测试接口";
    }
    return L"";
}
bool is_primary(int id) {
    return id == IDC_OK || id == IDC_CLASSIFY || id == IDC_SPONSOR_README;
}
bool is_owner_button(int id) {
    return (id >= IDC_COLOR_BTN && id <= IDC_OPEN_SOURCE) || id == IDC_AI_TEST;
}

void fill_frame_combo() {
    HWND cb = C(IDC_FRAME_CB);
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < gCfg->frames.size(); ++i) {
        wchar_t b[160];
        std::wstring n = L"空框";
        const auto& tabs = gCfg->frames[i].tabs;
        if (!tabs.empty() && tabs[0] >= 0 && tabs[0] < (int)gCfg->groups.size())
            n = desk::utf8_to_wide(gCfg->groups[tabs[0]].name);
        swprintf(b, 160, L"框 %d · %ls (%d 个分类)", (int)i + 1, n.c_str(), (int)tabs.size());
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)b);
    }
    if (gFrame < 0 || gFrame >= (int)gCfg->frames.size()) gFrame = 0;
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)gFrame, 0);
}

void fill_group_list() {
    HWND lb = C(IDC_GROUP_LB);
    SendMessageW(lb, LB_RESETCONTENT, 0, 0);
    for (const auto& g : gCfg->groups)
        SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)desk::utf8_to_wide(g.name).c_str());
    if (gGroup < 0 || gGroup >= (int)gCfg->groups.size()) gGroup = 0;
    SendMessageW(lb, LB_SETCURSEL, (WPARAM)gGroup, 0);
}

void show_frame_fields() {
    if (!gCfg || gFrame < 0 || gFrame >= (int)gCfg->frames.size()) return;
    const FrameCfg& f = gCfg->frames[gFrame];
    SendMessageW(C(IDC_THEME_CB), CB_SETCURSEL,
                 (WPARAM)(f.use_custom ? ui::theme_count() - 1 : f.theme), 0);
    wchar_t b[32];
    swprintf(b, 32, L"%d", f.cols);
    SetWindowTextW(C(IDC_COLS_ED), b);
    swprintf(b, 32, L"%d", f.rows);
    SetWindowTextW(C(IDC_ROWS_ED), b);
    SendMessageW(C(IDC_OPACITY), TBM_SETPOS, TRUE, f.opacity);
    swprintf(b, 32, L"%d%%", f.opacity);
    SetWindowTextW(C(IDC_OP_LABEL), b);
    int sizes[] = { 32, 40, 48, 56, 64 };
    int si = 2;
    for (int i = 0; i < 5; ++i) if (sizes[i] == gCfg->settings.icon_size) si = i;
    SendMessageW(C(IDC_ICON_CB), CB_SETCURSEL, si, 0);
}

void show_group_fields() {
    if (!gCfg || gGroup < 0 || gGroup >= (int)gCfg->groups.size()) return;
    const DeskGroup& g = gCfg->groups[gGroup];
    SetWindowTextW(C(IDC_GROUP_NAME), desk::utf8_to_wide(g.name).c_str());
    std::wstring kw;
    for (size_t i = 0; i < g.keywords.size(); ++i) {
        if (i) kw += L", ";
        kw += desk::utf8_to_wide(g.keywords[i]);
    }
    SetWindowTextW(C(IDC_KEYWORDS), kw.c_str());
    gOrigName = desk::utf8_to_wide(g.name);
}

void commit_group_fields() {
    if (!gCfg || gGroup < 0 || gGroup >= (int)gCfg->groups.size()) return;
    DeskGroup& g = gCfg->groups[gGroup];
    g.name = desk::wide_to_utf8(text(C(IDC_GROUP_NAME)));
    if (g.name.empty()) g.name = "分组";
    std::wstring kw = text(C(IDC_KEYWORDS));
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= kw.size()) {
        size_t e = kw.find_first_of(L",，;；", start);
        if (e == std::wstring::npos) e = kw.size();
        std::wstring part = kw.substr(start, e - start);
        size_t a = part.find_first_not_of(L" \t");
        size_t z = part.find_last_not_of(L" \t");
        if (a != std::wstring::npos) out.push_back(desk::wide_to_utf8(part.substr(a, z - a + 1)));
        if (e == kw.size()) break;
        start = e + 1;
    }
    g.keywords = std::move(out);
}

void apply_frame_fields(bool all) {
    if (!gCfg) return;
    int theme = sel(C(IDC_THEME_CB));
    int opacity = (int)SendMessageW(C(IDC_OPACITY), TBM_GETPOS, 0, 0);
    int cols = _wtoi(text(C(IDC_COLS_ED)).c_str());
    int rows = _wtoi(text(C(IDC_ROWS_ED)).c_str());
    cols = std::clamp(cols ? cols : 4, 1, 10);
    rows = std::clamp(rows ? rows : 4, 1, 12);
    int sizes[] = { 32, 40, 48, 56, 64 };
    int si = sel(C(IDC_ICON_CB));
    gCfg->settings.icon_size = sizes[(si >= 0 && si < 5) ? si : 2];
    ui::set_icon_size(gCfg->settings.icon_size);
    bool custom = (theme == ui::theme_count() - 1);
    for (size_t i = 0; i < gCfg->frames.size(); ++i) {
        if (!all && (int)i != gFrame) continue;
        FrameCfg& f = gCfg->frames[i];
        f.theme = custom ? 0 : theme;
        f.use_custom = custom;
        f.opacity = opacity;
        if (f.cols != cols || f.rows != rows) f.auto_rows = false;
        f.cols = cols;
        f.rows = rows;
    }
}

static const int kScales[] = { 70, 80, 90, 100, 110, 120, 130 };

void show_global_fields() {
    if (!gCfg) return;
    int si = 3;
    for (int i = 0; i < 7; ++i) if (kScales[i] == gCfg->settings.frame_scale) si = i;
    SendMessageW(C(IDC_SCALE_CB), CB_SETCURSEL, (WPARAM)si, 0);
    xui::set_check(C(IDC_DESKTOP_ONLY), gCfg->settings.desktop_only);
    xui::set_check(C(IDC_AUTO_INGEST), gCfg->settings.auto_ingest_desktop);
}

void apply_global() {
    if (!gCfg) return;
    int si = sel(C(IDC_SCALE_CB));
    gCfg->settings.frame_scale = kScales[(si >= 0 && si < 7) ? si : 3];
    gCfg->settings.desktop_only = checked(IDC_DESKTOP_ONLY);
    ui::set_scale(gCfg->settings.frame_scale / 100.0f);
    bool hide = checked(IDC_HIDE_NATIVE);
    bool autoStart = checked(IDC_AUTOSTART);
    gCfg->settings.hide_native_icons = hide;
    gCfg->settings.auto_start = autoStart;
    gCfg->settings.snap_enabled = checked(IDC_SNAP);
    gCfg->settings.animations = checked(IDC_ANIM);
    gCfg->settings.auto_ingest_desktop = checked(IDC_AUTO_INGEST);
    gCfg->ai.enabled = checked(IDC_AI_ENABLED);
    gCfg->ai.endpoint = desk::wide_to_utf8(text(C(IDC_AI_ENDPOINT)));
    gCfg->ai.model = desk::wide_to_utf8(text(C(IDC_AI_MODEL)));
    gCfg->ai.api_key = desk::wide_to_utf8(text(C(IDC_AI_KEY)));
    if (gCfg->ai.endpoint.empty())
        gCfg->ai.endpoint = "https://api.openai.com/v1/chat/completions";
    if (gCfg->ai.model.empty()) gCfg->ai.model = "gpt-4o-mini";
    desk::set_auto_start(autoStart);
    if (gHooks.on_global) gHooks.on_global();
}

void pick_color() {
    if (!gCfg || gFrame < 0 || gFrame >= (int)gCfg->frames.size()) return;
    COLORREF acr[16]{};
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = gDlg;
    cc.lpCustColors = acr;
    cc.rgbResult = RGB((gCfg->frames[gFrame].custom_color >> 16) & 0xFF,
                       (gCfg->frames[gFrame].custom_color >> 8) & 0xFF,
                       gCfg->frames[gFrame].custom_color & 0xFF);
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&cc)) return;
    DWORD rgb = ((DWORD)GetRValue(cc.rgbResult) << 16) |
                ((DWORD)GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult);
    bool all = checked(IDC_APPLY_ALL);
    for (size_t i = 0; i < gCfg->frames.size(); ++i) {
        if (!all && (int)i != gFrame) continue;
        gCfg->frames[i].custom_color = rgb;
        gCfg->frames[i].use_custom = true;
    }
    ui::set_custom_color(rgb);
    SendMessageW(C(IDC_THEME_CB), CB_SETCURSEL, ui::theme_count() - 1, 0);
    save_config(*gCfg);
    if (gHooks.on_apply) gHooks.on_apply();
}

// --- commands for the new info pages ------------------------------------
std::wstring exe_dir() {
    wchar_t p[MAX_PATH]{};
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    std::wstring s(p);
    size_t k = s.find_last_of(L"\\/");
    return k == std::wstring::npos ? L"." : s.substr(0, k);
}
void open_path(const std::wstring& p) {
    ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
void open_readme() {
    std::wstring p = exe_dir() + L"\\README.md";
    if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) {
        open_path(exe_dir());
        MessageBoxW(gDlg, L"未找到 README.md，已打开程序目录。", L"提示", MB_OK | MB_ICONINFORMATION);
    } else open_path(p);
}
void open_config_dir() {
    std::wstring p = desk::utf8_to_wide(config_path());
    size_t k = p.find_last_of(L"\\/");
    if (k != std::wstring::npos) p = p.substr(0, k);
    open_path(p);
}
void copy_share_text() {
    const std::wstring s =
        L"XiaoU Desk · 小U桌面 —— 原生 Win32 桌面收纳框\n"
        L"把桌面项目真实移入软件收纳库，再用亚克力玻璃框显示；纯 C++ 编写，单文件绿色运行。\n"
        L"默认按 聊天 / 游戏 / 文件夹 / 文档 / 图片 / 其他文件 分类；\n"
        L"分类规则可导出为 JSON 分享给别人，导入即可复用。\n"
        L"by XiaoU Studio · MIT License";
    if (!OpenClipboard(gDlg)) return;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t));
    if (h) {
        wchar_t* dst = (wchar_t*)GlobalLock(h);
        if (dst) { memcpy(dst, s.c_str(), (s.size() + 1) * sizeof(wchar_t)); GlobalUnlock(h); }
        SetClipboardData(CF_UNICODETEXT, h);
    }
    CloseClipboard();
    MessageBoxW(gDlg, L"分享文案已复制到剪贴板。", L"已复制", MB_OK | MB_ICONINFORMATION);
}

std::wstring pick_rules_file(bool save) {
    wchar_t path[32768]{};
    if (save) lstrcpynW(path, L"XiaoU Desk 分类规则.json", 32768);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = gDlg;
    ofn.lpstrFilter = L"分类规则 (*.json)\0*.json\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = 32768;
    ofn.lpstrTitle = save ? L"导出分类规则" : L"导入分类规则";
    ofn.lpstrDefExt = L"json";
    ofn.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn)) return path;
    return {};
}

// --- page switching ------------------------------------------------------
void apply_page_offset(int off) {
    if (!gDlg || gPage < 0 || gPage >= PAGE_COUNT) return;
    for (const auto& e : gCtlPage) {
        if (e.page != gPage) continue;   // footer (-1) and other pages stay put
        HWND c = GetDlgItem(gDlg, e.id);
        if (!c) continue;
        SetWindowPos(c, nullptr, e.base.x + off, e.base.y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

float page_anim_ease(float p) {
    p = std::clamp(p, 0.0f, 1.0f);
    float q = 1.0f - p;
    return 1.0f - q * q * q;
}

int page_offset_at(DWORD now) {
    float p = std::clamp((float)(now - gPageAnimT0) / PAGE_ANIM_MS, 0.0f, 1.0f);
    int dir = (gPage > gPageAnimFrom) ? 1 : -1;
    return (int)std::lround((float)dir * PAGE_SLIDE_PX * (1.0f - page_anim_ease(p)));
}

void ensure_anim_timer() {
    if (!gAnimTimerOn && gDlg) {
        SetTimer(gDlg, IDT_ANIM, 16, nullptr);
        gAnimTimerOn = true;
    }
}

void invalidate_page_area(HWND hwnd) {
    RECT ar{ 0, 0, W, CARD_Y + CARD_H + 4 };
    InvalidateRect(hwnd, &ar, FALSE);
    RECT nr{ 10, NAV_Y0 - 4, 190, NAV_Y0 + PAGE_COUNT * NAV_STEP + 4 };
    InvalidateRect(hwnd, &nr, FALSE);
}

void finish_page_anim() {
    if (!gPageAnimActive) return;
    apply_page_offset(0);
    gPageAnimActive = false;
    gPageOffset = 0;
}

bool nav_hover_busy() {
    for (int i = 0; i < PAGE_COUNT; ++i) {
        float target = (i == gNavHover && i != gPage) ? 1.0f : 0.0f;
        if (std::fabs(gNavHoverAnim[i] - target) > 0.002f) return true;
    }
    return false;
}

void settings_anim_tick(HWND hwnd) {
    if (gCfg && !gCfg->settings.animations) {
        bool hadPage = gPageAnimActive;
        finish_page_anim();
        for (int i = 0; i < PAGE_COUNT; ++i)
            gNavHoverAnim[i] = (i == gNavHover && i != gPage) ? 1.0f : 0.0f;
        if (hadPage) {
            RECT ar{ 0, 0, W, CARD_Y + CARD_H + 4 };
            InvalidateRect(hwnd, &ar, FALSE);
        }
        if (gAnimTimerOn) {
            KillTimer(hwnd, IDT_ANIM);
            gAnimTimerOn = false;
        }
        return;
    }
    DWORD now = GetTickCount();
    bool pageChanged = false;
    if (gPageAnimActive) {
        if (now - gPageAnimT0 >= (DWORD)PAGE_ANIM_MS) {
            finish_page_anim();
            pageChanged = true;
        } else {
            int off = page_offset_at(now);
            if (off != gPageOffset) {
                gPageOffset = off;
                apply_page_offset(off);
                pageChanged = true;
            }
        }
    }
    bool navChanged = false;
    for (int i = 0; i < PAGE_COUNT; ++i) {
        float target = (i == gNavHover && i != gPage) ? 1.0f : 0.0f;
        float v = gNavHoverAnim[i];
        float nv = v + (target - v) * 0.34f;
        if (std::fabs(target - nv) < 0.004f) nv = target;
        if (std::fabs(nv - v) > 0.0005f) {
            gNavHoverAnim[i] = nv;
            navChanged = true;
        }
    }
    if (pageChanged) {
        RECT ar{ 0, 0, W, CARD_Y + CARD_H + 4 };
        InvalidateRect(hwnd, &ar, FALSE);
    }
    if (navChanged) {
        RECT navRect{ 10, NAV_Y0 - 4, 190, NAV_Y0 + PAGE_COUNT * NAV_STEP + 4 };
        InvalidateRect(hwnd, &navRect, FALSE);
    }
    if (!gPageAnimActive && !nav_hover_busy() && gAnimTimerOn) {
        KillTimer(hwnd, IDT_ANIM);
        gAnimTimerOn = false;
    }
}

void switch_page(int p) {
    if (p < 0 || p >= PAGE_COUNT) return;
    finish_page_anim();
    if (gPage == p) return;
    int oldPage = gPage;
    if (gPage == PAGE_GROUPS && p != PAGE_GROUPS) commit_group_fields();
    gPage = p;
    for (const auto& e : gCtlPage) {
        HWND c = GetDlgItem(gDlg, e.id);
        if (c) ShowWindow(c, (e.page == -1 || e.page == p) ? SW_SHOW : SW_HIDE);
    }
    bool animate = gCfg && gCfg->settings.animations;
    if (!animate) {
        gPageAnimActive = false;
        gPageOffset = 0;
        apply_page_offset(0);
        invalidate_page_area(gDlg);
        return;
    }
    gPageAnimFrom = oldPage;
    gPageAnimActive = true;
    gPageAnimT0 = GetTickCount();
    gPageOffset = page_offset_at(gPageAnimT0);
    apply_page_offset(gPageOffset);
    ensure_anim_timer();
    invalidate_page_area(gDlg);
}

// --- page text (GDI+) ------------------------------------------------------
void draw_page(Graphics& g) {
    switch (gPage) {
    case PAGE_APPEARANCE:
        section(g, 114, L"目标窗口");
        hint(g, 137, L"以下外观设置作用于选中的收纳框，勾选右侧可一次应用到全部");
        ln(g, CONTENT_X, 196, CONTENT_R, 196, C_BORDER, 190);
        section(g, 208, L"配色与质感");
        ln(g, CONTENT_X, 366, CONTENT_R, 366, C_BORDER, 190);
        section(g, 376, L"网格");
        hint(g, 452, L"小提示：整体大小会等比缩放所有框；也可以直接拖动框右下角来改列数与行数");
        break;
    case PAGE_GROUPS:
        section(g, 114, L"分组管理");
        hint(g, 137, L"新建一个分组、改名，再为它填关键词；越靠前的分组优先级越高");
        ln(g, CONTENT_X, 396, CONTENT_R, 396, C_BORDER, 190);
        txt(g, L"关键词", CONTENT_X, 408, 100, 20, 10.5f, true, C_TEXT);
        hint(g, 518, L"关键词用逗号分隔；导出为 JSON 可分享，导入会替换全部分组；扩展名/文件夹规则可在文件中调整");
        break;
    case PAGE_GENERAL:
        section(g, 114, L"启动与桌面");
        hint(g, 137, L"这些选项对整个程序生效；拖框靠近会自动吸附；按住 Alt 拖动可临时不吸附，随时能拖走");
        ln(g, CONTENT_X, 282, CONTENT_R, 282, C_BORDER, 190);
        section(g, 294, L"配置与帮助");
        txt(g, L"配置保存在 %APPDATA%\\DesktopButler-Native\\；", 556, 316, 300, 20,
            9.0f, false, C_SUB, StringAlignmentNear, true);
        txt(g, L"同目录放 portable.txt 可切换便携模式", 556, 336, 300, 20,
            9.0f, false, C_SUB, StringAlignmentNear, true);
        ln(g, CONTENT_X, 362, CONTENT_R, 362, C_BORDER, 190);
        section(g, 372, L"AI 分类接口（可选）");
        hint(g, 394, L"仅在规则都没命中时调用；兼容 OpenAI Chat Completions，密钥只保存在本机配置文件");
        break;
    case PAGE_SPONSOR:
        txt(g, L"本项目完全免费、开源", CONTENT_X, 120, 600, 30, 15.0f, true, C_TEXT);
        txt(g, L"如果 XiaoU Desk 帮你把桌面收拾得清爽一点，一个 Star、一次分享、一条认真的反馈，就是最好的赞助。",
            CONTENT_X, 152, 610, 44, 10.0f, false, C_SUB);
        minicard(g, CONTENT_X, 208, 201, 108, L"\u661f", L"点亮 Star",
                 { L"在仓库里点一个 Star，", L"就是最直接的认可。" });
        minicard(g, CONTENT_X + 213, 208, 201, 108, L"\u4eab", L"分享给朋友",
                 { L"把它推荐给同样被", L"桌面图标困扰的人。" });
        minicard(g, CONTENT_X + 426, 208, 201, 108, L"\u8bae", L"反馈与建议",
                 { L"认真的一条反馈，", L"常常能换来一次更新。" });
        txt(g, L"目前没有开通打赏通道，也不会有广告、捆绑或数据上传。",
            CONTENT_X, 338, 610, 24, 10.0f, false, C_SUB);
        ln(g, CONTENT_X, 376, CONTENT_R, 376, C_BORDER, 190);
        txt(g, L"谢谢你愿意认真整理自己的桌面。", CONTENT_X, 452, 610, 24, 10.5f, true, C_TEXT);
        break;
    case PAGE_ABOUT:
        badge(g, L"XU", CONTENT_X, 120, 48, 48, 12, col(C_ACCENT), 15.0f);
        txt(g, L"XiaoU Desk · 小U桌面", CONTENT_X + 62, 122, 400, 26, 16.0f, true, C_TEXT);
        txt(g, L"版本 1.3.1 · by XiaoU Studio", CONTENT_X + 62, 150, 400, 20, 10.0f, false, C_SUB);
        ln(g, CONTENT_X, 188, CONTENT_R, 188, C_BORDER, 190);
        info_row(g, 204, L"实现", L"C++17 · Win32 API · GDI+");
        info_row(g, 230, L"窗口", L"独立分层窗口 · 逐像素 Alpha · 亚克力玻璃绘制");
        info_row(g, 256, L"许可", L"MIT License · (c) XiaoU Studio · 源码开放");
        info_row(g, 282, L"配置", L"%APPDATA%\\DesktopButler-Native\\config-v3.json");
        info_row(g, 308, L"依赖", L"仅 Windows 系统 DLL，单文件绿色运行");
        txt(g, L"把桌面项目真实移动到收纳库，再用亚克力玻璃框显示：不删除、不重启 Explorer，\n"
               L"右键、拖拽、多标签叠加都尽量贴近 Windows 原生的手感。\n"
               L"默认按 聊天 / 游戏 / 文件夹 / 文档 / 图片 / 其他文件 分类，规则可导出分享。\n"
               L"图片显示缩略图，桌面右键有 XiaoU Desk 菜单；启动时自动收纳，移出的文件不会自动抓回。\n"
               L"收纳库位于 %LOCALAPPDATA%\\DesktopButler-Native\\Library（卸载后保留）。",
            CONTENT_X, 352, 610, 88, 10.0f, false, C_SUB);
        break;
    case PAGE_CREATOR:
        txt(g, L"XiaoU Studio  ·  Designed & Built with WorkBuddy", CONTENT_X, 120, 610, 28, 13.5f, true, C_TEXT);
        txt(g, L"从「桌面出现一个框」的最初念头，到拖拽、层级与原生右键的反复打磨，\n"
               L"再到亚克力质感、多标签叠加与分类规则 —— 每一次反馈都变成了现在的样子。\n"
               L"这是一段人与 AI 协作写出来的小型桌面工具。",
            CONTENT_X, 154, 610, 68, 10.0f, false, C_SUB);
        ln(g, CONTENT_X, 240, CONTENT_R, 240, C_BORDER, 190);
        section(g, 252, L"分工");
        minicard(g, CONTENT_X, 284, 306, 76, L"\u9700", L"产品与需求",
                 { L"你 · 提出想法、指出问题与使用反馈" });
        minicard(g, CONTENT_X + 318, 284, 306, 76, L"\u89c6", L"视觉与交互",
                 { L"亚克力玻璃 · 分栏设置 · 拖拽反馈" });
        minicard(g, CONTENT_X, 372, 306, 76, L"\u7801", L"架构与实现",
                 { L"Win32 原生 · 分层窗口 · Shell 集成" });
        minicard(g, CONTENT_X + 318, 372, 306, 76, L"\u6d4b", L"测试与打磨",
                 { L"一轮又一轮的截图与调整" });
        txt(g, L"如果你也在用它整理桌面，那你同样是这个项目的创作者。",
            CONTENT_X, 466, 610, 24, 10.5f, true, C_TEXT);
        break;
    }
}

void paint_all(Graphics& g, int w, int h) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

    // content background
    LinearGradientBrush bg(Point(0, 0), Point(0, h), col(C_BG_TOP), col(C_BG_BOT));
    g.FillRectangle(&bg, 0, 0, w, h);

    // navigation panel
    LinearGradientBrush nav(Point(0, 0), Point(0, h), col(C_NAV_TOP), col(C_NAV_BOT));
    g.FillRectangle(&nav, 0, 0, NAV_W, h);
    ln(g, NAV_W - 0.5f, 0, NAV_W - 0.5f, h, 0x000000, 40);

    // brand
    LinearGradientBrush logo(Point(24, 26), Point(60, 62), Color(255, 108, 156, 255), col(C_ACCENT));
    GraphicsPath lp; rounded(lp, 24, 26, 36, 36, 10);
    g.FillPath(&logo, &lp);
    badge(g, L"XU", 24, 26, 36, 36, 10, Color(0, 255, 255, 255), 12.0f);
    txt(g, L"XiaoU Desk", 72, 26, 130, 24, 13.0f, true, 0xFFFFFF, StringAlignmentNear, true);
    txt(g, L"设置中心  ·  v1.3.1", 72, 50, 130, 18, 9.0f, false, 0xAFC0D8, StringAlignmentNear, true);
    ln(g, 20, 88, 180, 88, 0xFFFFFF, 28);

    // nav items
    for (int i = 0; i < PAGE_COUNT; ++i) {
        int y = NAV_Y0 + i * NAV_STEP;
        if (i == gPage) {
            rr(g, 14, y, 172, NAV_ITEM_H, 10,
               Color(52, (BYTE)((C_ACCENT >> 16) & 0xFF), (BYTE)((C_ACCENT >> 8) & 0xFF), (BYTE)(C_ACCENT & 0xFF)));
            rr(g, 14, y + 10, 3, 22, 2, col(C_ACCENT));
        } else if (gNavHoverAnim[i] > 0.01f) {
            rr(g, 14, y, 172, NAV_ITEM_H, 10,
               Color((BYTE)(20.0f * gNavHoverAnim[i]), 255, 255, 255));
        }
        DWORD nc = (i == gPage) ? 0xFFFFFF : 0xC7D2E2;
        badge(g, NAV_BADGE[i], 26, y + 9, 24, 24, 7,
              i == gPage ? col(C_ACCENT) : Color(38, 150, 170, 200), 10.0f);
        txt(g, PAGE_TITLE[i], 58, y + 11, 120, 22, 11.0f, i == gPage, nc,
            StringAlignmentNear, true);
    }
    txt(g, L"Native  ·  Win32  ·  GDI+", 20, h - 36, 170, 20, 9.0f, false, 0x8FA0BA,
        StringAlignmentNear, true);

    // page header (slides in with the page content)
    {
        GraphicsState st = g.Save();
        g.SetClip(RectF((REAL)NAV_W, 0.0f, (REAL)(w - NAV_W), (REAL)CARD_Y));
        g.TranslateTransform((REAL)gPageOffset, 0.0f);
        txt(g, PAGE_TITLE[gPage], 224, 24, 640, 30, 18.0f, true, C_TEXT);
        txt(g, PAGE_SUB[gPage], 224, 57, 640, 22, 10.0f, false, C_SUB, StringAlignmentNear, true);
        g.Restore(st);
    }

    // card
    for (int i = 3; i >= 1; --i)
        rr(g, CARD_X + i, CARD_Y + i + 1, CARD_W, CARD_H, 14, Color(6 + i * 3, 20, 32, 60));
    rr(g, CARD_X, CARD_Y, CARD_W, CARD_H, 14, col(C_CARD));
    rr_line(g, CARD_X + 0.5f, CARD_Y + 0.5f, CARD_W - 1, CARD_H - 1, 14, col(C_BORDER));

    {
        GraphicsState st = g.Save();
        g.SetClip(RectF((REAL)CARD_X, (REAL)CARD_Y, (REAL)CARD_W, (REAL)CARD_H));
        g.TranslateTransform((REAL)gPageOffset, 0.0f);
        draw_page(g);
        g.Restore(st);
    }

    // footer separator
    ln(g, CARD_X, H - 66, CARD_X + CARD_W, H - 66, C_BORDER, 190);
}

// --- owner-draw buttons --------------------------------------------------
void draw_button(DRAWITEMSTRUCT* d) {
    Graphics g(d->hDC);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    REAL x = (REAL)d->rcItem.left, y = (REAL)d->rcItem.top;
    REAL w = (REAL)(d->rcItem.right - d->rcItem.left);
    REAL h = (REAL)(d->rcItem.bottom - d->rcItem.top);

    RECT wr{};
    GetWindowRect((HWND)d->hwndItem, &wr);
    POINT cp{}; GetCursorPos(&cp);
    bool hover = IsWindowEnabled((HWND)d->hwndItem) && PtInRect(&wr, cp);
    bool down = (d->itemState & ODS_SELECTED) != 0;
    bool primary = is_primary((int)d->CtlID);

    DWORD base = primary ? C_ACCENT : 0xFFFFFF;
    BYTE alpha = 255;
    if (down) base = primary ? 0x2F6BD8 : 0xE4ECF8;
    else if (hover) base = primary ? 0x3D7FEF : 0xF1F6FF;
    rr(g, x, y, w, h, 8, col(base, alpha));
    rr_line(g, x + 0.5f, y + 0.5f, w - 1, h - 1, 8,
            col(primary ? (down ? 0x2F6BD8 : C_ACCENT) : C_BORDER), 1.0f);

    Font f(L"Microsoft YaHei UI", 10.0f, primary ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush b(col(primary ? 0xFFFFFF : C_TEXT));
    StringFormat sf;
    sf.SetAlignment(StringAlignmentCenter);
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    std::wstring s = btn_text((int)d->CtlID);
    g.DrawString(s.c_str(), (INT)s.size(), &f, RectF(x, y, w, h), &sf, &b);
}

// --- custom-drawn opacity slider -----------------------------------------
LRESULT draw_track(NMCUSTOMDRAW* cd) {
    if (cd->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
    HWND tb = C(IDC_OPACITY);
    Graphics g(cd->hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    // cd->rc is empty at CDDS_PREPAINT; use the real client rect instead.
    RECT cr{}; GetClientRect(tb, &cr);
    REAL w = (REAL)(cr.right - cr.left);
    REAL h = (REAL)(cr.bottom - cr.top);
    int mn = (int)SendMessageW(tb, TBM_GETRANGEMIN, 0, 0);
    int mx = (int)SendMessageW(tb, TBM_GETRANGEMAX, 0, 0);
    int pos = (int)SendMessageW(tb, TBM_GETPOS, 0, 0);
    REAL t = mx > mn ? (REAL)(pos - mn) / (REAL)(mx - mn) : 0.0f;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    REAL pad = 11.0f, ty = h / 2.0f, th = 6.0f;
    REAL tw = w - 2 * pad;
    rr(g, pad, ty - th / 2, tw, th, 3, col(0xE1E9F6));
    if (t > 0) rr(g, pad, ty - th / 2, tw * t, th, 3, col(C_ACCENT));
    REAL cx = pad + tw * t, r = 9.0f;
    SolidBrush shadow(Color(30, 30, 41, 59));
    g.FillEllipse(&shadow, cx - r - 1.0f, ty - r - 0.5f, 2 * r + 2, 2 * r + 2);
    SolidBrush white(col(0xFFFFFF));
    g.FillEllipse(&white, cx - r, ty - r, 2 * r, 2 * r);
    Pen ring(col(C_ACCENT), 2.2f);
    g.DrawEllipse(&ring, cx - r, ty - r, 2 * r, 2 * r);
    return CDRF_SKIPDEFAULT;
}

int nav_at(int x, int y) {
    if (x < 14 || x > 186) return -1;
    for (int i = 0; i < PAGE_COUNT; ++i) {
        int y0 = NAV_Y0 + i * NAV_STEP;
        if (y >= y0 && y < y0 + NAV_ITEM_H) return i;
    }
    return -1;
}
HWND owner_button_at(POINT p) {
    HWND hit = nullptr;
    for (const auto& e : gCtlPage) {
        if (!is_owner_button(e.id) || (e.page != -1 && e.page != gPage)) continue;
        HWND c = GetDlgItem(gDlg, e.id);
        if (!c || !IsWindowVisible(c)) continue;
        RECT r{}; GetWindowRect(c, &r);
        if (PtInRect(&r, p)) { hit = c; break; }
    }
    return hit;
}

// Hover is polled from a timer instead of WM_MOUSEMOVE / WM_MOUSELEAVE.
// A parent window stops receiving WM_MOUSEMOVE as soon as the cursor enters a
// child control, but it DOES get WM_MOUSELEAVE; reacting to both makes hover
// flip on/off every few pixels and repaint the whole dialog ("jumping").
// Polling the real cursor position keeps the state stable and lets us
// invalidate only the two regions that actually change.
void track_hover(HWND hwnd) {
    POINT p{}; GetCursorPos(&p);
    POINT cp = p; ScreenToClient(hwnd, &cp);
    HWND under = WindowFromPoint(p);
    bool ours = under && (GetAncestor(under, GA_ROOT) == hwnd);
    int nav = ours ? nav_at(cp.x, cp.y) : -1;
    HWND bh = ours ? owner_button_at(p) : nullptr;
    if (nav != gNavHover) {
        gNavHover = nav;
        if (gCfg && gCfg->settings.animations) {
            ensure_anim_timer();
        } else {
            for (int i = 0; i < PAGE_COUNT; ++i)
                gNavHoverAnim[i] = (i == nav && i != gPage) ? 1.0f : 0.0f;
            RECT nr{ 10, NAV_Y0 - 4, 190, NAV_Y0 + PAGE_COUNT * NAV_STEP + 4 };
            InvalidateRect(hwnd, &nr, FALSE);
        }
    }
    if (bh != gBtnHover) {
        if (gBtnHover) InvalidateRect(gBtnHover, nullptr, FALSE);
        gBtnHover = bh;
        if (gBtnHover) InvalidateRect(gBtnHover, nullptr, FALSE);
    }
}

// --- window proc ---------------------------------------------------------
LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        gDlg = hwnd;
        gFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        gWhiteBrush = CreateSolidBrush(RGB(255, 255, 255));
        gFieldBrush = CreateSolidBrush(RGB(248, 250, 255));
        xui::init(gInst);

        // ---- page 0: appearance
        gBuildPage = PAGE_APPEARANCE;
        label(L"目标框", CONTENT_X, 162, 60);
        ctl(L"COMBOBOX", nullptr, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
            292, 158, 360, 200, IDC_FRAME_CB);
        checkbox(L"外观应用到所有框", 664, 160, 190, 24, IDC_APPLY_ALL);

        label(L"配色主题", CONTENT_X, 240, 76);
        HWND th = ctl(L"COMBOBOX", nullptr, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                       308, 236, 180, 200, IDC_THEME_CB);
        for (int i = 0; i < ui::theme_count(); ++i)
            SendMessageW(th, CB_ADDSTRING, 0, (LPARAM)ui::theme_at(i).name);
        button(L"自定义颜色", 500, 235, 132, 30, IDC_COLOR_BTN);

        label(L"不透明度", CONTENT_X, 282, 76);
        ctl(TRACKBAR_CLASSW, nullptr, TBS_HORZ | WS_TABSTOP,
            308, 276, 260, 30, IDC_OPACITY);
        SendMessageW(C(IDC_OPACITY), TBM_SETRANGE, TRUE, MAKELONG(40, 100));
        label(L"88%", 578, 282, 50, 22, IDC_OP_LABEL);

        label(L"图标大小", CONTENT_X, 324, 76);
        HWND ic = ctl(L"COMBOBOX", nullptr, CBS_DROPDOWNLIST | WS_TABSTOP,
                       308, 320, 180, 160, IDC_ICON_CB);
        for (const wchar_t* s : { L"32 px", L"40 px", L"48 px", L"56 px", L"64 px" })
            SendMessageW(ic, CB_ADDSTRING, 0, (LPARAM)s);

        label(L"列数", CONTENT_X, 404, 40);
        ctl(L"EDIT", L"4", WS_BORDER | ES_NUMBER | WS_TABSTOP, 272, 400, 60, 26, IDC_COLS_ED);
        label(L"行数", 352, 404, 40);
        ctl(L"EDIT", L"4", WS_BORDER | ES_NUMBER | WS_TABSTOP, 396, 400, 60, 26, IDC_ROWS_ED);
        label(L"整体大小", 478, 404, 84);
        HWND sc = ctl(L"COMBOBOX", nullptr, CBS_DROPDOWNLIST | WS_TABSTOP,
                       568, 400, 140, 160, IDC_SCALE_CB);
        for (const wchar_t* s : { L"70%", L"80%", L"90%", L"100%", L"110%", L"120%", L"130%" })
            SendMessageW(sc, CB_ADDSTRING, 0, (LPARAM)s);

        // ---- page 1: groups
        gBuildPage = PAGE_GROUPS;
        ctl(L"LISTBOX", nullptr, WS_BORDER | WS_VSCROLL | LBS_NOTIFY | WS_TABSTOP |
                                  LBS_OWNERDRAWFIXED | LBS_HASSTRINGS,
            CONTENT_X, 162, 220, 220, IDC_GROUP_LB);
        button(L"＋ 新建", 462, 162, 100, 30, IDC_GROUP_NEW);
        button(L"－ 删除", 462, 200, 100, 30, IDC_GROUP_DEL);
        button(L"按规则重新分类", 462, 244, 200, 32, IDC_CLASSIFY);
        button(L"导出规则", 668, 162, 160, 32, IDC_RULES_EXPORT);
        button(L"导入规则", 668, 200, 160, 32, IDC_RULES_IMPORT);
        button(L"恢复默认", 668, 238, 160, 32, IDC_RULES_RESET);
        label(L"名称", 462, 294, 44);
        ctl(L"EDIT", L"", WS_BORDER | WS_TABSTOP, 510, 290, 200, 26, IDC_GROUP_NAME);
        ctl(L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | WS_TABSTOP,
            CONTENT_X, 436, 480, 76, IDC_KEYWORDS);

        // ---- page 2: general
        gBuildPage = PAGE_GENERAL;
        checkbox(L"桌面无文件时隐藏系统图标", CONTENT_X, 170, 320, 26, IDC_HIDE_NATIVE);
        checkbox(L"仅桌面层级（不遮挡其它应用）", 528, 170, 328, 26, IDC_DESKTOP_ONLY);
        checkbox(L"开机自动启动", CONTENT_X, 204, 300, 26, IDC_AUTOSTART);
        checkbox(L"框靠近时自动吸附", CONTENT_X, 238, 300, 26, IDC_SNAP);
        checkbox(L"界面与拖拽动画", 556, 238, 280, 26, IDC_ANIM);
        checkbox(L"启动时自动收纳桌面项目", CONTENT_X, 266, 360, 26, IDC_AUTO_INGEST);
        button(L"打开配置目录", CONTENT_X, 324, 150, 32, IDC_OPEN_CONFIG);
        button(L"查看使用说明", 388, 324, 150, 32, IDC_OPEN_HELP);
        checkbox(L"未命中规则时调用 AI 分类", CONTENT_X, 418, 300, 26, IDC_AI_ENABLED);
        label(L"接口地址", CONTENT_X, 452, 70);
        ctl(L"EDIT", L"", WS_BORDER | WS_TABSTOP, 300, 448, 360, 26, IDC_AI_ENDPOINT);
        label(L"模型", 668, 452, 40);
        ctl(L"EDIT", L"", WS_BORDER | WS_TABSTOP, 712, 448, 140, 26, IDC_AI_MODEL);
        label(L"API Key", CONTENT_X, 486, 70);
        ctl(L"EDIT", L"", WS_BORDER | WS_TABSTOP, 300, 482, 552, 26, IDC_AI_KEY);
        button(L"测试接口", CONTENT_X, 512, 120, 26, IDC_AI_TEST);

        // ---- page 3: sponsor
        gBuildPage = PAGE_SPONSOR;
        button(L"查看项目说明", CONTENT_X, 396, 160, 34, IDC_SPONSOR_README);
        button(L"复制分享文案", 398, 396, 160, 34, IDC_SPONSOR_COPY);

        // ---- page 4: about
        gBuildPage = PAGE_ABOUT;
        button(L"打开配置目录", CONTENT_X, 464, 160, 34, IDC_ABOUT_CONFIG);

        // ---- page 5: creator
        gBuildPage = PAGE_CREATOR;
        button(L"打开源码目录", CONTENT_X, 496, 160, 32, IDC_OPEN_SOURCE);

        // ---- footer (always visible)
        gBuildPage = -1;
        button(L"应用", 584, 556, 88, 34, IDC_APPLY);
        button(L"取消", 682, 556, 88, 34, IDC_CANCEL);
        button(L"确定", 780, 556, 96, 34, IDC_OK);

        fill_frame_combo();
        fill_group_list();
        show_frame_fields();
        show_group_fields();
        show_global_fields();
        SetTimer(hwnd, IDT_HOVER, 40, nullptr);
        xui::set_check(C(IDC_HIDE_NATIVE), gCfg->settings.hide_native_icons);
        xui::set_check(C(IDC_AUTOSTART), gCfg->settings.auto_start);
        xui::set_check(C(IDC_SNAP), gCfg->settings.snap_enabled);
        xui::set_check(C(IDC_ANIM), gCfg->settings.animations);
        xui::set_check(C(IDC_AUTO_INGEST), gCfg->settings.auto_ingest_desktop);
        xui::set_check(C(IDC_AI_ENABLED), gCfg->ai.enabled);
        SetWindowTextW(C(IDC_AI_ENDPOINT), desk::utf8_to_wide(gCfg->ai.endpoint).c_str());
        SetWindowTextW(C(IDC_AI_MODEL), desk::utf8_to_wide(gCfg->ai.model).c_str());
        SetWindowTextW(C(IDC_AI_KEY), desk::utf8_to_wide(gCfg->ai.api_key).c_str());
        SendMessageW(hwnd, DM_SETDEFID, IDC_OK, 0);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{}; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        HBITMAP old = (HBITMAP)SelectObject(mem, bmp);
        { Graphics g(mem); paint_all(g, rc.right, rc.bottom); }
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lp;
        if (d->CtlType == ODT_BUTTON) {
            draw_button(d);
            return TRUE;
        }
        if (d->CtlType == ODT_LISTBOX && d->CtlID == IDC_GROUP_LB) {
            Graphics g(d->hDC);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            REAL x = (REAL)d->rcItem.left, y = (REAL)d->rcItem.top;
            REAL w = (REAL)(d->rcItem.right - d->rcItem.left);
            REAL h = (REAL)(d->rcItem.bottom - d->rcItem.top);
            bool on = (d->itemState & ODS_SELECTED) != 0;
            SolidBrush bg(col(on ? 0xFFFFFF : 0xFFFFFF));
            g.FillRectangle(&bg, x, y, w, h);
            if (on) rr(g, x + 3, y + 1, w - 6, h - 2, 6, col(C_ACCENT));
            wchar_t buf[256]{};
            SendMessageW(d->hwndItem, LB_GETTEXT, d->itemID, (LPARAM)buf);
            Font f(L"Microsoft YaHei UI", 10.5f, on ? FontStyleBold : FontStyleRegular, UnitPixel);
            SolidBrush tb(col(on ? 0xFFFFFF : C_TEXT));
            g.DrawString(buf, -1, &f, PointF(x + 12, y + (h - 16) / 2 - 1.0f), &tb);
            return TRUE;
        }
        return 0;
    }
    case WM_MEASUREITEM:
        if (((MEASUREITEMSTRUCT*)lp)->CtlType == ODT_LISTBOX) {
            ((MEASUREITEMSTRUCT*)lp)->itemHeight = 24;
            return TRUE;
        }
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, OPAQUE);
        SetTextColor(dc, RGB(30, 41, 59));
        return (LRESULT)gWhiteBrush;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        bool focus = (GetFocus() == (HWND)lp);
        SetBkColor(dc, focus ? RGB(255, 255, 255) : RGB(248, 250, 255));
        SetBkMode(dc, OPAQUE);
        SetTextColor(dc, RGB(30, 41, 59));
        return (LRESULT)(focus ? gWhiteBrush : gFieldBrush);
    }
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lp;
        if (nh->idFrom == IDC_OPACITY && nh->code == NM_CUSTOMDRAW)
            return draw_track((NMCUSTOMDRAW*)lp);
        return 0;
    }
    case WM_TIMER:
        if (wp == IDT_HOVER) track_hover(hwnd);
        else if (wp == IDT_ANIM) settings_anim_tick(hwnd);
        return 0;
    case WM_MOUSEMOVE:
        return 0;   // hover is polled by IDT_HOVER, see track_hover()
    case WM_LBUTTONDOWN: {
        POINT cp{ (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
        gNavDown = nav_at(cp.x, cp.y);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT cp{ (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
        int n = nav_at(cp.x, cp.y);
        if (n >= 0 && n == gNavDown) switch_page(n);
        gNavDown = -1;
        return 0;
    }
    case WM_MOUSELEAVE:
        return 0;   // handled by the hover poll; never clear state here
    case WM_HSCROLL:
        if ((HWND)lp == C(IDC_OPACITY)) {
            int v = (int)SendMessageW(C(IDC_OPACITY), TBM_GETPOS, 0, 0);
            wchar_t b[32]; swprintf(b, 32, L"%d%%", v);
            SetWindowTextW(C(IDC_OP_LABEL), b);
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id == IDC_FRAME_CB && code == CBN_SELCHANGE) {
            gFrame = sel(C(IDC_FRAME_CB));
            show_frame_fields();
            return 0;
        }
        if (id == IDC_GROUP_LB && code == LBN_SELCHANGE) {
            commit_group_fields();
            gGroup = (int)SendMessageW(C(IDC_GROUP_LB), LB_GETCURSEL, 0, 0);
            show_group_fields();
            return 0;
        }
        switch (id) {
        case IDC_COLOR_BTN: pick_color(); return 0;
        case IDC_GROUP_NEW: {
            commit_group_fields();
            DeskGroup g;
            wchar_t b[64]; swprintf(b, 64, L"分组 %d", (int)gCfg->groups.size() + 1);
            g.name = desk::wide_to_utf8(b);
            gCfg->groups.push_back(g);
            gGroup = (int)gCfg->groups.size() - 1;
            fill_group_list(); show_group_fields();
            return 0;
        }
        case IDC_GROUP_DEL: {
            if (gCfg->groups.size() <= 1) return 0;
            int removed = gGroup;
            gCfg->groups.erase(gCfg->groups.begin() + removed);
            for (auto& f : gCfg->frames) {
                for (size_t i = f.tabs.size(); i-- > 0;) {
                    if (f.tabs[i] == removed) f.tabs.erase(f.tabs.begin() + i);
                    else if (f.tabs[i] > removed) --f.tabs[i];
                }
                if (f.tabs.empty() && !gCfg->groups.empty()) f.tabs.push_back(0);
                if (f.active >= (int)f.tabs.size()) f.active = 0;
            }
            gCfg->frames.erase(std::remove_if(gCfg->frames.begin(), gCfg->frames.end(),
                [](const FrameCfg& f) { return f.tabs.empty(); }), gCfg->frames.end());
            gFrame = std::min(gFrame, (int)gCfg->frames.size() - 1);
            gGroup = std::min(gGroup, (int)gCfg->groups.size() - 1);
            save_config(*gCfg);
            fill_frame_combo(); fill_group_list(); show_frame_fields(); show_group_fields();
            if (gHooks.on_rebuild) gHooks.on_rebuild();
            return 0;
        }
        case IDC_CLASSIFY:
            commit_group_fields();
            save_config(*gCfg);
            if (gHooks.on_classify) gHooks.on_classify();
            fill_frame_combo(); fill_group_list(); show_frame_fields(); show_group_fields();
            MessageBoxW(hwnd, L"已按分类规则重新分配所有图标。", L"完成", MB_OK | MB_ICONINFORMATION);
            return 0;
        case IDC_RULES_EXPORT: {
            commit_group_fields();
            std::wstring path = pick_rules_file(true);
            if (path.empty()) return 0;
            std::string err;
            if (!export_rules_file(*gCfg, path, err)) {
                std::wstring msg = L"导出失败：\n" + desk::utf8_to_wide(err);
                MessageBoxW(hwnd, msg.c_str(), L"导出分类规则", MB_OK | MB_ICONWARNING);
            } else {
                MessageBoxW(hwnd, L"分类规则已导出，可以把这份 JSON 文件分享给别人。",
                            L"导出成功", MB_OK | MB_ICONINFORMATION);
            }
            return 0;
        }
        case IDC_RULES_IMPORT: {
            commit_group_fields();
            std::wstring path = pick_rules_file(false);
            if (path.empty()) return 0;
            if (MessageBoxW(hwnd,
                    L"导入会替换当前的全部分组、关键词、扩展名和文件夹规则，并重新分类所有项目。\n\n"
                    L"不会移动或删除你的文件。是否继续？",
                    L"导入分类规则", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
            std::string err;
            if (!import_rules_file(path, *gCfg, err)) {
                std::wstring msg = L"导入失败：\n" + desk::utf8_to_wide(err);
                MessageBoxW(hwnd, msg.c_str(), L"导入分类规则", MB_OK | MB_ICONWARNING);
                return 0;
            }
            save_config(*gCfg);
            gFrame = 0;
            gGroup = 0;
            fill_frame_combo(); fill_group_list(); show_frame_fields(); show_group_fields();
            if (gHooks.on_rebuild) gHooks.on_rebuild();
            MessageBoxW(hwnd, L"已导入分类规则，并重新分类所有项目。", L"导入完成",
                        MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        case IDC_RULES_RESET: {
            commit_group_fields();
            if (MessageBoxW(hwnd,
                    L"恢复默认会把分类替换为：聊天、游戏、文件夹、文档、图片、其他文件，\n"
                    L"并重新分类所有项目。\n\n当前自定义规则会被替换，是否继续？",
                    L"恢复默认分类", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
            apply_default_profile(*gCfg);
            save_config(*gCfg);
            gFrame = 0;
            gGroup = 0;
            fill_frame_combo(); fill_group_list(); show_frame_fields(); show_group_fields();
            if (gHooks.on_rebuild) gHooks.on_rebuild();
            MessageBoxW(hwnd, L"已恢复默认分类，并重新分类所有项目。", L"恢复完成",
                        MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        case IDC_OPEN_CONFIG:
        case IDC_ABOUT_CONFIG: open_config_dir(); return 0;
        case IDC_OPEN_HELP:
        case IDC_SPONSOR_README: open_readme(); return 0;
        case IDC_SPONSOR_COPY: copy_share_text(); return 0;
        case IDC_OPEN_SOURCE: open_path(exe_dir()); return 0;
        case IDC_AI_TEST: {
            apply_global();
            AiSettings probe = gCfg->ai;
            std::vector<std::wstring> names = { L"Visual Studio Code", L"微信", L"原神" };
            std::vector<std::string> gnames;
            for (const auto& g : gCfg->groups) gnames.push_back(g.name);
            auto r = ai_classify(names, gnames, probe);
            std::wstring msg = L"接口连接成功。\n\n示例结果：";
            for (size_t i = 0; i < names.size(); ++i) {
                msg += L"\n  " + names[i] + L" → ";
                msg += r[i].empty() ? L"（无返回）" : desk::utf8_to_wide(r[i]);
            }
            if (r[0].empty() && r[1].empty() && r[2].empty())
                msg += L"\n\n若一直无返回，请检查接口地址、模型名与密钥。";
            MessageBoxW(hwnd, msg.c_str(), L"AI 分类接口测试", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        case IDC_APPLY:
        case IDC_OK: {
            commit_group_fields();
            bool all = checked(IDC_APPLY_ALL);
            apply_frame_fields(all);
            apply_global();
            save_config(*gCfg);
            if (gHooks.on_apply) gHooks.on_apply();
            if (gHooks.on_rebuild) gHooks.on_rebuild();
            if (id == IDC_OK) DestroyWindow(hwnd);
            return 0;
        }
        case IDC_CANCEL: DestroyWindow(hwnd); return 0;
        }
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, IDT_HOVER);
        KillTimer(hwnd, IDT_ANIM);
        gAnimTimerOn = false;
        gPageAnimActive = false;
        gPageOffset = 0;
        if (gFont) { DeleteObject(gFont); gFont = nullptr; }
        if (gWhiteBrush) { DeleteObject(gWhiteBrush); gWhiteBrush = nullptr; }
        if (gFieldBrush) { DeleteObject(gFieldBrush); gFieldBrush = nullptr; }
        gCtlPage.clear();
        gDlg = nullptr;
        return 0;
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void show(HINSTANCE inst, HWND parent, AppConfig& cfg, const Hooks& hooks) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = Proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.hIcon = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 0, 0, LR_DEFAULTCOLOR | LR_DEFAULTSIZE);
        wc.lpszClassName = CLASS_SETTINGS;
        RegisterClassExW(&wc);
        registered = true;
    }
    gInst = inst;
    gCfg = &cfg;
    gHooks = hooks;
    gFrame = 0;
    gGroup = 0;
    gPage = PAGE_APPEARANCE;
    gNavHover = gNavDown = -1;
    gBtnHover = nullptr;
    gPageAnimActive = false;
    gPageAnimFrom = PAGE_APPEARANCE;
    gPageAnimT0 = 0;
    gPageOffset = 0;
    gAnimTimerOn = false;
    for (int i = 0; i < PAGE_COUNT; ++i) gNavHoverAnim[i] = 0.0f;

    DWORD style = WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN;
    DWORD ex = WS_EX_DLGMODALFRAME | WS_EX_TOPMOST;
    RECT adj{ 0, 0, W, H };
    AdjustWindowRectEx(&adj, style, FALSE, ex);
    int tw = adj.right - adj.left, th = adj.bottom - adj.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    HWND dlg = CreateWindowExW(ex, CLASS_SETTINGS, L"XiaoU Desk 设置中心",
        style, (sw - tw) / 2, (sh - th) / 2, tw, th, parent, nullptr, inst, nullptr);
    if (!dlg) return;
    SetForegroundWindow(dlg);
    MSG msg;
    while (IsWindow(dlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { DestroyWindow(dlg); break; }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    gCfg = nullptr;
}

} // namespace settings

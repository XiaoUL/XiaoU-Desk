#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <map>
#include <objidl.h>
#include <gdiplus.h>
#include <queue>
#include <string>
#include <vector>

#include "desktop.hpp"
#include "config.hpp"
#include "ui.hpp"
#include "resource.h"
#include "settings.hpp"
#include "update.hpp"

static const wchar_t* CLASS_MAIN  = L"DesktopButlerNativeMain";
static const wchar_t* CLASS_FRAME = L"DesktopButlerNativeFrame";
static const wchar_t* CLASS_ADD   = L"DesktopButlerNativeAdd";
static const wchar_t* CLASS_RENAME = L"DesktopButlerNativeRename";
static const wchar_t* CLASS_GHOST = L"DesktopButlerNativeGhost";
static const wchar_t* CLASS_GUIDE = L"DesktopButlerNativeGuide";
static const wchar_t* CLASS_VIEWER = L"DesktopButlerNativeViewer";
#define IDT_ANIM 77
#define IDT_ZORDER 79

#define WM_TRAYICON    (WM_USER + 1)
#define WM_TOGGLE_PURE (WM_USER + 2)
#define WM_REFRESH_ALL (WM_USER + 3)
#define WM_OPEN_ADD    (WM_USER + 4)
#define WM_CHECK_DBL   (WM_USER + 6)
#define WM_OPEN_SETTINGS (WM_USER + 7)
#define WM_PICK_DROP     (WM_USER + 8)
#define WM_EXTERNAL_ACTION (WM_USER + 9)
#define WM_UPDATE_RESULT   (WM_USER + 11)
#define WM_UPDATE_DONE     (WM_USER + 12)

enum LaunchAction {
    ACT_NONE = 0,
    ACT_SHOW,
    ACT_SETTINGS,
    ACT_COLLECT,
    ACT_LIBRARY,
    ACT_RESTORE,
    ACT_VIEW      // /view <file>: open the built-in image viewer
};
static std::wstring gLaunchViewPath;

#define IDM_ADD            1001
#define IDM_ARRANGE        1002
#define IDM_NEW_GROUP     1003
#define IDM_DELETE_GROUP  1004
#define IDM_NATIVE_ICONS  1005
#define IDM_PURE_MODE     1006
#define IDM_OPEN_ITEM      1007
#define IDM_REMOVE_ITEM    1008
#define IDM_REVEAL_ITEM    1009
#define IDM_COPY_PATH      1010
#define IDM_SETTINGS       1011
#define IDM_NEW_FRAME      1012
#define IDM_DETACH_TAB     1013
#define IDM_RENAME_GROUP   1014
#define IDM_INGEST_DESKTOP 1015
#define IDM_OPEN_LIBRARY   1016
#define IDM_RESTORE_DESKTOP 1017
#define IDM_RENAME_ITEM    1018
#define IDM_VIEW_IMAGE     1021   // built-in image viewer
#define IDM_CHECK_UPDATE   1022   // 自更新
#define IDM_NEW_FOLDER     1019
#define IDM_NEW_TEXT       1020
#define IDM_TAB_MOVE_BASE  2200   // move a tab into another frame
#define IDM_MOVE_BASE       1600   // move selected item to group i (menu)
#define IDM_THEME_BASE     1800
#define IDM_OPACITY_BASE   1900
#define IDM_EXIT           1500   // must not fall inside any *_BASE range (opacity used to swallow 1999)
#define IDM_DLG_OK         2001
#define IDM_DLG_CANCEL     2002
#define IDM_ASSIGN_BASE    3000    // drop target picker: frame*100 + tab
#define IDM_SHELL_BASE     4000

// Resize hit edges (bit flags). The grid is anchored to the opposite edge while
// dragging, exactly like a normal resizable window.
enum ResizeEdge {
    RE_NONE   = 0,
    RE_LEFT   = 1,
    RE_RIGHT  = 2,
    RE_TOP    = 4,
    RE_BOTTOM = 8,
};

struct Frame {
    int frameIndex = 0;
    HWND hwnd = nullptr;
    int hoverIndex = -1;
    int dragIndex = -1;
    POINT dragStart{};
    bool dragActive = false;
    bool resizing = false;
    int resizeEdges = RE_NONE;
    POINT resizeStart{};
    POINT resizeStartScreen{};
    RECT resizeStartRect{};
    int startCols = 4;
    int startRows = 4;
    bool dropActive = false;
    int tabBtnHover = 0;      // 0 none, 1 detach, 2 assign
    float pulse = 0.0f;       // ripple after landing / snap (1 -> 0)
    DWORD pulseT0 = 0;
    int landTile = -1;        // tile currently playing the "drop in" animation
    float landP = 1.0f;
    DWORD landT0 = 0;
    int scrollRow = 0;        // top visible row of the virtual grid (wheel scrolling)

    // Smooth "make room" slide after inserting/reordering tiles in this frame.
    // reorderFrom maps an item path to its cell before the operation; the draw
    // code interpolates from that cell to the item's new cell.
    float reorderP = 1.0f;
    DWORD reorderT0 = 0;
    std::map<std::string, POINT> reorderFrom;

    // Smooth collapse / expand. The target state is fr.collapsed; while this
    // runs the window height is interpolated and the frames below follow.
    bool collapseAnim = false;
    DWORD collapseT0 = 0;
    int collapseFromH = 0;
    int collapseToH = 0;
    std::vector<int> collapseFollowers;
    std::vector<int> collapseFollowerFromY;

    // Desktop-style multi-selection. Indexes refer to the active tab's group.
    std::vector<int> selected;
    int selectionAnchor = -1;
    std::vector<int> dragItems;    // all items being dragged together
    bool clickCollapse = false;    // multi-select click without drag -> single item
    int clickCollapseIndex = -1;
    bool marqueeActive = false;
    bool marqueeAdd = false;       // Ctrl / Shift keeps the previous selection
    POINT marqueeStart{};
    POINT marqueeEnd{};
    std::vector<int> marqueeBase;
};

// Dragging a tab out of a stacked frame (browser-style tab tear-off).
struct TabDragState {
    bool pending = false;      // mouse down on a tab, not yet past threshold
    bool active = false;
    int fi = -1;
    int tab = -1;
    POINT start{};
    std::wstring label;
};

struct PendingDrop {
    bool active = false;
    std::vector<std::wstring> paths;
    int srcFrame = -1;
    POINT local{};
    POINT pickPt{};
};

static HINSTANCE gInst = nullptr;
static HWND gMain = nullptr;
static HWND gGhost = nullptr;
static AppConfig gCfg;
static int gStartupAction = ACT_NONE;
static std::vector<Frame> gFrames;
static std::vector<std::wstring> gAddCandidates;
static HWND gAddList = nullptr;
static HWND gRenameEdit = nullptr;
static std::wstring gRenameLabel;
static std::wstring gRenameText;
static bool gRenameAccepted = false;
static int gMenuFrame = 0;
static int gMenuItem = -1;
static int gMenuGroup = -1;
static int gMenuTab = -1;
static POINT gMenuLocal{};
static TabDragState gTabDrag;
static bool gPureMode = false;

// The old "hide desktop icons" switch is now an auto-hide for an otherwise
// empty desktop. Files the user deliberately moved out must stay visible, so
// show native icons whenever any desktop file exists.
static void refresh_native_icon_visibility() {
    bool show;
    if (gPureMode) show = false;
    else if (!gCfg.settings.hide_native_icons) show = true;
    else show = !desk::enum_desktop_files().empty();
    desk::set_native_icons_visible(show);
}
static ULONG_PTR gGdiplusToken = 0;
static HHOOK gMouseHook = nullptr;
static DWORD gLastClickTime = 0;
static POINT gLastClickPt{};
static int gLastClickItem = -1;
// Separate state for the low-level desktop double-click hook. Sharing the
// frame's click timestamp made the hook overwrite it before the frame saw the
// click, so the second click on any icon (even much later) looked like a
// double-click and was swallowed instead of starting a drag.
static DWORD gHookClickTime = 0;
static POINT gHookClickPt{};
static bool gDraggingWindow = false;
static desk::ShellMenu gShell;
static PendingDrop gDrop;

// ---- animation / snapping state -------------------------------------------
struct GhostAnim {
    bool active = false;
    DWORD t0 = 0;
    std::wstring label;
    HICON icon = nullptr;
    POINT pos{};
    POINT target{};
};
struct GuideState {
    bool on = false;
    float alpha = 0.0f;
    RECT rc{};
    bool vertical = true;
};
struct SnapResult {
    bool found = false;
    int dx = 0, dy = 0;
    RECT guide{};
    bool vertical = true;
};
// A drag's "free" position is derived only from the rect/cursor captured at
// WM_ENTERSIZEMOVE plus the cursor's absolute delta. It is deliberately NOT
// based on the system-supplied (and previously snapped) rect, so mouse motion
// is never swallowed and a snapped frame can always be pulled away.
struct DragSnapState {
    bool active = false;
    RECT startRect{};
    POINT startCursor{};
    bool held = false;   // currently snapped; enables release hysteresis
};
static HWND gGuide = nullptr;
static bool gAnimTimer = false;
static DesktopMoveResult gStartupMove;
static GhostAnim gGhostAnim;
static GuideState gGuideSt;
static SnapResult gLastSnap;
static DragSnapState gDragSnap;

static float clamp01(float p) { return p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p); }
static float ease_out(float p) { float q = 1.0f - p; return 1.0f - q * q * q; }
static void ensure_anim_timer();

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static Frame* frame_from_window(HWND hwnd) {
    INT_PTR idx = GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (idx < 0 || idx >= (INT_PTR)gFrames.size()) return nullptr;
    return &gFrames[(size_t)idx];
}

static int active_tab_group(const FrameCfg& fr) {
    if (fr.tabs.empty()) return -1;
    int a = std::clamp(fr.active, 0, (int)fr.tabs.size() - 1);
    return fr.tabs[a];
}

static int frame_group(const Frame& f) {
    if (f.frameIndex < 0 || f.frameIndex >= (int)gCfg.frames.size()) return -1;
    return active_tab_group(gCfg.frames[f.frameIndex]);
}

static SIZE frame_size(const FrameCfg& fr) {
    int tabCount = (int)fr.tabs.size();
    int h = fr.collapsed ? ui::TITLE_H + (tabCount > 1 ? ui::TAB_H : 0) + ui::SHADOW
                         : ui::frame_height(fr.rows, tabCount);
    return { ui::frame_width(fr.cols), h };
}

// The grid has `fr.rows` VISIBLE rows and `layout_rows()` virtual rows: every
// icon gets a real cell even when there are more icons than visible cells, and
// the wheel scrolls through the extra rows instead of growing the window.
static int layout_rows(const DeskGroup& g, const FrameCfg& fr) {
    int need = ((int)g.items.size() + fr.cols - 1) / fr.cols;
    return std::max(fr.rows, need);
}

static int scroll_limit(const FrameCfg& fr, const DeskGroup& g) {
    return std::max(0, layout_rows(g, fr) - fr.rows);
}

static void auto_layout(DeskGroup& g, const FrameCfg& fr) {
    int lr = layout_rows(g, fr);
    std::vector<std::vector<bool>> used(lr, std::vector<bool>(fr.cols, false));
    std::vector<int> autoItems;
    for (size_t i = 0; i < g.items.size(); ++i) {
        const DeskItem& it = g.items[i];
        if (it.col >= 0 && it.col < fr.cols && it.row >= 0 && it.row < lr)
            used[it.row][it.col] = true;
        else
            autoItems.push_back((int)i);
    }
    for (int idx : autoItems) {
        bool placed = false;
        for (int r = 0; r < lr && !placed; ++r)
            for (int c = 0; c < fr.cols && !placed; ++c)
                if (!used[r][c]) {
                    g.items[idx].col = c; g.items[idx].row = r;
                    used[r][c] = true; placed = true;
                }
        if (!placed) { g.items[idx].col = -1; g.items[idx].row = -1; }
    }
}

static std::vector<ui::Tile> tiles_for(const DeskGroup& g, const FrameCfg& fr,
                                       std::vector<int>* indexMap = nullptr,
                                       int scrollRow = 0) {
    std::vector<ui::Tile> tiles;
    if (indexMap) indexMap->clear();
    for (size_t i = 0; i < g.items.size(); ++i) {
        const DeskItem& it = g.items[i];
        if (it.col < 0 || it.col >= fr.cols || it.row < 0) continue;
        int viewRow = it.row - scrollRow;          // real row -> visible row
        if (viewRow < 0 || viewRow >= fr.rows) continue;
        ui::Tile t;
        std::wstring p = desk::utf8_to_wide(it.path);
        t.label = desk::display_name(p);
        t.icon = desk::icon_for(p);
        t.col = it.col; t.row = viewRow;
        tiles.push_back(t);
        if (indexMap) indexMap->push_back((int)i);
    }
    return tiles;
}

static int tile_at(const Frame& f, POINT local, std::vector<int>* indexMap = nullptr) {
    const FrameCfg& fr = gCfg.frames[f.frameIndex];
    int gi = active_tab_group(fr);
    if (gi < 0 || fr.collapsed) return -1;
    const DeskGroup& g = gCfg.groups[gi];
    std::vector<int> map;
    auto tiles = tiles_for(g, fr, &map, f.scrollRow);
    int tabCount = (int)fr.tabs.size();
    for (size_t i = 0; i < tiles.size(); ++i) {
        RECT r = ui::tile_rect(tiles[i].col, tiles[i].row, tabCount);
        if (local.x >= r.left && local.x < r.right && local.y >= r.top && local.y < r.bottom) {
            if (indexMap) *indexMap = map;
            return map[i];
        }
    }
    return -1;
}

static POINT cell_at(POINT local, int tabCount) {
    return { (local.x - ui::PAD_X) / ui::CELL_W,
             (local.y - ui::content_top(tabCount) - ui::PAD_Y) / ui::CELL_H };
}

// ---- selection helpers -----------------------------------------------------
static bool selection_has(const std::vector<int>& sel, int idx) {
    return std::find(sel.begin(), sel.end(), idx) != sel.end();
}

static void clear_selection(Frame& f) {
    f.selected.clear();
    f.selectionAnchor = -1;
    f.clickCollapse = false;
    f.clickCollapseIndex = -1;
}

static int active_group_for_frame(int fi) {
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return -1;
    return active_tab_group(gCfg.frames[fi]);
}

static void normalize_selection(Frame& f) {
    if (f.frameIndex < 0 || f.frameIndex >= (int)gCfg.frames.size()) {
        f.selected.clear(); f.selectionAnchor = -1;
        return;
    }
    int gi = active_group_for_frame(f.frameIndex);
    int n = gi >= 0 ? (int)gCfg.groups[gi].items.size() : 0;
    std::sort(f.selected.begin(), f.selected.end());
    f.selected.erase(std::unique(f.selected.begin(), f.selected.end()), f.selected.end());
    f.selected.erase(std::remove_if(f.selected.begin(), f.selected.end(),
        [&](int i) { return i < 0 || i >= n; }), f.selected.end());
    if (f.selectionAnchor < 0 || f.selectionAnchor >= n) f.selectionAnchor = -1;
    if (f.clickCollapseIndex < 0 || f.clickCollapseIndex >= n) {
        f.clickCollapse = false; f.clickCollapseIndex = -1;
    }
}

// Item indexes in display order (row, then column), used for Shift range select.
static std::vector<int> display_order(int gi, const FrameCfg& fr) {
    std::vector<int> out;
    if (gi < 0 || gi >= (int)gCfg.groups.size()) return out;
    const DeskGroup& g = gCfg.groups[gi];
    out.reserve(g.items.size());
    for (int i = 0; i < (int)g.items.size(); ++i) out.push_back(i);
    std::sort(out.begin(), out.end(), [&](int a, int b) {
        const DeskItem& ia = g.items[a];
        const DeskItem& ib = g.items[b];
        if (ia.row != ib.row) return ia.row < ib.row;
        return ia.col < ib.col;
    });
    return out;
}

static void select_all_visible(Frame& f) {
    if (f.frameIndex < 0 || f.frameIndex >= (int)gCfg.frames.size()) return;
    FrameCfg& fr = gCfg.frames[f.frameIndex];
    int gi = active_tab_group(fr);
    if (gi < 0 || fr.collapsed) { clear_selection(f); return; }
    std::vector<int> map;
    tiles_for(gCfg.groups[gi], fr, &map, f.scrollRow);
    f.selected = map;
    std::sort(f.selected.begin(), f.selected.end());
    f.selected.erase(std::unique(f.selected.begin(), f.selected.end()), f.selected.end());
    f.selectionAnchor = f.selected.empty() ? -1 : f.selected.front();
    f.clickCollapse = false;
}

static void select_range(Frame& f, int to) {
    FrameCfg& fr = gCfg.frames[f.frameIndex];
    int gi = active_tab_group(fr);
    if (gi < 0 || to < 0 || to >= (int)gCfg.groups[gi].items.size()) return;
    int anchor = f.selectionAnchor;
    if (anchor < 0 || anchor >= (int)gCfg.groups[gi].items.size()) anchor = to;
    auto order = display_order(gi, fr);
    int pa = -1, pb = -1;
    for (int i = 0; i < (int)order.size(); ++i) {
        if (order[i] == anchor) pa = i;
        if (order[i] == to) pb = i;
    }
    if (pa < 0 || pb < 0) { f.selected = { to }; return; }
    if (pa > pb) std::swap(pa, pb);
    f.selected.clear();
    for (int i = pa; i <= pb; ++i) f.selected.push_back(order[i]);
    std::sort(f.selected.begin(), f.selected.end());
    f.selectionAnchor = anchor;
    f.clickCollapse = false;
}

static std::vector<ui::TabLabel> tab_labels(const FrameCfg& fr) {
    std::vector<ui::TabLabel> out;
    for (size_t i = 0; i < fr.tabs.size(); ++i) {
        int gi = fr.tabs[i];
        if (gi < 0 || gi >= (int)gCfg.groups.size()) continue;
        ui::TabLabel tl;
        tl.name = desk::utf8_to_wide(gCfg.groups[gi].name);
        tl.active = ((int)i == fr.active);
        tl.count = (int)gCfg.groups[gi].items.size();
        out.push_back(std::move(tl));
    }
    return out;
}

// Which window edges/corners is this client point on? The bottom-right grip is
// treated as a corner. Border width follows the frame zoom level.
static int resize_edges_at(const Frame& f, POINT local) {
    if (f.frameIndex < 0 || f.frameIndex >= (int)gCfg.frames.size()) return RE_NONE;
    const FrameCfg& fr = gCfg.frames[f.frameIndex];
    if (fr.collapsed) return RE_NONE;
    SIZE s = frame_size(fr);
    int bw = s.cx - ui::SHADOW;
    int bh = s.cy - ui::SHADOW;
    int edge = std::max(5, ui::SHADOW - 1);
    int grip = std::max(22, ui::CELL_W / 4);
    int e = RE_NONE;
    if (local.y >= 0 && local.y <= bh) {
        if (local.x >= 0 && local.x <= edge) e |= RE_LEFT;
        if (local.x >= bw - edge && local.x <= bw) e |= RE_RIGHT;
    }
    if (local.x >= 0 && local.x <= bw) {
        if (local.y >= 0 && local.y <= edge) e |= RE_TOP;
        if (local.y >= bh - edge && local.y <= bh) e |= RE_BOTTOM;
    }
    if (local.x >= bw - grip && local.x <= bw &&
        local.y >= bh - grip && local.y <= bh)
        e |= RE_RIGHT | RE_BOTTOM;
    return e;
}

static void update_marquee_selection(Frame& f, POINT local) {
    f.marqueeEnd = local;
    int l = std::min(f.marqueeStart.x, local.x);
    int r = std::max(f.marqueeStart.x, local.x);
    int t = std::min(f.marqueeStart.y, local.y);
    int b = std::max(f.marqueeStart.y, local.y);
    std::vector<int> sel = f.marqueeBase;
    int gi = active_group_for_frame(f.frameIndex);
    if (gi >= 0) {
        const FrameCfg& fr = gCfg.frames[f.frameIndex];
        std::vector<int> map;
        auto tiles = tiles_for(gCfg.groups[gi], fr, &map, f.scrollRow);
        for (size_t i = 0; i < tiles.size(); ++i) {
            RECT tr = ui::tile_rect(tiles[i].col, tiles[i].row, (int)fr.tabs.size());
            if (tr.left < r && tr.right > l && tr.top < b && tr.bottom > t)
                sel.push_back(map[i]);
        }
    }
    std::sort(sel.begin(), sel.end());
    sel.erase(std::unique(sel.begin(), sel.end()), sel.end());
    f.selected = std::move(sel);
    f.selectionAnchor = f.selected.empty() ? -1 : f.selected.front();
    f.hoverIndex = -1;
}

static void redraw(Frame& f) {
    if (!f.hwnd || !IsWindow(f.hwnd)) return;
    if (f.frameIndex >= (int)gCfg.frames.size()) return;
    normalize_selection(f);
    const FrameCfg& fr = gCfg.frames[f.frameIndex];
    int gi = active_tab_group(fr);
    SIZE s = frame_size(fr);
    int drawW = s.cx, drawH = s.cy;
    float arrowP = fr.collapsed ? 1.0f : 0.0f;
    if (f.collapseAnim) {
        RECT rc{};
        if (GetWindowRect(f.hwnd, &rc)) {
            if (rc.right > rc.left) drawW = rc.right - rc.left;
            if (rc.bottom > rc.top) drawH = rc.bottom - rc.top;
        }
        const int tc = (int)fr.tabs.size();
        const int fullH = ui::frame_height(fr.rows, tc);
        const int collapsedH = ui::TITLE_H + (tc > 1 ? ui::TAB_H : 0) + ui::SHADOW;
        if (fullH > collapsedH)
            arrowP = clamp01((float)(fullH - drawH) / (float)(fullH - collapsedH));
    }
    int hover = -1, drag = -1;
    std::vector<int> map;
    std::vector<ui::Tile> tiles;
    std::vector<int> selectedTiles;
    if (gi >= 0) {
        tiles = tiles_for(gCfg.groups[gi], fr, &map, f.scrollRow);
        if (f.reorderP < 0.999f && !f.reorderFrom.empty()) {
            const int tabCount = (int)fr.tabs.size();
            const float rem = 1.0f - f.reorderP;
            for (size_t i = 0; i < tiles.size() && i < map.size(); ++i) {
                const DeskItem& item = gCfg.groups[gi].items[map[i]];
                auto it = f.reorderFrom.find(item.path);
                if (it == f.reorderFrom.end()) continue;
                RECT oldR = ui::tile_rect(it->second.x, it->second.y - f.scrollRow, tabCount);
                RECT newR = ui::tile_rect(tiles[i].col, tiles[i].row, tabCount);
                tiles[i].offsetX = (float)(oldR.left - newR.left) * rem;
                tiles[i].offsetY = (float)(oldR.top - newR.top) * rem;
            }
        }
        for (size_t i = 0; i < map.size(); ++i) {
            if (map[i] == f.hoverIndex) hover = (int)i;
            if (map[i] == f.dragIndex && f.dragActive) drag = (int)i;
            if (selection_has(f.selected, map[i])) selectedTiles.push_back((int)i);
        }
    }
    std::wstring title = gi >= 0 ? desk::utf8_to_wide(gCfg.groups[gi].name) : L"收纳框";
    if (fr.tabs.size() > 1) {
        wchar_t tail[32];
        swprintf(tail, 32, L"  ·  %d 个分类", (int)fr.tabs.size());
        title += tail;
    }
    int totalRows = gi >= 0 ? layout_rows(gCfg.groups[gi], fr) : fr.rows;
    RECT marquee{};
    if (f.marqueeActive) {
        RECT r{ f.marqueeStart.x, f.marqueeStart.y, f.marqueeEnd.x, f.marqueeEnd.y };
        marquee.left = std::min(r.left, r.right);
        marquee.right = std::max(r.left, r.right);
        marquee.top = std::min(r.top, r.bottom);
        marquee.bottom = std::max(r.top, r.bottom);
    }
    ui::paint_layered(f.hwnd, drawW, drawH, [&](HDC hdc) {
        ui::draw_frame(hdc, drawW, drawH, title, fr.theme, fr.custom_color, fr.use_custom,
                       fr.opacity, fr.collapsed, tab_labels(fr), tiles,
                       hover, drag, f.dropActive, f.tabBtnHover,
                       f.pulse, f.landTile, f.landP,
                       f.scrollRow, totalRows, fr.rows,
                       selectedTiles, f.marqueeActive ? &marquee : nullptr,
                       f.collapseAnim, arrowP);
    });
}

static void position_frame(Frame& f) {
    if (f.frameIndex >= (int)gCfg.frames.size()) return;
    const FrameCfg& fr = gCfg.frames[f.frameIndex];
    int gi = active_tab_group(fr);
    if (gi >= 0)
        f.scrollRow = std::clamp(f.scrollRow, 0, scroll_limit(fr, gCfg.groups[gi]));
    SIZE s = frame_size(fr);
    SetWindowPos(f.hwnd, nullptr, fr.x, fr.y, s.cx, s.cy,
                 SWP_NOACTIVATE | SWP_NOZORDER);
    redraw(f);
}

// Apply one resize delta. The opposite edge stays fixed (normal window resize),
// the grid size snaps to whole cells, and the frame never leaves its monitor.
static void apply_frame_resize(Frame& f, int dx, int dy) {
    if (f.frameIndex < 0 || f.frameIndex >= (int)gCfg.frames.size()) return;
    FrameCfg& fr = gCfg.frames[f.frameIndex];
    int edges = f.resizeEdges;
    if (edges == RE_NONE) return;
    int tabCount = (int)fr.tabs.size();
    int cols = f.startCols, rows = f.startRows;

    RECT work{ 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    MONITORINFO mi{}; mi.cbSize = sizeof(mi);
    HMONITOR mon = MonitorFromRect(&f.resizeStartRect, MONITOR_DEFAULTTONEAREST);
    if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;

    int dw = (edges & RE_RIGHT) ? dx : ((edges & RE_LEFT) ? -dx : 0);
    int dh = (edges & RE_BOTTOM) ? dy : ((edges & RE_TOP) ? -dy : 0);
    if (edges & (RE_LEFT | RE_RIGHT)) {
        cols = std::clamp(f.startCols + (dw + ui::CELL_W / 2) / ui::CELL_W, 1, 10);
        int maxWidth = (edges & RE_LEFT)
            ? f.resizeStartRect.right - work.left
            : work.right - f.resizeStartRect.left;
        int maxCols = std::max(1, (maxWidth - ui::PAD_X * 2 - ui::SHADOW) / ui::CELL_W);
        cols = std::min(cols, maxCols);
    }
    if (edges & (RE_TOP | RE_BOTTOM)) {
        rows = std::clamp(f.startRows + (dh + ui::CELL_H / 2) / ui::CELL_H, 1, 12);
        int overhead = ui::content_top(tabCount) + ui::PAD_Y + ui::PAD_BOTTOM + ui::SHADOW;
        int maxHeight = (edges & RE_TOP)
            ? f.resizeStartRect.bottom - work.top
            : work.bottom - f.resizeStartRect.top;
        int maxRows = std::max(1, (maxHeight - overhead) / ui::CELL_H);
        rows = std::min(rows, maxRows);
    }

    int fw = ui::frame_width(cols);
    int fh = ui::frame_height(rows, tabCount);
    int nx = (edges & RE_LEFT) ? f.resizeStartRect.right - fw : f.resizeStartRect.left;
    int ny = (edges & RE_TOP) ? f.resizeStartRect.bottom - fh : f.resizeStartRect.top;
    nx = std::clamp(nx, (int)work.left, std::max((int)work.left, (int)work.right - fw));
    ny = std::clamp(ny, (int)work.top, std::max((int)work.top, (int)work.bottom - fh));
    if (cols == fr.cols && rows == fr.rows && nx == fr.x && ny == fr.y) return;
    fr.cols = cols; fr.rows = rows; fr.x = nx; fr.y = ny;
    int gi = active_tab_group(fr);
    if (gi >= 0) auto_layout(gCfg.groups[gi], fr);
    position_frame(f);
}

// A stacked frame resizes to fit whichever tab is currently shown.
static void fit_rows(FrameCfg& fr) {
    if (!fr.auto_rows) return;
    int gi = active_tab_group(fr);
    if (gi < 0) return;
    int screenH = (int)GetSystemMetrics(SM_CYSCREEN);
    int overhead = ui::content_top((int)fr.tabs.size()) + ui::PAD_Y + ui::PAD_BOTTOM + ui::SHADOW;
    int maxRows = std::clamp((screenH - fr.y - overhead) / ui::CELL_H, 2, 10);
    int n = (int)gCfg.groups[gi].items.size();
    fr.rows = std::clamp((n + fr.cols - 1) / fr.cols, 2, maxRows);
    auto_layout(gCfg.groups[gi], fr);
}

static Frame* frame_by_index(int fi) {
    for (auto& f : gFrames) if (f.frameIndex == fi) return &f;
    return nullptr;
}

// Two frames stacked vertically: the lower one's top edge sits on the upper
// one's bottom edge and they share horizontal space.
static bool is_below(const RECT& upper, const RECT& lower) {
    return abs(lower.top - upper.bottom) <= 2 &&
           std::min(upper.right, lower.right) > std::max(upper.left, lower.left);
}

// Collapsing / expanding a frame changes its height. Move the whole vertical
// chain below it by the same delta so snapped frames stay glued together and
// no empty gap (or overlap) is left behind. With animations on, both the frame
// height and the followers are interpolated over ~220 ms.
static void toggle_collapsed(Frame& f) {
    if (f.frameIndex < 0 || f.frameIndex >= (int)gCfg.frames.size() || !f.hwnd) return;
    // One collapse at a time. Clicking the same frame again is allowed and
    // reverses its animation from the current height.
    for (auto& ff : gFrames)
        if (ff.collapseAnim && &ff != &f) return;
    RECT oldRect{};
    if (!GetWindowRect(f.hwnd, &oldRect)) return;
    const int oldH = oldRect.bottom - oldRect.top;
    FrameCfg& fr = gCfg.frames[f.frameIndex];
    fr.collapsed = !fr.collapsed;
    const int targetH = frame_size(fr).cy;
    const int delta = targetH - oldH;

    std::vector<RECT> rectByFi(gCfg.frames.size());
    for (auto& ff : gFrames) {
        if (ff.frameIndex < 0 || ff.frameIndex >= (int)gCfg.frames.size() || !ff.hwnd) continue;
        GetWindowRect(ff.hwnd, &rectByFi[ff.frameIndex]);
    }
    std::vector<bool> seen(gCfg.frames.size(), false);
    std::vector<int> moved;
    std::queue<int> q;
    if (f.frameIndex < (int)seen.size()) { seen[f.frameIndex] = true; q.push(f.frameIndex); }
    while (!q.empty()) {
        int cur = q.front(); q.pop();
        for (int j = 0; j < (int)gCfg.frames.size(); ++j) {
            if (seen[j]) continue;
            if (!is_below(rectByFi[cur], rectByFi[j])) continue;
            seen[j] = true;
            moved.push_back(j);
            q.push(j);
        }
    }
    std::vector<int> followerY;
    followerY.reserve(moved.size());
    for (int fi : moved) {
        Frame* lower = frame_by_index(fi);
        RECT rc{};
        followerY.push_back(lower && GetWindowRect(lower->hwnd, &rc) ? rc.top : gCfg.frames[fi].y);
    }

    if (!gCfg.settings.animations || delta == 0) {
        for (size_t i = 0; i < moved.size(); ++i)
            gCfg.frames[moved[i]].y = followerY[i] + delta;
        if (Frame* self = frame_by_index(f.frameIndex)) position_frame(*self);
        for (int fi : moved)
            if (Frame* lower = frame_by_index(fi)) position_frame(*lower);
        save_config(gCfg);
        return;
    }

    f.collapseAnim = true;
    f.collapseT0 = GetTickCount();
    f.collapseFromH = oldH;
    f.collapseToH = targetH;
    f.collapseFollowers = std::move(moved);
    f.collapseFollowerFromY = std::move(followerY);
    ensure_anim_timer();
    redraw(f);
}

static void redraw_all() { for (auto& f : gFrames) redraw(f); }
static void save_and_redraw() { save_config(gCfg); redraw_all(); }

// ---------------------------------------------------------------------------
// Animation clock (one 16 ms timer on the message-only main window, so it also
// runs while Windows owns the modal HTCAPTION move loop).
// ---------------------------------------------------------------------------
static bool anim_busy() {
    if (gGhostAnim.active) return true;
    if (gGuideSt.alpha > 0.001f) return true;
    for (auto& f : gFrames)
        if (f.collapseAnim || f.pulse > 0.001f || f.landP < 0.999f ||
            f.reorderP < 0.999f) return true;
    return false;
}
static void ensure_anim_timer() {
    if (!gAnimTimer && gMain) { SetTimer(gMain, IDT_ANIM, 16, nullptr); gAnimTimer = true; }
}

static void paint_ghost_frame(float scale, float alpha) {
    if (!gGhost) return;
    ui::paint_layered(gGhost, 128, 84, [&](HDC dc) {
        ui::draw_ghost(dc, 128, 84, gGhostAnim.icon, gGhostAnim.label, scale, alpha);
    });
    ShowWindow(gGhost, SW_SHOWNOACTIVATE);
}

static void start_ghost_anim(const std::wstring& label, HICON icon, POINT screen) {
    if (!gGhost) {
        gGhost = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            CLASS_GHOST, nullptr, WS_POPUP, 0, 0, 128, 84, nullptr, nullptr, gInst, nullptr);
        if (!gGhost) return;
    }
    gGhostAnim = GhostAnim{};
    gGhostAnim.label = label;
    gGhostAnim.icon = icon;
    gGhostAnim.pos = gGhostAnim.target = screen;
    if (gCfg.settings.animations) {
        gGhostAnim.active = true;
        gGhostAnim.t0 = GetTickCount();
        ensure_anim_timer();
        paint_ghost_frame(0.80f, 0.0f);
        SetWindowPos(gGhost, HWND_TOPMOST, screen.x + 14, screen.y + 14, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE);
    } else {
        paint_ghost_frame(1.0f, 1.0f);
        SetWindowPos(gGhost, HWND_TOPMOST, screen.x + 14, screen.y + 14, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

static void aim_ghost(POINT screen) {
    if (!gGhost) return;
    gGhostAnim.target = screen;
    if (gGhostAnim.active) { ensure_anim_timer(); return; }
    gGhostAnim.pos = screen;
    SetWindowPos(gGhost, HWND_TOPMOST, screen.x + 14, screen.y + 14, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE);
}

static void paint_guide(float alpha) {
    const RECT& r = gGuideSt.rc;
    bool v = gGuideSt.vertical;
    int w = v ? 18 : (r.right - r.left);
    int h = v ? (r.bottom - r.top) : 18;
    if (w <= 0 || h <= 0 || !gCfg.settings.animations) return;
    if (!gGuide) {
        gGuide = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            CLASS_GUIDE, nullptr, WS_POPUP, 0, 0, w, h, nullptr, nullptr, gInst, nullptr);
        if (!gGuide) return;
    }
    SetWindowPos(gGuide, HWND_TOPMOST, v ? r.left - 9 : r.left, v ? r.top : r.top - 9,
                 w, h, SWP_NOACTIVATE);
    ui::paint_layered(gGuide, w, h, [&](HDC dc) {
        ui::draw_snap_guide(dc, w, h, v, alpha);
    });
    ShowWindow(gGuide, SW_SHOWNOACTIVATE);
}

static void show_snap_guide(const SnapResult& s) {
    if (!gCfg.settings.animations || !s.found) return;
    gGuideSt.on = true;
    gGuideSt.rc = s.guide;
    gGuideSt.vertical = s.vertical;
    ensure_anim_timer();
    paint_guide(gGuideSt.alpha);
}
static void hide_snap_guide() {
    if (!gGuideSt.on && gGuideSt.alpha <= 0.001f) return;
    gGuideSt.on = false;
    ensure_anim_timer();
}

static void pulse_frame(int fi) {
    if (!gCfg.settings.animations) return;
    Frame* f = frame_by_index(fi);
    if (!f) return;
    f->pulse = 1.0f;
    f->pulseT0 = GetTickCount();
    ensure_anim_timer();
    redraw(*f);
}
static void land_tile(int fi, int tile) {
    if (!gCfg.settings.animations || tile < 0) return;
    Frame* f = frame_by_index(fi);
    if (!f) return;
    f->landTile = tile;
    f->landP = 0.0f;
    f->landT0 = GetTickCount();
    ensure_anim_timer();
    redraw(*f);
}

static void tick_collapse(Frame& f, DWORD now) {
    if (!f.collapseAnim || f.frameIndex < 0 || f.frameIndex >= (int)gCfg.frames.size()) return;
    FrameCfg& fr = gCfg.frames[f.frameIndex];
    const float p = clamp01((float)(now - f.collapseT0) / 220.0f);
    const bool done = p >= 1.0f;
    const float e = done ? 1.0f : ease_out(p);
    SIZE s = frame_size(fr);
    int h = done ? f.collapseToH
                 : f.collapseFromH + (int)std::lround((f.collapseToH - f.collapseFromH) * e);
    SetWindowPos(f.hwnd, nullptr, fr.x, fr.y, s.cx, h, SWP_NOACTIVATE | SWP_NOZORDER);
    const int delta = f.collapseToH - f.collapseFromH;
    for (size_t k = 0; k < f.collapseFollowers.size(); ++k) {
        int fi = f.collapseFollowers[k];
        Frame* lower = frame_by_index(fi);
        if (!lower || fi < 0 || fi >= (int)gCfg.frames.size()) continue;
        FrameCfg& lc = gCfg.frames[fi];
        int y = done ? f.collapseFollowerFromY[k] + delta
                     : f.collapseFollowerFromY[k] + (int)std::lround((float)delta * e);
        lc.y = y;
        SIZE ls = frame_size(lc);
        SetWindowPos(lower->hwnd, nullptr, lc.x, y, ls.cx, ls.cy,
                     SWP_NOACTIVATE | SWP_NOZORDER);
    }
    if (done) {
        f.collapseAnim = false;
        save_config(gCfg);
    }
}

static void anim_tick() {
    DWORD now = GetTickCount();
    if (gGhostAnim.active) {
        float p = clamp01((float)(now - gGhostAnim.t0) / 160.0f);
        float e = ease_out(p);
        float scale = 0.80f + 0.20f * e + 0.06f * (1.0f - p) * p * 4.0f;
        gGhostAnim.pos.x += (int)((gGhostAnim.target.x - gGhostAnim.pos.x) * 0.42f);
        gGhostAnim.pos.y += (int)((gGhostAnim.target.y - gGhostAnim.pos.y) * 0.42f);
        if (gGhost)
            SetWindowPos(gGhost, HWND_TOPMOST, gGhostAnim.pos.x + 14, gGhostAnim.pos.y + 14,
                         0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        paint_ghost_frame(scale, e);
        if (p >= 1.0f) gGhostAnim.active = false;
    }
    if (gGuideSt.on) gGuideSt.alpha = gGuideSt.alpha + 0.20f > 1.0f ? 1.0f : gGuideSt.alpha + 0.20f;
    else gGuideSt.alpha = gGuideSt.alpha - 0.16f < 0.0f ? 0.0f : gGuideSt.alpha - 0.16f;
    if (gGuideSt.alpha > 0.001f) paint_guide(gGuideSt.alpha);
    else if (gGuide) ShowWindow(gGuide, SW_HIDE);

    for (auto& f : gFrames) {
        bool changed = false;
        if (f.collapseAnim) {
            tick_collapse(f, now);
            changed = true;
        }
        if (f.pulse > 0.0f) {
            float p = clamp01((float)(now - f.pulseT0) / 360.0f);
            f.pulse = (p >= 1.0f) ? 0.0f : 1.0f - p;
            changed = true;
        }
        if (f.landP < 1.0f) {
            float p = clamp01((float)(now - f.landT0) / 250.0f);
            f.landP = ease_out(p);
            if (p >= 1.0f) { f.landP = 1.0f; f.landTile = -1; }
            changed = true;
        }
        if (f.reorderP < 1.0f) {
            float p = clamp01((float)(now - f.reorderT0) / 220.0f);
            f.reorderP = ease_out(p);
            if (p >= 1.0f) { f.reorderP = 1.0f; f.reorderFrom.clear(); }
            changed = true;
        }
        if (changed) redraw(f);
    }
    if (!anim_busy() && gAnimTimer) { KillTimer(gMain, IDT_ANIM); gAnimTimer = false; }
}

// ---------------------------------------------------------------------------
// Edge snapping: while a frame is dragged, pull it flush against a nearby
// frame's edge (and optionally align the other axis for a corner fit).
// ---------------------------------------------------------------------------
static SnapResult compute_snap(int fi, const RECT& rc, int D = 18) {
    SnapResult best{};
    if (!gCfg.settings.snap_enabled) return best;
    const int ALIGN = 24;   // corner-align tolerance on the other axis
    int bestScore = INT_MAX;
    auto consider = [&](int dx, int dy, const RECT& gl, bool vert, int score) {
        if (score < bestScore) {
            bestScore = score;
            SnapResult r{}; r.found = true; r.dx = dx; r.dy = dy;
            r.guide = gl; r.vertical = vert; best = r;
        }
    };
    for (int j = 0; j < (int)gCfg.frames.size(); ++j) {
        if (j == fi) continue;
        Frame* of = frame_by_index(j);
        if (!of) continue;
        RECT o{}; GetWindowRect(of->hwnd, &o);
        int ovY = std::min(rc.bottom, o.bottom) - std::max(rc.top, o.top);
        int ovX = std::min(rc.right, o.right) - std::max(rc.left, o.left);
        if (ovY > -D) {                       // left/right neighbours
            int dxs[2] = { o.left - rc.right, o.right - rc.left };
            int linex[2] = { o.left, o.right };
            for (int k = 0; k < 2; ++k) {
                if (abs(dxs[k]) > D) continue;
                int dy = 0;
                int d1 = abs(rc.top - o.top), d2 = abs(rc.bottom - o.bottom);
                if (d1 <= ALIGN && d1 <= d2) dy = o.top - rc.top;
                else if (d2 <= ALIGN) dy = o.bottom - rc.bottom;
                RECT gl{ linex[k], std::min(rc.top, o.top), linex[k], std::max(rc.bottom, o.bottom) };
                consider(dxs[k], dy, gl, true, abs(dxs[k]) + abs(dy));
            }
        }
        if (ovX > -D) {                       // top/bottom neighbours
            int dys[2] = { o.top - rc.bottom, o.bottom - rc.top };
            int liney[2] = { o.top, o.bottom };
            for (int k = 0; k < 2; ++k) {
                if (abs(dys[k]) > D) continue;
                int dx = 0;
                int d1 = abs(rc.left - o.left), d2 = abs(rc.right - o.right);
                if (d1 <= ALIGN && d1 <= d2) dx = o.left - rc.left;
                else if (d2 <= ALIGN) dx = o.right - rc.right;
                RECT gl{ std::min(rc.left, o.left), liney[k], std::max(rc.right, o.right), liney[k] };
                consider(dx, dys[k], gl, false, abs(dx) + abs(dys[k]));
            }
        }
    }
    return best;
}

// Play a short "landed" animation on the frame that just received an item.
static void animate_landing(int fi, int gi) {
    if (fi < 0 || gi < 0 || gi >= (int)gCfg.groups.size()) return;
    if (fi >= (int)gCfg.frames.size()) return;
    pulse_frame(fi);
    int last = (int)gCfg.groups[gi].items.size() - 1;
    if (last < 0) return;
    Frame* f = frame_by_index(fi);
    std::vector<int> map;
    auto tiles = tiles_for(gCfg.groups[gi], gCfg.frames[fi], &map, f ? f->scrollRow : 0);
    for (size_t i = 0; i < map.size(); ++i)
        if (map[i] == last) { land_tile(fi, (int)i); break; }
}

static void add_paths(int fi, const std::vector<std::wstring>& paths) {
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return;
    FrameCfg& fr = gCfg.frames[fi];
    int gi = active_tab_group(fr);
    if (gi < 0) return;
    DeskGroup& g = gCfg.groups[gi];
    bool changed = false;
    std::vector<std::wstring> failed;
    for (const auto& p : paths) {
        std::string u = desk::wide_to_utf8(p);
        bool exists = false;
        for (const auto& g2 : gCfg.groups)
            for (const auto& it : g2.items) if (it.path == u) { exists = true; break; }
        if (exists) continue;

        DeskItem di;
        if (is_desktop_top_level_path(p)) {
            std::wstring newPath, origin;
            if (!move_desktop_path_to_library(gCfg, p, newPath, origin)) {
                failed.push_back(p);
                continue;
            }
            di.path = desk::wide_to_utf8(newPath);
            di.origin = desk::wide_to_utf8(origin);
        } else {
            di.path = u;
        }
        g.items.push_back(std::move(di));
        changed = true;
    }
    if (changed) {
        auto_layout(g, fr);
        save_config(gCfg);
        Frame* f = frame_by_index(fi);
        if (f) position_frame(*f);
        refresh_native_icon_visibility();
        animate_landing(fi, gi);
    }
    if (!failed.empty()) {
        std::wstring msg = L"有 " + std::to_wstring(failed.size()) +
            L" 个项目没有移入，原位置保持不变：\n";
        for (const auto& p : failed)
            msg += L"  • " + desk::display_name(p) + L"\n";
        MessageBoxW(gMain, msg.c_str(), L"移入失败", MB_OK | MB_ICONWARNING);
    }
}

static void first_run_setup() {
    gCfg = default_config();
    auto files = desk::enum_desktop_files();
    for (const auto& p : files) {
        int gi = classify_path(p, gCfg);
        if (gi < 0) gi = (int)gCfg.groups.size() - 1;
        DeskItem di; di.path = desk::wide_to_utf8(p);
        gCfg.groups[gi].items.push_back(di);
    }
    // Factory layout: one frame with the categories as tabs. If the user has
    // more than six custom groups, flow into additional frames (six tabs each).
    std::vector<int> nonempty;
    for (size_t gi = 0; gi < gCfg.groups.size(); ++gi)
        if (!gCfg.groups[gi].items.empty()) nonempty.push_back((int)gi);
    if (nonempty.empty() && !gCfg.groups.empty()) nonempty.push_back(0);
    int screenW = (int)GetSystemMetrics(SM_CXSCREEN);
    int screenH = (int)GetSystemMetrics(SM_CYSCREEN);
    int x0 = 40, y0 = 48, gap = 28;
    int needFrames = std::max(1, ((int)nonempty.size() + 5) / 6);
    int maxFrames = std::max(1, (screenW - x0) / (ui::frame_width(5) + gap));
    int frameCount = std::min(needFrames, maxFrames);
    const int presets[] = { 0, 2, 3 };
    int pos = 0, base = (int)nonempty.size() / frameCount;
    int extra = (int)nonempty.size() % frameCount;
    for (int fi = 0; fi < frameCount; ++fi) {
        FrameCfg fr;
        fr.cols = 5;
        int count = base + (fi < extra ? 1 : 0);
        int maxItems = 0;
        for (int k = 0; k < count && pos < (int)nonempty.size(); ++k, ++pos) {
            int gi = nonempty[pos];
            fr.tabs.push_back(gi);
            maxItems = std::max(maxItems, (int)gCfg.groups[gi].items.size());
        }
        if (fr.tabs.empty()) continue;
        int tabCount = std::min((int)fr.tabs.size(), 6);
        int maxRows = (screenH - y0 - ui::content_top(tabCount) - ui::PAD_Y -
                       ui::PAD_BOTTOM - ui::SHADOW) / ui::CELL_H;
        maxRows = std::clamp(maxRows, 2, 8);
        fr.rows = std::clamp((maxItems + fr.cols - 1) / fr.cols, 2, maxRows);
        fr.theme = presets[fi % 3];
        fr.x = x0 + fi * (ui::frame_width(fr.cols) + gap);
        fr.y = y0;
        gCfg.frames.push_back(fr);
    }
    if (gCfg.frames.empty()) {
        FrameCfg fr; fr.tabs.push_back(0);
        gCfg.frames.push_back(fr);
    }
    for (auto& fr : gCfg.frames)
        for (int gi : fr.tabs) auto_layout(gCfg.groups[gi], fr);
    gCfg.initialized = true;
    save_config(gCfg);
}

// ---------------------------------------------------------------------------
// Frame stacking / merging
// ---------------------------------------------------------------------------
static void rebuild_frames();

static bool rect_overlap(const RECT& a, const RECT& b) {
    return !(a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top);
}
static int overlap_area(const RECT& a, const RECT& b) {
    int w = std::min(a.right, b.right) - std::max(a.left, b.left);
    int h = std::min(a.bottom, b.bottom) - std::max(a.top, b.top);
    return (w > 0 && h > 0) ? w * h : 0;
}

// Dragging frame fi onto another frame merges them into a tabbed stack.
static void try_merge_frame(int fi) {
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return;
    RECT rc{};
    Frame* f = frame_by_index(fi);
    if (!f) return;
    GetWindowRect(f->hwnd, &rc);
    int best = -1, bestArea = 0;
    for (int j = 0; j < (int)gCfg.frames.size(); ++j) {
        if (j == fi) continue;
        Frame* o = frame_by_index(j);
        if (!o) continue;
        RECT orc{}; GetWindowRect(o->hwnd, &orc);
        if (!rect_overlap(rc, orc)) continue;
        int area = overlap_area(rc, orc);
        int selfArea = (rc.right - rc.left) * (rc.bottom - rc.top);
        int otherArea = (orc.right - orc.left) * (orc.bottom - orc.top);
        if (area * 100 < std::min(selfArea, otherArea) * 35) continue;  // >35% of the smaller
        if (area > bestArea) { bestArea = area; best = j; }
    }
    if (best < 0) return;
    FrameCfg& src = gCfg.frames[fi];
    FrameCfg& dst = gCfg.frames[best];
    for (int t : src.tabs) dst.tabs.push_back(t);
    dst.active = (int)dst.tabs.size() - 1;
    dst.collapsed = false;
    gCfg.frames.erase(gCfg.frames.begin() + fi);
    for (auto& fr : gFrames) if (fr.frameIndex > fi) --fr.frameIndex;
    save_config(gCfg);
    rebuild_frames();
}

static void new_frame() {
    int gi = (int)gCfg.groups.size();
    DeskGroup g;
    wchar_t b[64]; swprintf(b, 64, L"分组 %d", gi + 1);
    g.name = desk::wide_to_utf8(b);
    gCfg.groups.push_back(g);
    FrameCfg fr;
    fr.tabs.push_back(gi);
    fr.theme = (int)gCfg.frames.size() % (ui::theme_count() - 1);
    int screenW = (int)GetSystemMetrics(SM_CXSCREEN);
    int screenH = (int)GetSystemMetrics(SM_CYSCREEN);
    int x = 60, y = 60;
    for (const auto& e : gCfg.frames) { x = e.x + 34; y = e.y + 34; }
    if (x + ui::frame_width(fr.cols) > screenW) x = 60;
    if (y + 300 > screenH) y = 60;
    fr.x = x; fr.y = y;
    gCfg.frames.push_back(fr);
    save_config(gCfg);
    rebuild_frames();
}

// Split a tab out into its own window. tab<0 = active tab; at.x<0 = offset from source.
static void detach_tab(int fi, int tab = -1, POINT at = { -1, -1 }) {
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return;
    FrameCfg& fr = gCfg.frames[fi];
    if (fr.tabs.size() <= 1) return;
    int t = (tab < 0) ? std::clamp(fr.active, 0, (int)fr.tabs.size() - 1) : tab;
    if (t < 0 || t >= (int)fr.tabs.size()) return;
    int gi = fr.tabs[t];
    FrameCfg nf = fr;
    nf.tabs.clear(); nf.tabs.push_back(gi); nf.active = 0;
    nf.collapsed = false;
    SIZE sz = frame_size(nf);
    int sw = (int)GetSystemMetrics(SM_CXSCREEN), sh = (int)GetSystemMetrics(SM_CYSCREEN);
    if (at.x >= 0) { nf.x = at.x - 60; nf.y = at.y - ui::TITLE_H / 2; }
    else { nf.x = fr.x + 40; nf.y = fr.y + 40; }
    nf.x = std::clamp(nf.x, 8, std::max(8, sw - (int)sz.cx - 8));
    nf.y = std::clamp(nf.y, 8, std::max(8, sh - (int)sz.cy - 8));
    fr.tabs.erase(fr.tabs.begin() + t);
    fr.active = std::clamp(fr.active, 0, (int)fr.tabs.size() - 1);
    fit_rows(fr);
    gCfg.frames.push_back(nf);
    save_config(gCfg);
    rebuild_frames();
    pulse_frame((int)gCfg.frames.size() - 1);
}

// Move a tab (a whole category) from one frame into another.
static void move_tab_to_frame(int srcFi, int tab, int dstFi) {
    if (srcFi == dstFi || srcFi < 0 || dstFi < 0 ||
        srcFi >= (int)gCfg.frames.size() || dstFi >= (int)gCfg.frames.size()) return;
    FrameCfg& sf = gCfg.frames[srcFi];
    if (sf.tabs.size() <= 1 || tab < 0 || tab >= (int)sf.tabs.size()) return;
    int gi = sf.tabs[tab];
    FrameCfg& df = gCfg.frames[dstFi];
    auto found = std::find(df.tabs.begin(), df.tabs.end(), gi);
    if (found != df.tabs.end()) {
        df.active = (int)(found - df.tabs.begin());
        df.collapsed = false;
        save_config(gCfg);
        Frame* f = frame_by_index(dstFi);
        if (f) { clear_selection(*f); position_frame(*f); }
        pulse_frame(dstFi);
        return;
    }
    df.tabs.push_back(gi);
    df.active = (int)df.tabs.size() - 1;
    df.collapsed = false;
    sf.tabs.erase(sf.tabs.begin() + tab);
    sf.active = std::clamp(sf.active, 0, (int)sf.tabs.size() - 1);
    fit_rows(sf);
    int pulseIndex = dstFi;
    if (sf.tabs.empty()) {
        gCfg.frames.erase(gCfg.frames.begin() + srcFi);
        for (auto& f : gFrames) if (f.frameIndex > srcFi) --f.frameIndex;
        if (dstFi > srcFi) --pulseIndex;
    }
    save_config(gCfg);
    rebuild_frames();
    pulse_frame(pulseIndex);
}

// ---------------------------------------------------------------------------
// Windows-style right-click menus (real shell menu merged with our commands)
// ---------------------------------------------------------------------------
static void handle_menu_command(int id);
static void show_image_viewer(const std::wstring& path);
static void open_item_path(const std::wstring& path);
static bool launch_pic_app(const std::wstring& path);

// ---------------------------------------------------------------------------
// 自更新（查 GitHub Release → 下载 → 自替换 → 重启）
// ---------------------------------------------------------------------------
static bool gUpdBusy = false;
static bool gUpdOk = false;
static upd::Latest gUpdLatest;
static std::wstring gUpdErr;
static std::wstring gUpdTag;

static DWORD WINAPI update_check_thread(LPVOID p) {
    int mode = (int)(INT_PTR)p;
    upd::Latest lt;
    std::wstring err;
    bool ok = upd::query_latest(L"XiaoUL", L"XiaoU-Desk", L"XiaoUDesk.exe", &lt, &err);
    gUpdLatest = lt;
    gUpdOk = ok;
    gUpdErr = err;
    if (gMain) PostMessageW(gMain, WM_UPDATE_RESULT, (WPARAM)mode, 0);
    return 0;
}

static DWORD WINAPI update_apply_thread(LPVOID) {
    std::wstring tmp = upd::temp_file(L"XiaoUDesk.new.exe");
    std::wstring err;
    std::wstring url = gUpdLatest.url;
    bool ok = upd::download_to(url, tmp, &err);
    gUpdErr = err;
    if (gMain) PostMessageW(gMain, WM_UPDATE_DONE, ok ? 1 : 0, 0);
    return 0;
}

static void start_update_check(bool silent) {
    if (gUpdBusy) return;
    gUpdBusy = true;
    CreateThread(nullptr, 0, update_check_thread, (LPVOID)(INT_PTR)(silent ? 2 : 1), 0, nullptr);
}


// Real Explorer verbs (open / delete / copy / properties ...) need an owner
// window that is actually on screen. gMain is a hidden 0x0 popup, and handing
// it to IContextMenu::InvokeCommand made those items silently do nothing, which
// is what made the right-click menu feel dead.
static HWND shell_owner_window() {
    if (gMenuFrame >= 0) {
        for (auto& f : gFrames)
            if (f.frameIndex == gMenuFrame && f.hwnd && IsWindowVisible(f.hwnd)) return f.hwnd;
    }
    for (auto& f : gFrames)
        if (f.hwnd && IsWindowVisible(f.hwnd)) return f.hwnd;
    return gMain;
}

// Run a popup menu and dispatch the picked id ourselves. Relying on WM_COMMAND
// meant a click could be swallowed whenever the modal menu loop and the hidden
// owner window got out of step.
static void track_menu(HMENU menu, HWND owner, int x, int y, UINT extraFlags) {
    int cmd = (int)TrackPopupMenuEx(
        menu, TPM_LEFTALIGN | TPM_TOPALIGN | extraFlags | TPM_RETURNCMD,
        x, y, owner, nullptr);
    DestroyMenu(menu);
    if (cmd) handle_menu_command(cmd);
}

static void show_group_menu(HWND hwnd, int fi, POINT pt);
static void show_assign_menu(HWND hwnd, int fi, POINT pt);

static void show_item_menu(HWND hwnd, int fi, int itemIndex, POINT pt) {
    gMenuFrame = fi;
    gMenuItem = itemIndex;
    gMenuTab = -1;
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return;
    int gi = active_tab_group(gCfg.frames[fi]);
    if (gi < 0 || itemIndex < 0 || itemIndex >= (int)gCfg.groups[gi].items.size()) return;
    Frame* f = frame_by_index(fi);
    if (!f) return;
    normalize_selection(*f);
    if (!selection_has(f->selected, itemIndex)) {
        f->selected = { itemIndex };
        f->selectionAnchor = itemIndex;
    }
    std::vector<int> chosen = f->selected;
    std::vector<std::wstring> paths;
    paths.reserve(chosen.size());
    for (int idx : chosen) {
        if (idx < 0 || idx >= (int)gCfg.groups[gi].items.size()) continue;
        paths.push_back(desk::utf8_to_wide(gCfg.groups[gi].items[idx].path));
    }
    if (paths.empty()) return;
    redraw(*f);

    HMENU menu = CreatePopupMenu();
    gShell.release();
    bool shell = paths.size() == 1
        ? desk::build_shell_menu(menu, paths[0], IDM_SHELL_BASE, gShell)
        : desk::build_shell_menu(menu, paths, IDM_SHELL_BASE, gShell);
    int revealPos = -1;
    if (shell) {
        // Explorer's own opencontaining command does nothing when invoked
        // from this menu owner. Replace that exact item in place with our
        // SHOpenFolderAndSelectItems implementation.
        int n = GetMenuItemCount(menu);
        for (int i = 0; i < n; ++i) {
            MENUITEMINFOW mii{};
            mii.cbSize = sizeof(mii);
            mii.fMask = MIIM_ID;
            if (!GetMenuItemInfoW(menu, i, TRUE, &mii)) continue;
            if (gShell.verb_is(mii.wID, L"opencontaining")) {
                revealPos = i;
                break;
            }
        }
        if (revealPos >= 0) {
            DeleteMenu(menu, revealPos, MF_BYPOSITION);
            InsertMenuW(menu, revealPos, MF_BYPOSITION | MF_STRING,
                        IDM_REVEAL_ITEM, L"打开文件所在的位置");
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        if (revealPos < 0)
            AppendMenuW(menu, MF_STRING, IDM_REVEAL_ITEM, L"打开文件所在的位置");
    } else {
        AppendMenuW(menu, MF_STRING, IDM_OPEN_ITEM,
                    paths.size() > 1 ? L"打开所选项目" : L"打开(O)");
        AppendMenuW(menu, MF_STRING, IDM_REVEAL_ITEM, L"打开文件所在的位置");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    if (paths.size() == 1 && desk::is_image_path(paths[0]))
        InsertMenuW(menu, 0, MF_BYPOSITION | MF_STRING, IDM_VIEW_IMAGE,
                    L"用内置看图打开");
    AppendMenuW(menu, MF_STRING, IDM_COPY_PATH,
                paths.size() > 1 ? L"复制所选文件路径" : L"复制文件路径");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU moveMenu = CreateMenu();
    for (size_t k = 0; k < gCfg.groups.size(); ++k) {
        int ownerFrame = -1;
        for (size_t j = 0; j < gCfg.frames.size(); ++j)
            for (int t : gCfg.frames[j].tabs) if (t == (int)k) ownerFrame = (int)j;
        wchar_t buf[160];
        swprintf(buf, 160, L"%ls", desk::utf8_to_wide(gCfg.groups[k].name).c_str());
        if (ownerFrame >= 0) {
            wchar_t b2[192];
            swprintf(b2, 192, L"%ls  (框 %d)", buf, ownerFrame + 1);
            AppendMenuW(moveMenu, MF_STRING | ((int)k == gi ? MF_CHECKED : 0),
                        IDM_MOVE_BASE + (int)k, b2);
        } else {
            AppendMenuW(moveMenu, MF_STRING, IDM_MOVE_BASE + (int)k, buf);
        }
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)moveMenu,
                paths.size() > 1 ? L"分配所选到分组" : L"分配到分组");
    if (paths.size() == 1)
        AppendMenuW(menu, MF_STRING, IDM_RENAME_ITEM, L"重命名\tF2");
    bool hasOrigin = false;
    for (int idx : chosen) {
        if (idx >= 0 && idx < (int)gCfg.groups[gi].items.size() &&
            !gCfg.groups[gi].items[idx].origin.empty()) {
            hasOrigin = true;
            break;
        }
    }
    const wchar_t* outLabel = hasOrigin
        ? (paths.size() > 1 ? L"移出所选到桌面" : L"移出到桌面")
        : (paths.size() > 1 ? L"从框里移除所选" : L"从框里移除");
    AppendMenuW(menu, MF_STRING, IDM_REMOVE_ITEM, outLabel);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, L"设置…");

    SetForegroundWindow(hwnd);
    track_menu(menu, gMain, pt.x, pt.y, TPM_RIGHTBUTTON);
    gShell.release();
}

static void show_group_menu(HWND hwnd, int fi, POINT pt) {
    gMenuFrame = fi;
    gMenuItem = -1;
    gMenuTab = -1;
    gMenuLocal = pt;
    ScreenToClient(hwnd, &gMenuLocal);
    if (fi >= (int)gCfg.frames.size()) return;
    const FrameCfg& fr = gCfg.frames[fi];
    gMenuGroup = active_tab_group(fr);

    HMENU menu = CreatePopupMenu();
    // Empty-space right click starts with the real desktop shell menu, so it
    // behaves like Explorer's desktop (New / View / Refresh / Paste / ...).
    gShell.release();
    bool shell = desk::build_desktop_menu(menu, IDM_SHELL_BASE, gShell);
    if (shell) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_ADD, L"＋ 移入图标（从桌面）…");
    HMENU newInFrame = CreateMenu();
    AppendMenuW(newInFrame, MF_STRING, IDM_NEW_FOLDER, L"文件夹");
    AppendMenuW(newInFrame, MF_STRING, IDM_NEW_TEXT, L"文本文档");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)newInFrame, L"在框内新建");
    AppendMenuW(menu, MF_STRING, IDM_ARRANGE, L"自动排列图标(D)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU themeMenu = CreateMenu();
    for (int i = 0; i < ui::theme_count(); ++i) {
        bool checked = fr.use_custom ? (i == ui::theme_count() - 1) : (i == fr.theme);
        AppendMenuW(themeMenu, MF_STRING | (checked ? MF_CHECKED : 0),
                    IDM_THEME_BASE + i, ui::theme_at(i).name);
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)themeMenu, L"配色主题");

    HMENU opMenu = CreateMenu();
    const int ops[] = { 50, 65, 75, 88, 95, 100 };
    for (int op : ops) {
        wchar_t buf[32]; swprintf(buf, 32, L"%d%%", op);
        AppendMenuW(opMenu, MF_STRING | (op == fr.opacity ? MF_CHECKED : 0),
                    IDM_OPACITY_BASE + op, buf);
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)opMenu, L"不透明度");
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, L"颜色与分类规则…");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_NEW_FRAME, L"新建收纳框");
    if (fr.tabs.size() > 1) AppendMenuW(menu, MF_STRING, IDM_DETACH_TAB,
        L"把当前分类拆成独立框（或拖标签出框）");
    if (gCfg.frames.size() > 1) AppendMenuW(menu, MF_STRING, IDM_DELETE_GROUP, L"删除当前框");
    AppendMenuW(menu, MF_STRING, IDM_NATIVE_ICONS,
                gCfg.settings.hide_native_icons ? L"始终显示桌面图标" : L"桌面无文件时隐藏系统图标");
    AppendMenuW(menu, MF_STRING, IDM_PURE_MODE,
                gPureMode ? L"退出纯净壁纸模式" : L"纯净壁纸模式\tCtrl+Shift+D");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出");

    SetForegroundWindow(hwnd);
    track_menu(menu, gMain, pt.x, pt.y, TPM_RIGHTBUTTON);
    gShell.release();
}

// "分配 ▾" picker on the tab strip: choose which group/frame to assign to.
static void show_assign_menu(HWND hwnd, int fi, POINT pt) {
    if (fi >= (int)gCfg.frames.size()) return;
    gMenuFrame = fi;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | MF_GRAYED, IDM_ASSIGN_BASE, L"分配图标到：");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    for (size_t j = 0; j < gCfg.frames.size(); ++j) {
        for (size_t t = 0; t < gCfg.frames[j].tabs.size(); ++t) {
            int gi = gCfg.frames[j].tabs[t];
            if (gi < 0 || gi >= (int)gCfg.groups.size()) continue;
            wchar_t b[192];
            swprintf(b, 192, L"框 %d · %ls", (int)j + 1,
                     desk::utf8_to_wide(gCfg.groups[gi].name).c_str());
            AppendMenuW(menu, MF_STRING | ((int)j == fi && (int)t == gCfg.frames[j].active ? MF_CHECKED : 0),
                        IDM_ASSIGN_BASE + (int)j * 100 + (int)t, b);
        }
    }
    SetForegroundWindow(hwnd);
    track_menu(menu, gMain, pt.x, pt.y, TPM_LEFTBUTTON);
}

// Right-click on a tab: the discoverable counterpart of "drag the frame onto another".
static void show_tab_menu(HWND hwnd, int fi, int tab, POINT pt) {
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return;
    const FrameCfg& fr = gCfg.frames[fi];
    if (tab < 0 || tab >= (int)fr.tabs.size()) return;
    gMenuFrame = fi; gMenuTab = tab; gMenuItem = -1;
    int gi = fr.tabs[tab];

    HMENU menu = CreatePopupMenu();
    wchar_t head[160];
    swprintf(head, 160, L"分类：%ls",
             (gi >= 0 && gi < (int)gCfg.groups.size())
                 ? desk::utf8_to_wide(gCfg.groups[gi].name).c_str() : L"?");
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, head);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_RENAME_GROUP, L"重命名分类…");
    AppendMenuW(menu, MF_STRING, IDM_DETACH_TAB, L"拆成独立框（也可直接拖标签出框）");
    HMENU mv = CreateMenu();
    int n = 0;
    for (size_t j = 0; j < gCfg.frames.size(); ++j) {
        if ((int)j == fi) continue;
        wchar_t b[192];
        std::wstring nm = gCfg.frames[j].tabs.empty() ? L"空框"
            : desk::utf8_to_wide(gCfg.groups[gCfg.frames[j].tabs[0]].name);
        swprintf(b, 192, L"框 %d · %ls", (int)j + 1, nm.c_str());
        AppendMenuW(mv, MF_STRING, IDM_TAB_MOVE_BASE + (int)j, b);
        ++n;
    }
    if (n) AppendMenuW(menu, MF_POPUP, (UINT_PTR)mv, L"移到另一个框");
    else DestroyMenu(mv);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, L"分类与规则设置…");
    SetForegroundWindow(hwnd);
    track_menu(menu, gMain, pt.x, pt.y, TPM_RIGHTBUTTON);
}

static void handle_menu_command(int id);
static void ingest_desktop_now();
static void restore_desktop_now();
static void open_library_dir();
static void rename_selected_item();
static void create_new_in_frame(int fi, bool folder);
static void rename_group_by_index(int gi);
static void rename_item_in_frame(int fi, int idx);

static bool is_path_in(const std::vector<DeskItem>& items, const std::string& path) {
    for (const auto& it : items) if (it.path == path) return true;
    return false;
}

// Append a batch to a group and place it in free cells, starting at the drop
// cell when useLocal is true. Existing icons stay put; occupied cells are skipped.
static void place_incoming(DeskGroup& g, FrameCfg& fr, std::vector<DeskItem> incoming,
                           bool useLocal, POINT local, int tabCount, int scrollRow) {
    if (incoming.empty()) return;
    int lr = std::max(fr.rows, ((int)g.items.size() + (int)incoming.size() + fr.cols - 1) / fr.cols);
    for (const auto& it : g.items) if (it.row >= lr) lr = it.row + 1;
    lr = std::max(lr, 1);
    std::vector<std::vector<bool>> used((size_t)lr, std::vector<bool>((size_t)fr.cols, false));
    for (const auto& it : g.items)
        if (it.col >= 0 && it.col < fr.cols && it.row >= 0 && it.row < lr)
            used[it.row][it.col] = true;

    int startCol = 0, startRow = 0;
    if (useLocal) {
        POINT c = cell_at(local, tabCount);
        startCol = std::clamp((int)c.x, 0, fr.cols - 1);
        startRow = std::clamp((int)c.y + scrollRow, 0, lr - 1);
    }
    for (auto& di : incoming) {
        di.col = -1; di.row = -1;
        bool placed = false;
        for (int phase = 0; phase < 2 && !placed; ++phase) {
            int r0 = phase == 0 ? startRow : 0;
            int r1 = phase == 0 ? lr : startRow;
            for (int r = r0; r < r1 && !placed; ++r) {
                int c0 = (phase == 0 && r == startRow) ? startCol : 0;
                for (int c = c0; c < fr.cols && !placed; ++c) {
                    if (used[r][c]) continue;
                    di.col = c; di.row = r; used[r][c] = true; placed = true;
                }
            }
        }
    }
    for (auto& di : incoming) g.items.push_back(di);
    auto_layout(g, fr);
}

static void move_items_to_group(int srcGroup, const std::vector<int>& indices, int dstGroup) {
    if (srcGroup < 0 || srcGroup >= (int)gCfg.groups.size()) return;
    if (dstGroup < 0 || dstGroup >= (int)gCfg.groups.size()) return;
    if (srcGroup == dstGroup) return;
    std::vector<int> chosen = indices;
    std::sort(chosen.begin(), chosen.end());
    chosen.erase(std::unique(chosen.begin(), chosen.end()), chosen.end());
    chosen.erase(std::remove_if(chosen.begin(), chosen.end(), [&](int i) {
        return i < 0 || i >= (int)gCfg.groups[srcGroup].items.size();
    }), chosen.end());
    if (chosen.empty()) return;

    std::vector<DeskItem> incoming;
    incoming.reserve(chosen.size());
    for (int i : chosen) incoming.push_back(gCfg.groups[srcGroup].items[i]);
    for (int i = (int)chosen.size() - 1; i >= 0; --i)
        gCfg.groups[srcGroup].items.erase(gCfg.groups[srcGroup].items.begin() + chosen[i]);

    int dstFrame = -1, dstTab = -1;
    for (size_t j = 0; j < gCfg.frames.size(); ++j)
        for (size_t t = 0; t < gCfg.frames[j].tabs.size(); ++t)
            if (gCfg.frames[j].tabs[t] == dstGroup) {
                dstFrame = (int)j; dstTab = (int)t;
            }
    if (dstFrame >= 0) {
        FrameCfg& fr = gCfg.frames[dstFrame];
        Frame* tf = frame_by_index(dstFrame);
        int sr = tf ? tf->scrollRow : 0;
        place_incoming(gCfg.groups[dstGroup], fr, std::move(incoming), false,
                       { 0, 0 }, (int)fr.tabs.size(), sr);
        fit_rows(fr);
        (void)dstTab;
    } else {
        for (auto& di : incoming) gCfg.groups[dstGroup].items.push_back(di);
    }

    for (auto& f : gFrames) clear_selection(f);
    save_config(gCfg);
    for (auto& f : gFrames) {
        if (f.frameIndex == dstFrame) position_frame(f);
        else redraw(f);
    }
    animate_landing(dstFrame, dstGroup);
}

// Move selected items out of a group. Items that were physically moved into
// the library go back to their original desktop path; untracked references are
// simply removed from the frame. Failed moves stay in the frame.
static int move_group_items_to_desktop(int gi, std::vector<int> chosen,
                                       const POINT* dropScreen = nullptr) {
    if (gi < 0 || gi >= (int)gCfg.groups.size()) return 0;
    auto& items = gCfg.groups[gi].items;
    std::sort(chosen.begin(), chosen.end());
    chosen.erase(std::unique(chosen.begin(), chosen.end()), chosen.end());
    chosen.erase(std::remove_if(chosen.begin(), chosen.end(), [&](int i) {
        return i < 0 || i >= (int)items.size();
    }), chosen.end());
    if (chosen.empty()) return 0;

    std::vector<int> remove;
    std::vector<std::wstring> placed;
    int movedOut = 0;
    std::vector<std::wstring> failures;
    for (int idx : chosen) {
        DeskItem& it = items[idx];
        if (it.origin.empty()) {
            remove.push_back(idx);
            continue;
        }
        std::wstring target, err;
        if (move_item_to_desktop(gCfg, it, target, err)) {
            remove.push_back(idx);
            placed.push_back(target);
            ++movedOut;
        } else {
            failures.push_back(desk::display_name(desk::utf8_to_wide(it.path)) +
                               L"：" + err);
        }
    }
    for (int i = (int)remove.size() - 1; i >= 0; --i)
        items.erase(items.begin() + remove[i]);
    if (!remove.empty()) {
        if (dropScreen && !placed.empty())
            desk::position_desktop_icons(placed, *dropScreen);
        for (auto& fr : gCfg.frames)
            for (int tab : fr.tabs)
                if (tab == gi) fit_rows(fr);
        save_config(gCfg);
        for (auto& f : gFrames) {
            for (int tab : gCfg.frames[f.frameIndex].tabs)
                if (tab == gi) clear_selection(f);
            position_frame(f);
        }
        refresh_native_icon_visibility();
    }
    if (!failures.empty()) {
        std::wstring msg = L"有 " + std::to_wstring(failures.size()) +
            L" 个项目没有移出：\n";
        for (size_t i = 0; i < failures.size() && i < 8; ++i)
            msg += L"  • " + failures[i] + L"\n";
        MessageBoxW(gMain, msg.c_str(), L"移出失败", MB_OK | MB_ICONWARNING);
    }
    return movedOut;
}

static void finish_drop_paths(int dstFrame, int tabIndex, POINT local,
                              const std::vector<std::wstring>& paths) {
    if (dstFrame < 0 || dstFrame >= (int)gCfg.frames.size()) return;
    FrameCfg& fr = gCfg.frames[dstFrame];
    if (tabIndex < 0 || tabIndex >= (int)fr.tabs.size()) return;
    int dstGroup = fr.tabs[tabIndex];
    std::vector<std::string> utf8s;
    for (const auto& p : paths) {
        std::string u = desk::wide_to_utf8(p);
        if (u.empty() || std::find(utf8s.begin(), utf8s.end(), u) != utf8s.end()) continue;
        bool exists = false;
        for (const auto& g : gCfg.groups) if (is_path_in(g.items, u)) { exists = true; break; }
        if (exists) utf8s.push_back(u);
    }
    if (utf8s.empty()) { gDrop.active = false; return; }
    std::vector<DeskItem> incoming;
    for (const auto& u : utf8s) {
        DeskItem di; di.path = u;
        incoming.push_back(di);
    }
    for (auto& g : gCfg.groups)
        g.items.erase(std::remove_if(g.items.begin(), g.items.end(),
            [&](const DeskItem& it) { return std::find(utf8s.begin(), utf8s.end(), it.path) != utf8s.end(); }),
            g.items.end());
    Frame* tf = frame_by_index(dstFrame);
    int sr = tf ? tf->scrollRow : 0;
    place_incoming(gCfg.groups[dstGroup], fr, std::move(incoming), true,
                   local, (int)fr.tabs.size(), sr);
    fr.active = tabIndex;
    fit_rows(fr);
    gDrop = PendingDrop{};
    for (auto& f : gFrames) {
        clear_selection(f);
        f.dropActive = false;
        position_frame(f);
    }
    save_config(gCfg);
    animate_landing(dstFrame, dstGroup);
}

// Reorder items inside the same frame.  Dropping onto an occupied cell inserts
// the dragged items there (the row-major grid shifts to make room); dropping
// into an empty cell moves them into that gap without disturbing the others.
// The before/after cell map drives the short slide animation.
static void reorder_within_frame(int fi, int gi, const std::vector<int>& rawDrag, POINT local) {
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return;
    if (gi < 0 || gi >= (int)gCfg.groups.size()) return;
    FrameCfg& fr = gCfg.frames[fi];
    DeskGroup& g = gCfg.groups[gi];
    Frame* f = frame_by_index(fi);
    std::vector<int> drag = rawDrag;
    std::sort(drag.begin(), drag.end());
    drag.erase(std::unique(drag.begin(), drag.end()), drag.end());
    if (drag.empty()) return;

    std::map<std::string, POINT> oldCells;
    for (const auto& it : g.items) oldCells[it.path] = { it.col, it.row };

    std::vector<bool> isDrag(g.items.size(), false);
    for (int i : drag) if (i >= 0 && i < (int)isDrag.size()) isDrag[i] = true;

    std::vector<int> order;
    order.reserve(g.items.size());
    for (int i = 0; i < (int)g.items.size(); ++i) order.push_back(i);
    auto cellKey = [&](int idx) -> long long {
        const DeskItem& it = g.items[idx];
        int col = std::clamp(it.col, 0, fr.cols - 1);
        int row = std::max(0, it.row);
        return (long long)row * fr.cols + col;
    };
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        long long ka = cellKey(a), kb = cellKey(b);
        return ka != kb ? ka < kb : a < b;
    });

    std::vector<int> remaining;
    for (int i : order) if (!isDrag[i]) remaining.push_back(i);
    std::vector<int> moved;
    for (int i : order) if (isDrag[i]) moved.push_back(i);

    const int tabCount = (int)fr.tabs.size();
    POINT c = cell_at(local, tabCount);
    int cursorCol = std::clamp((int)c.x, 0, fr.cols - 1);
    int cursorRow = std::max(0, (int)c.y + (f ? f->scrollRow : 0));
    long long cursorKey = (long long)cursorRow * fr.cols + cursorCol;
    bool occupied = false;
    for (int i : remaining) if (cellKey(i) == cursorKey) { occupied = true; break; }

    std::vector<DeskItem> newItems;
    if (occupied) {
        // Place the block on the hovered cell (after the item that was there in
        // the dense row-major sequence). Items in between slide to make room.
        int insertAt = 0;
        for (int i : remaining) if (cellKey(i) <= cursorKey) ++insertAt;
        std::vector<int> newOrder;
        newOrder.reserve(order.size());
        newOrder.insert(newOrder.end(), remaining.begin(), remaining.begin() + insertAt);
        newOrder.insert(newOrder.end(), moved.begin(), moved.end());
        newOrder.insert(newOrder.end(), remaining.begin() + insertAt, remaining.end());
        if (newOrder == order) { if (f) redraw(*f); return; }
        newItems.reserve(newOrder.size());
        for (int i : newOrder) newItems.push_back(g.items[i]);
        for (int i = 0; i < (int)newItems.size(); ++i) {
            newItems[i].col = i % fr.cols;
            newItems[i].row = i / fr.cols;
        }
    } else {
        // Empty target cell: keep every other icon where it is and put the
        // dragged block into the free cells at the drop location.
        std::vector<DeskItem> incoming;
        incoming.reserve(moved.size());
        for (int i : moved) incoming.push_back(g.items[i]);
        for (int i = (int)drag.size() - 1; i >= 0; --i)
            if (drag[i] >= 0 && drag[i] < (int)g.items.size())
                g.items.erase(g.items.begin() + drag[i]);
        place_incoming(g, fr, std::move(incoming), true, local, tabCount,
                       f ? f->scrollRow : 0);
    }

    if (occupied) g.items = std::move(newItems);
    if (fr.auto_rows) fit_rows(fr);
    else auto_layout(g, fr);

    if (f) {
        if (gCfg.settings.animations) {
            f->reorderFrom = std::move(oldCells);
            f->reorderP = 0.0f;
            f->reorderT0 = GetTickCount();
            ensure_anim_timer();
        } else {
            f->reorderFrom.clear();
            f->reorderP = 1.0f;
        }
        f->scrollRow = std::clamp(f->scrollRow, 0, scroll_limit(fr, g));
    }
    for (auto& ff : gFrames) clear_selection(ff);
    save_config(gCfg);
    if (f) position_frame(*f);
    pulse_frame(fi);
    redraw_all();
}

static void finish_drop(int dstFrame, int tabIndex, POINT local) {
    if (!gDrop.active) return;
    std::vector<std::wstring> paths = gDrop.paths;
    finish_drop_paths(dstFrame, tabIndex, local, paths);
}

static std::vector<int> current_menu_selection() {
    if (gMenuFrame < 0 || gMenuFrame >= (int)gCfg.frames.size()) return {};
    Frame* f = frame_by_index(gMenuFrame);
    if (!f) return {};
    normalize_selection(*f);
    if (f->selected.empty() && gMenuItem >= 0) {
        int gi = active_group_for_frame(gMenuFrame);
        if (gi >= 0 && gMenuItem < (int)gCfg.groups[gi].items.size())
            f->selected = { gMenuItem };
    }
    return f->selected;
}

static void reveal_current_selection() {
    int gi = active_group_for_frame(gMenuFrame);
    std::vector<int> chosen = current_menu_selection();
    if (gi < 0) return;
    for (int idx : chosen) {
        if (idx < 0 || idx >= (int)gCfg.groups[gi].items.size()) continue;
        desk::reveal(desk::utf8_to_wide(gCfg.groups[gi].items[idx].path));
        return;
    }
}

static void handle_menu_command(int id) {
    if (id >= IDM_TAB_MOVE_BASE && id < IDM_TAB_MOVE_BASE + 100) {
        if (gMenuFrame >= 0 && gMenuTab >= 0)
            move_tab_to_frame(gMenuFrame, gMenuTab, id - IDM_TAB_MOVE_BASE);
        return;
    }
    if (id >= IDM_SHELL_BASE && id < IDM_SHELL_BASE + 1000) {
        // Explorer's own "Open file location" uses the "opencontaining" verb.
        // Route it through our SHOpenFolderAndSelectItems implementation; the
        // verb is not reliable when invoked from a third-party window.
        if (gShell.verb_is(id, L"opencontaining")) {
            reveal_current_selection();
            return;
        }
        gShell.invoke(shell_owner_window(), id);
        return;
    }
    if (id >= IDM_ASSIGN_BASE && id < IDM_SHELL_BASE) {
        int code = id - IDM_ASSIGN_BASE;
        if (gDrop.active) finish_drop(code / 100, code % 100, gDrop.local);
        else if (gMenuFrame >= 0 && gMenuFrame < (int)gCfg.frames.size()) {
            int fi = code / 100, tab = code % 100;
            if (fi < (int)gCfg.frames.size() && tab < (int)gCfg.frames[fi].tabs.size()) {
                gCfg.frames[fi].active = tab;
                save_config(gCfg);
                Frame* f = frame_by_index(fi);
                if (f) { clear_selection(*f); position_frame(*f); }
            }
        }
        return;
    }
    if (id >= IDM_MOVE_BASE && id < IDM_MOVE_BASE + 100) {
        if (gMenuFrame >= 0 && gMenuFrame < (int)gCfg.frames.size()) {
            int src = active_tab_group(gCfg.frames[gMenuFrame]);
            std::vector<int> chosen = current_menu_selection();
            if (!chosen.empty()) move_items_to_group(src, chosen, id - IDM_MOVE_BASE);
        }
        return;
    }
    if (id >= IDM_THEME_BASE && id < IDM_THEME_BASE + 20) {
        if (gMenuFrame < (int)gCfg.frames.size()) {
            FrameCfg& fr = gCfg.frames[gMenuFrame];
            fr.theme = id - IDM_THEME_BASE;
            fr.use_custom = (fr.theme == ui::theme_count() - 1);
            save_config(gCfg);
            redraw_all();
        }
        return;
    }
    if (id >= IDM_OPACITY_BASE && id <= IDM_OPACITY_BASE + 100) { // ops are 50..100
        if (gMenuFrame >= 0 && gMenuFrame < (int)gCfg.frames.size()) {
            gCfg.frames[gMenuFrame].opacity = id - IDM_OPACITY_BASE;
            save_config(gCfg);
            redraw_all();
        }
        return;
    }
    switch (id) {
    case IDM_ADD:
        PostMessageW(gMain, WM_OPEN_ADD, (WPARAM)gMenuFrame, 0);
        break;
    case IDM_SETTINGS:
        PostMessageW(gMain, WM_OPEN_SETTINGS, 0, 0);
        break;
    case IDM_ARRANGE:
        if (gMenuFrame >= 0 && gMenuFrame < (int)gCfg.frames.size()) {
            FrameCfg& fr = gCfg.frames[gMenuFrame];
            int gi = active_tab_group(fr);
            if (gi >= 0) {
                for (auto& it : gCfg.groups[gi].items) { it.col = -1; it.row = -1; }
                auto_layout(gCfg.groups[gi], fr);
                save_config(gCfg);
                Frame* f = frame_by_index(gMenuFrame);
                if (f) { f->scrollRow = 0; position_frame(*f); }
            }
        }
        break;
    case IDM_OPEN_ITEM: {
        int gi = active_group_for_frame(gMenuFrame);
        std::vector<int> chosen = current_menu_selection();
        if (gi >= 0)
            for (int idx : chosen)
                if (idx >= 0 && idx < (int)gCfg.groups[gi].items.size())
                    open_item_path(desk::utf8_to_wide(gCfg.groups[gi].items[idx].path));
        break;
    }
    case IDM_VIEW_IMAGE: {
        int gi = active_group_for_frame(gMenuFrame);
        std::vector<int> chosen = current_menu_selection();
        if (gi >= 0 && !chosen.empty()) {
            int idx = chosen.front();
            if (idx >= 0 && idx < (int)gCfg.groups[gi].items.size()) {
                std::wstring p = desk::utf8_to_wide(gCfg.groups[gi].items[idx].path);
                if (!launch_pic_app(p)) show_image_viewer(p);
            }
        }
        break;
    }
    case IDM_REVEAL_ITEM:
        reveal_current_selection();
        break;
    case IDM_COPY_PATH: {
        int gi = active_group_for_frame(gMenuFrame);
        std::vector<int> chosen = current_menu_selection();
        if (gi >= 0 && !chosen.empty()) {
            std::wstring text;
            for (int idx : chosen) {
                if (idx < 0 || idx >= (int)gCfg.groups[gi].items.size()) continue;
                if (!text.empty()) text += L"\r\n";
                text += desk::utf8_to_wide(gCfg.groups[gi].items[idx].path);
            }
            if (!text.empty() && OpenClipboard(gMain)) {
                EmptyClipboard();
                HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
                if (h) {
                    wcscpy((wchar_t*)GlobalLock(h), text.c_str());
                    GlobalUnlock(h);
                    SetClipboardData(CF_UNICODETEXT, h);
                }
                CloseClipboard();
            }
        }
        break;
    }
    case IDM_REMOVE_ITEM: {
        int gi = active_group_for_frame(gMenuFrame);
        if (gi >= 0) {
            std::vector<int> chosen = current_menu_selection();
            move_group_items_to_desktop(gi, chosen);
        }
        break;
    }
    case IDM_RENAME_ITEM:
        rename_selected_item();
        break;
    case IDM_NEW_FOLDER:
        create_new_in_frame(gMenuFrame, true);
        break;
    case IDM_NEW_TEXT:
        create_new_in_frame(gMenuFrame, false);
        break;
    case IDM_RENAME_GROUP: {
        int gi = -1;
        if (gMenuFrame >= 0 && gMenuFrame < (int)gCfg.frames.size() &&
            gMenuTab >= 0 && gMenuTab < (int)gCfg.frames[gMenuFrame].tabs.size())
            gi = gCfg.frames[gMenuFrame].tabs[gMenuTab];
        rename_group_by_index(gi);
        break;
    }
    case IDM_NEW_FRAME:
        new_frame();
        break;
    case IDM_INGEST_DESKTOP:
        ingest_desktop_now();
        break;
    case IDM_OPEN_LIBRARY:
        open_library_dir();
        break;
    case IDM_RESTORE_DESKTOP:
        restore_desktop_now();
        break;
    case IDM_DETACH_TAB:
        detach_tab(gMenuFrame, gMenuTab);
        break;
    case IDM_DELETE_GROUP:
        if (gCfg.frames.size() > 1 && gMenuFrame < (int)gCfg.frames.size()) {
            gCfg.frames.erase(gCfg.frames.begin() + gMenuFrame);
            for (auto& fr : gFrames) if (fr.frameIndex > gMenuFrame) --fr.frameIndex;
            save_config(gCfg);
            rebuild_frames();
        }
        break;
    case IDM_NATIVE_ICONS:
        gCfg.settings.hide_native_icons = !gCfg.settings.hide_native_icons;
        refresh_native_icon_visibility();
        save_config(gCfg);
        break;
    case IDM_PURE_MODE:
        PostMessageW(gMain, WM_TOGGLE_PURE, 0, 0);
        break;
    case IDM_CHECK_UPDATE:
        start_update_check(false);
        break;
    case IDM_EXIT:
        // Defer with PostMessage so the TrackPopupMenuEx nested modal loop unwinds
        // first. DefWindowProc(WM_CLOSE) -> DestroyWindow -> WM_DESTROY ->
        // PostQuitMessage on the main loop, so WM_QUIT can't be swallowed by the menu.
        if (gMain) PostMessageW(gMain, WM_CLOSE, 0, 0);
        break;
    }
}

static void show_tray_menu() {
    gMenuFrame = gFrames.empty() ? -1 : 0;
    gMenuItem = -1;
    gMenuTab = -1;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, L"设置…");
    HMENU deskMenu = CreatePopupMenu();
    AppendMenuW(deskMenu, MF_STRING, IDM_INGEST_DESKTOP, L"收纳桌面项目到软件");
    AppendMenuW(deskMenu, MF_STRING, IDM_OPEN_LIBRARY, L"打开收纳库");
    AppendMenuW(deskMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(deskMenu, MF_STRING, IDM_RESTORE_DESKTOP, L"全部移出到桌面…");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)deskMenu, L"桌面项目");
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"— 收纳框 —");
    for (size_t i = 0; i < gCfg.frames.size(); ++i) {
        wchar_t buf[160];
        std::wstring n = gCfg.frames[i].tabs.empty() ? L"空框"
            : desk::utf8_to_wide(gCfg.groups[gCfg.frames[i].tabs[0]].name);
        swprintf(buf, 160, L"框 %d · %ls", (int)i + 1, n.c_str());
        AppendMenuW(menu, MF_STRING, IDM_ASSIGN_BASE + (int)i * 100, buf);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_NEW_FRAME, L"新建收纳框");
    AppendMenuW(menu, MF_STRING, IDM_NATIVE_ICONS,
                gCfg.settings.hide_native_icons ? L"始终显示桌面图标" : L"桌面无文件时隐藏系统图标");
    AppendMenuW(menu, MF_STRING, IDM_PURE_MODE,
                gPureMode ? L"退出纯净壁纸模式" : L"纯净壁纸模式\tCtrl+Shift+D");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_ARRANGE, L"自动排列框内图标");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_CHECK_UPDATE,
                gUpdTag.empty() ? L"检查更新…" : L"检查更新（有新版本）…");
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"退出");

    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(gMain);
    track_menu(menu, gMain, pt.x, pt.y, TPM_RIGHTBUTTON);
}

// ---------------------------------------------------------------------------
// Drag ghost
// ---------------------------------------------------------------------------
static void show_ghost(const std::wstring& path) {
    POINT pt; GetCursorPos(&pt);
    start_ghost_anim(desk::display_name(path), desk::icon_for(path), pt);
}
// Ghost for dragging a whole tab (category) out of a frame.
static void show_label_ghost(const std::wstring& label, HICON icon) {
    POINT pt; GetCursorPos(&pt);
    start_ghost_anim(label, icon, pt);
}
static void move_ghost(POINT pt) { aim_ghost(pt); }
static void hide_ghost() {
    gGhostAnim.active = false;
    if (gGhost) ShowWindow(gGhost, SW_HIDE);
}

// ---------------------------------------------------------------------------
// Built-in image viewer
// ---------------------------------------------------------------------------
// A machine can end up with no registered photo app at all (the default handler
// is left pointing at an uninstalled program), and then a PNG just refuses to
// open. This window decodes the file with GDI+ and always works.
static HWND gViewer = nullptr;
static Gdiplus::Image* gViewerImage = nullptr;
static std::wstring gViewerPath;
static float gViewerZoom = 0.0f;   // 0 = shrink to fit the window

static float viewer_fit(HWND hwnd) {
    RECT rc{}; GetClientRect(hwnd, &rc);
    if (!gViewerImage || rc.right <= 0 || rc.bottom <= 0) return 1.0f;
    float iw = (float)gViewerImage->GetWidth();
    float ih = (float)gViewerImage->GetHeight();
    if (iw <= 0.0f || ih <= 0.0f) return 1.0f;
    return std::min((float)rc.right / iw, (float)rc.bottom / ih);
}

static void viewer_paint(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc{}; GetClientRect(hwnd, &rc);
    int w = std::max(1, (int)rc.right), h = std::max(1, (int)rc.bottom);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP canvas = CreateCompatibleBitmap(dc, w, h);
    HGDIOBJ oldBmp = SelectObject(mem, canvas);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        Gdiplus::SolidBrush bg(Gdiplus::Color(255, 18, 20, 24));
        g.FillRectangle(&bg, 0, 0, w, h);
        if (gViewerImage) {
            float z = gViewerZoom > 0.0f ? gViewerZoom : viewer_fit(hwnd);
            float iw = (float)gViewerImage->GetWidth() * z;
            float ih = (float)gViewerImage->GetHeight() * z;
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.DrawImage(gViewerImage, Gdiplus::RectF(((float)w - iw) / 2.0f,
                                                    ((float)h - ih) / 2.0f, iw, ih));
        } else {
            Gdiplus::Font f(L"Microsoft YaHei UI", 14.0f, Gdiplus::FontStyleRegular,
                            Gdiplus::UnitPixel);
            Gdiplus::SolidBrush tb(Gdiplus::Color(255, 170, 176, 188));
            g.DrawString(L"图片加载失败", -1, &f, Gdiplus::PointF(24.0f, 24.0f), &tb);
        }
    }
    BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(canvas);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

static void viewer_zoom_by(HWND hwnd, float factor) {
    float base = gViewerZoom > 0.0f ? gViewerZoom : viewer_fit(hwnd);
    gViewerZoom = std::clamp(base * factor, 0.05f, 8.0f);
    InvalidateRect(hwnd, nullptr, FALSE);
}

static LRESULT CALLBACK ViewerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT:
        viewer_paint(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
        if (wp == L'0') { gViewerZoom = 0.0f; InvalidateRect(hwnd, nullptr, FALSE); return 0; }
        if (wp == VK_OEM_PLUS || wp == VK_ADD) { viewer_zoom_by(hwnd, 1.25f); return 0; }
        if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) { viewer_zoom_by(hwnd, 0.8f); return 0; }
        break;
    case WM_MOUSEWHEEL: {
        int steps = GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA;
        if (steps != 0) viewer_zoom_by(hwnd, steps > 0 ? 1.15f : 1.0f / 1.15f);
        return 0;
    }
    case WM_LBUTTONDBLCLK:
        gViewerZoom = gViewerZoom > 0.0f ? 0.0f : 1.0f;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_RBUTTONUP:
        DestroyWindow(hwnd);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = 260;
        mm->ptMinTrackSize.y = 200;
        return 0;
    }
    case WM_DESTROY:
        delete gViewerImage;
        gViewerImage = nullptr;
        if (gViewer == hwnd) gViewer = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void show_image_viewer(const std::wstring& path) {
    if (path.empty()) return;
    if (gViewer) { DestroyWindow(gViewer); gViewer = nullptr; }
    delete gViewerImage;
    gViewerImage = nullptr;

    gViewerImage = Gdiplus::Image::FromFile(path.c_str());
    if (!gViewerImage || gViewerImage->GetLastStatus() != Gdiplus::Ok) {
        delete gViewerImage;
        gViewerImage = nullptr;
        std::wstring msg = L"内置看图打不开这个文件：\n" + path +
                           L"\n\n文件可能已损坏，或者不是受支持的图片格式。";
        MessageBoxW(gMain, msg.c_str(), L"XiaoU Desk", MB_ICONWARNING);
        return;
    }

    gViewerPath = path;
    gViewerZoom = 0.0f;
    RECT wa{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int aw = std::max(320, (int)(wa.right - wa.left));
    int ah = std::max(240, (int)(wa.bottom - wa.top));
    int ww = std::min(1120, (int)(aw * 0.72f));
    int wh = std::min(800, (int)(ah * 0.72f));
    int wx = wa.left + (aw - ww) / 2;
    int wy = wa.top + (ah - wh) / 2;

    gViewer = CreateWindowExW(WS_EX_TOOLWINDOW, CLASS_VIEWER, L"",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME |
                              WS_CLIPCHILDREN | WS_VISIBLE,
                              wx, wy, ww, wh, nullptr, nullptr, gInst, nullptr);
    if (!gViewer) return;
    std::wstring title = desk::display_name(path) +
                         L" — 内置看图（滚轮缩放 · 双击 1:1 · Esc 关闭）";
    SetWindowTextW(gViewer, title.c_str());
    ShowWindow(gViewer, SW_SHOWNORMAL);
    SetForegroundWindow(gViewer);
    SetFocus(gViewer);
}

// 「小U看图」是独立的看图程序（图片扩展包）。优先交给它，找不到才用内置预览。
// 查找顺序：本程序同目录 → %LOCALAPPDATA%\XiaoU Desk → 注册表 ProgId 登记的命令行。
static std::wstring find_pic_app() {
    wchar_t self[MAX_PATH * 2]{};
    if (GetModuleFileNameW(nullptr, self, MAX_PATH * 2)) {
        std::wstring dir(self);
        size_t slash = dir.find_last_of(L'\\');
        if (slash != std::wstring::npos) {
            dir.resize(slash);
            std::wstring cand = dir + L"\\XiaoUPic.exe";
            if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) return cand;
        }
    }
    wchar_t lad[MAX_PATH * 2]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2) > 0) {
        std::wstring cand = std::wstring(lad) + L"\\XiaoU Desk\\XiaoUPic.exe";
        if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) return cand;
    }
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\XiaoUPic.Image\\shell\\open\\command",
                      0, KEY_READ, &key) == ERROR_SUCCESS) {
        wchar_t val[MAX_PATH * 2]{};
        DWORD sz = sizeof(val), type = 0;
        std::wstring exe;
        if (RegQueryValueExW(key, nullptr, nullptr, &type, (BYTE*)val, &sz) == ERROR_SUCCESS) {
            exe = val;
            if (!exe.empty() && exe[0] == L'"') {
                size_t e = exe.find(L'"', 1);
                if (e != std::wstring::npos) exe = exe.substr(1, e - 1);
            } else {
                exe = exe.substr(0, exe.find(L' '));
            }
        }
        RegCloseKey(key);
        if (!exe.empty() && GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES) return exe;
    }
    return std::wstring();
}

static bool launch_pic_app(const std::wstring& path) {
    std::wstring exe = find_pic_app();
    if (exe.empty()) return false;
    std::wstring cmd = L"\"" + exe + L"\" \"" + path + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// One entry point for "open this icon": images go to 小U看图（独立程序），
// 没有安装它时才退回内置预览；其他文件走 shell。
static void open_item_path(const std::wstring& path) {
    if (path.empty()) return;
    if (desk::is_image_path(path)) {
        if (launch_pic_app(path)) return;
        show_image_viewer(path);
        return;
    }
    if (desk::launch(path)) return;
    std::wstring msg = L"打不开这个文件：\n" + path +
                       L"\n\n系统里没有能打开它的程序。可以试试在右键菜单里选择「打开方式」。";
    MessageBoxW(gMain, msg.c_str(), L"XiaoU Desk", MB_ICONWARNING);
}

// All frames whose window contains this screen point (for stacked frames).
static std::vector<int> frames_at(POINT pt) {
    std::vector<int> out;
    for (auto& f : gFrames) {
        if (!IsWindowVisible(f.hwnd)) continue;
        RECT rc{}; GetWindowRect(f.hwnd, &rc);
        if (PtInRect(&rc, pt)) out.push_back(f.frameIndex);
    }
    return out;
}

static void set_drop_highlight(const std::vector<int>& targets) {
    for (auto& f : gFrames) {
        bool on = std::find(targets.begin(), targets.end(), f.frameIndex) != targets.end();
        if (on != f.dropActive) { f.dropActive = on; redraw(f); }
    }
}

static void pick_drop_target_from_pending() {
    if (!gDrop.active) return;
    POINT screen = gDrop.pickPt;
    std::vector<int> targets = frames_at(screen);
    if (targets.empty()) { gDrop.active = false; set_drop_highlight({}); return; }
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, L"选择要分配到的框 / 分类：");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    for (int fi : targets)
        for (size_t t = 0; t < gCfg.frames[fi].tabs.size(); ++t) {
            int gi = gCfg.frames[fi].tabs[t];
            if (gi < 0 || gi >= (int)gCfg.groups.size()) continue;
            wchar_t b[192];
            swprintf(b, 192, L"框 %d · %ls", fi + 1,
                     desk::utf8_to_wide(gCfg.groups[gi].name).c_str());
            AppendMenuW(menu, MF_STRING, IDM_ASSIGN_BASE + fi * 100 + (int)t, b);
        }
    SetForegroundWindow(gFrames.empty() ? gMain : gFrames[0].hwnd);
    track_menu(menu, gMain, screen.x, screen.y, TPM_LEFTBUTTON);
    gDrop.active = false;
    set_drop_highlight({});
    redraw_all();
}

// ---------------------------------------------------------------------------
// Frame window procedure
// ---------------------------------------------------------------------------
static LRESULT CALLBACK FrameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Frame* f = frame_from_window(hwnd);
    if (!f) return DefWindowProcW(hwnd, msg, wp, lp);
    int fi = f->frameIndex;
    if (fi >= (int)gCfg.frames.size()) return DefWindowProcW(hwnd, msg, wp, lp);
    FrameCfg& fr = gCfg.frames[fi];
    int gi = active_tab_group(fr);
    int tabCount = (int)fr.tabs.size();
    SIZE fs = frame_size(fr);

    switch (msg) {
    case WM_NCHITTEST: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        POINT local = pt; ScreenToClient(hwnd, &local);
        // Border zones stay client-side so the grid snaps to whole cells; they
        // must be checked before the title bar or they would become a move.
        if (resize_edges_at(*f, local) != RE_NONE) return HTCLIENT;
        if (local.y < ui::TITLE_H) {
            int btn = ui::title_button_at(local.x, local.y, fs.cx);
            if (btn != ui::BTN_NONE) return HTCLIENT;
            return HTCAPTION;
        }
        return HTCLIENT;
    }
    case WM_SETCURSOR: {
        if (LOWORD(lp) == HTCLIENT) {
            POINT p{}; GetCursorPos(&p); ScreenToClient(hwnd, &p);
            int e = resize_edges_at(*f, p);
            if (e != RE_NONE) {
                LPCTSTR id = IDC_ARROW;
                bool x = (e & (RE_LEFT | RE_RIGHT)) != 0;
                bool y = (e & (RE_TOP | RE_BOTTOM)) != 0;
                if (x && y) {
                    bool nwse = ((e & RE_LEFT) && (e & RE_TOP)) ||
                                ((e & RE_RIGHT) && (e & RE_BOTTOM));
                    id = nwse ? IDC_SIZENWSE : IDC_SIZENESW;
                } else if (x) id = IDC_SIZEWE;
                else if (y) id = IDC_SIZENS;
                SetCursor(LoadCursorW(nullptr, id));
                return TRUE;
            }
        }
        break;
    }
    case WM_MOUSEWHEEL: {
        if (gi < 0 || fr.collapsed) return 0;
        int lim = scroll_limit(fr, gCfg.groups[gi]);
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        int ns = std::clamp(f->scrollRow + (delta > 0 ? -1 : 1), 0, lim);
        if (ns != f->scrollRow) {
            f->scrollRow = ns;
            f->hoverIndex = -1;
            redraw(*f);
        }
        return 0;
    }
    case WM_ENTERSIZEMOVE:
        gDraggingWindow = true;
        gLastSnap = SnapResult{};
        gDragSnap = DragSnapState{};
        gDragSnap.active = true;
        GetWindowRect(hwnd, &gDragSnap.startRect);
        GetCursorPos(&gDragSnap.startCursor);
        return 0;
    case WM_MOVING: {
        RECT* rc = (RECT*)lp;
        // Derive the free position purely from the drag origin + cursor delta.
        // Never use rc (the system rect may already be the snapped position),
        // otherwise the cursor delta gets eaten and the frame feels glued down.
        RECT freePos = *rc;
        if (gDragSnap.active) {
            POINT cur; GetCursorPos(&cur);
            int ddx = cur.x - gDragSnap.startCursor.x;
            int ddy = cur.y - gDragSnap.startCursor.y;
            freePos = gDragSnap.startRect;
            freePos.left += ddx; freePos.right += ddx;
            freePos.top += ddy; freePos.bottom += ddy;
        }
        // Alt = temporary "no snap" escape hatch while dragging.
        bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        // Hysteresis: easy to snap in (18px), a little harder to pull out (26px).
        int D = gDragSnap.held ? 26 : 18;
        SnapResult sn = altHeld ? SnapResult{} : compute_snap(fi, freePos, D);
        gLastSnap = sn;
        gDragSnap.held = sn.found;
        rc->left = freePos.left; rc->right = freePos.right;
        rc->top = freePos.top;   rc->bottom = freePos.bottom;
        if (sn.found) {
            rc->left += sn.dx; rc->right += sn.dx;
            rc->top += sn.dy; rc->bottom += sn.dy;
            show_snap_guide(sn);
        } else hide_snap_guide();
        return TRUE;
    }
    case WM_EXITSIZEMOVE: {
        gDraggingWindow = false;
        bool snapped = gLastSnap.found;
        gLastSnap = SnapResult{};
        gDragSnap = DragSnapState{};
        hide_snap_guide();
        RECT rc; GetWindowRect(hwnd, &rc);
        fr.x = rc.left; fr.y = rc.top;
        save_config(gCfg);
        size_t before = gCfg.frames.size();
        try_merge_frame(fi);
        if (snapped && gCfg.frames.size() == before) pulse_frame(fi);
        return 0;
    }
    case WM_WINDOWPOSCHANGED: {
        if (!gDraggingWindow) {
            RECT rc; GetWindowRect(hwnd, &rc);
            if (rc.left != fr.x || rc.top != fr.y) { fr.x = rc.left; fr.y = rc.top; }
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        POINT local = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int edges = resize_edges_at(*f, local);
        if (edges != RE_NONE) {
            SetFocus(hwnd);
            f->resizing = true;
            f->resizeEdges = edges;
            f->resizeStart = local;
            f->resizeStartScreen = local; ClientToScreen(hwnd, &f->resizeStartScreen);
            GetWindowRect(hwnd, &f->resizeStartRect);
            f->startCols = fr.cols;
            f->startRows = fr.rows;
            SetCapture(hwnd);
            return 0;
        }
        if (local.y < ui::TITLE_H) {
            int btn = ui::title_button_at(local.x, local.y, fs.cx);
            if (btn == ui::BTN_ADD) { PostMessageW(gMain, WM_OPEN_ADD, (WPARAM)fi, 0); return 0; }
            if (btn == ui::BTN_SETTINGS) { PostMessageW(gMain, WM_OPEN_SETTINGS, 0, 0); return 0; }
            if (btn == ui::BTN_COLLAPSE) {
                toggle_collapsed(*f);
                return 0;
            }
            return 0; // HTCAPTION handled by the system
        }
        if (tabCount > 1 && local.y < ui::TITLE_H + ui::TAB_H) {
            int t = ui::tab_at(local.x, local.y, fs.cx, tabCount);
            if (t == ui::TAB_ASSIGN) {
                POINT pt = local; ClientToScreen(hwnd, &pt);
                show_assign_menu(hwnd, fi, pt);
            } else if (t == ui::TAB_DETACH) {
                detach_tab(fi);   // one-click way out of a stacked frame
            } else if (t >= 0) {
                // Defer the switch until mouse-up: a drag on the tab tears it out.
                gTabDrag = TabDragState{};
                gTabDrag.pending = true;
                gTabDrag.fi = fi;
                gTabDrag.tab = t;
                gTabDrag.start = local;
                int tg = fr.tabs[t];
                if (tg >= 0 && tg < (int)gCfg.groups.size())
                    gTabDrag.label = desk::utf8_to_wide(gCfg.groups[tg].name);
                SetCapture(hwnd);
            }
            return 0;
        }
        if (fr.collapsed || gi < 0) return 0;

        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        int idx = tile_at(*f, local);
        if (idx >= 0) {
            SetFocus(hwnd);
            f->hoverIndex = idx;
            if (ctrl) {
                auto it = std::find(f->selected.begin(), f->selected.end(), idx);
                if (it == f->selected.end()) f->selected.push_back(idx);
                else f->selected.erase(it);
                f->selectionAnchor = idx;
                f->clickCollapse = false;
                redraw(*f);
                return 0;
            }
            if (shift) {
                select_range(*f, idx);
                redraw(*f);
                return 0;
            }
            bool wasSelected = selection_has(f->selected, idx);
            if (!wasSelected) {
                f->selected = { idx };
                f->clickCollapse = false;
            } else if (f->selected.size() > 1) {
                // Keep the multi-selection so it can be dragged; collapse on a
                // plain click (no drag) in WM_LBUTTONUP.
                f->clickCollapse = true;
                f->clickCollapseIndex = idx;
            } else {
                f->clickCollapse = false;
            }
            f->selectionAnchor = idx;

            DWORD now = GetTickCount();
            POINT screen = local; ClientToScreen(hwnd, &screen);
            bool dbl = (idx == gLastClickItem) && (now - gLastClickTime <= 400) &&
                       abs(screen.x - gLastClickPt.x) <= 8 &&
                       abs(screen.y - gLastClickPt.y) <= 8;
            gLastClickTime = now; gLastClickPt = screen; gLastClickItem = idx;
            if (dbl) {
                open_item_path(desk::utf8_to_wide(gCfg.groups[gi].items[idx].path));
                f->dragIndex = -1; f->dragActive = false; f->clickCollapse = false;
                redraw(*f);
                return 0;
            }
            f->dragIndex = idx;
            f->dragActive = false;
            f->dragStart = local;
            f->dragItems = f->selected;
            SetCapture(hwnd);
            redraw(*f);
            return 0;
        }

        // Empty content: start a rubber-band selection.
        SetFocus(hwnd);
        f->hoverIndex = -1;
        f->marqueeAdd = ctrl || shift;
        f->marqueeBase = f->marqueeAdd ? f->selected : std::vector<int>{};
        if (!f->marqueeAdd) clear_selection(*f);
        f->marqueeActive = true;
        f->marqueeStart = f->marqueeEnd = local;
        f->clickCollapse = false;
        SetCapture(hwnd);
        redraw(*f);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT local = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (gTabDrag.pending && gTabDrag.fi == fi &&
            (abs(local.x - gTabDrag.start.x) > 5 || abs(local.y - gTabDrag.start.y) > 5)) {
            gTabDrag.pending = false;
            gTabDrag.active = true;
            HICON icon = nullptr;
            int tg = (gTabDrag.tab >= 0 && gTabDrag.tab < (int)fr.tabs.size())
                     ? fr.tabs[gTabDrag.tab] : -1;
            if (tg >= 0 && tg < (int)gCfg.groups.size() && !gCfg.groups[tg].items.empty())
                icon = desk::icon_for(desk::utf8_to_wide(gCfg.groups[tg].items[0].path));
            show_label_ghost(gTabDrag.label, icon);
        }
        if (gTabDrag.active && gTabDrag.fi == fi) {
            POINT screen = local; ClientToScreen(hwnd, &screen);
            move_ghost(screen);
            std::vector<int> others;
            for (int x : frames_at(screen)) if (x != fi) others.push_back(x);
            set_drop_highlight(others);
            return 0;
        }
        if (f->resizing) {
            POINT cur = local; ClientToScreen(hwnd, &cur);
            apply_frame_resize(*f, cur.x - f->resizeStartScreen.x,
                               cur.y - f->resizeStartScreen.y);
            return 0;
        }
        if (f->marqueeActive) {
            update_marquee_selection(*f, local);
            redraw(*f);
            return 0;
        }
        if (f->dragIndex >= 0 && !f->dragActive &&
            (abs(local.x - f->dragStart.x) > 5 || abs(local.y - f->dragStart.y) > 5)) {
            f->dragActive = true;
            f->clickCollapse = false;
            f->hoverIndex = -1;
            if (f->dragItems.empty()) f->dragItems = { f->dragIndex };
            if (f->dragItems.size() > 1) {
                std::wstring label = std::to_wstring(f->dragItems.size()) + L" 个项目";
                HICON icon = nullptr;
                for (int di : f->dragItems) {
                    if (di >= 0 && di < (int)gCfg.groups[gi].items.size()) {
                        icon = desk::icon_for(desk::utf8_to_wide(gCfg.groups[gi].items[di].path));
                        break;
                    }
                }
                show_label_ghost(label, icon);
            } else if (gi >= 0 && f->dragIndex < (int)gCfg.groups[gi].items.size()) {
                show_ghost(desk::utf8_to_wide(gCfg.groups[gi].items[f->dragIndex].path));
            }
        }
        if (f->dragActive) {
            POINT screen = local; ClientToScreen(hwnd, &screen);
            move_ghost(screen);
            set_drop_highlight(frames_at(screen));
            int h = -1;
            for (auto& of : gFrames) {
                if (of.frameIndex == fi) continue;
                RECT rc{}; GetWindowRect(of.hwnd, &rc);
                POINT p = screen; ScreenToClient(of.hwnd, &p);
                (void)rc;
                int ti = tile_at(of, p);
                if (ti >= 0) { h = ti; break; }
            }
            (void)h;
            redraw(*f);
            return 0;
        }
        int h = fr.collapsed ? -1 : tile_at(*f, local);
        int bh = 0;
        if (tabCount > 1) {
            int t = ui::tab_at(local.x, local.y, fs.cx, tabCount);
            if (t == ui::TAB_ASSIGN) bh = 2;
            else if (t == ui::TAB_DETACH) bh = 1;
        }
        if (h != f->hoverIndex || bh != f->tabBtnHover) {
            f->hoverIndex = h; f->tabBtnHover = bh; redraw(*f);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT local = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (f->marqueeActive) {
            update_marquee_selection(*f, local);
            f->marqueeActive = false;
            f->marqueeBase.clear();
            ReleaseCapture();
            redraw(*f);
            return 0;
        }
        if (gTabDrag.pending && gTabDrag.fi == fi) {
            int t = gTabDrag.tab;
            gTabDrag = TabDragState{};
            ReleaseCapture();
            if (t >= 0 && t < (int)fr.tabs.size()) {
                fr.active = t;
                f->scrollRow = 0;
                clear_selection(*f);
                fit_rows(fr);
                save_config(gCfg);
                position_frame(*f);
            }
            return 0;
        }
        if (gTabDrag.active && gTabDrag.fi == fi) {
            POINT screen = local; ClientToScreen(hwnd, &screen);
            int t = gTabDrag.tab;
            gTabDrag = TabDragState{};
            ReleaseCapture();
            hide_ghost();
            set_drop_highlight({});
            int dst = -1;
            for (int x : frames_at(screen)) if (x != fi) { dst = x; break; }
            if (dst >= 0) {
                move_tab_to_frame(fi, t, dst);   // drop on another frame -> merge
            } else {
                RECT own{}; GetWindowRect(hwnd, &own);
                if (!PtInRect(&own, screen)) detach_tab(fi, t, screen);  // tear off
            }
            return 0;
        }
        if (f->resizing) {
            f->resizing = false;
            f->resizeEdges = RE_NONE;
            fr.auto_rows = false;
            ReleaseCapture(); save_config(gCfg);
            return 0;
        }
        if (f->dragIndex >= 0 && gi >= 0) {
            bool dragged = f->dragActive;
            std::vector<int> drag = f->dragItems;
            if (drag.empty()) drag = { f->dragIndex };
            std::sort(drag.begin(), drag.end());
            drag.erase(std::unique(drag.begin(), drag.end()), drag.end());
            std::vector<std::wstring> paths;
            for (int i : drag)
                if (i >= 0 && i < (int)gCfg.groups[gi].items.size())
                    paths.push_back(desk::utf8_to_wide(gCfg.groups[gi].items[i].path));
            bool collapse = f->clickCollapse;
            int collapseIndex = f->clickCollapseIndex;
            f->dragIndex = -1; f->dragActive = false; f->hoverIndex = -1;
            f->dragItems.clear(); f->clickCollapse = false; f->clickCollapseIndex = -1;
            ReleaseCapture();
            hide_ghost();
            set_drop_highlight({});
            if (dragged) {
                if (paths.empty()) { redraw(*f); return 0; }
                POINT screen = local; ClientToScreen(hwnd, &screen);
                std::vector<int> targets = frames_at(screen);
                if (targets.size() == 1 && targets[0] == fi) {
                    // Same frame: insert/reorder with the make-room animation.
                    reorder_within_frame(fi, gi, drag, local);
                    return 0;
                }
                auto local_in = [&](int tfi) {
                    Frame* tf = frame_by_index(tfi);
                    POINT p = screen;
                    if (tf) ScreenToClient(tf->hwnd, &p);
                    return p;
                };
                if (targets.empty()) {
                    // Dropped on bare desktop -> physically move the selection
                    // back to its original desktop path, not just hide it, and
                    // put the new desktop icons at the drop point.
                    if (desk::is_empty_desktop_point(screen))
                        move_group_items_to_desktop(gi, drag, &screen);
                } else if (targets.size() == 1) {
                    int tfi = targets[0];
                    gDrop = PendingDrop{};
                    gDrop.active = true; gDrop.paths = paths; gDrop.srcFrame = fi;
                    gDrop.local = local_in(tfi);
                    finish_drop(tfi, gCfg.frames[tfi].active, gDrop.local);
                } else {
                    gDrop = PendingDrop{};
                    gDrop.active = true; gDrop.paths = paths; gDrop.srcFrame = fi;
                    gDrop.local = local_in(targets[0]);
                    gDrop.pickPt = screen;
                    PostMessageW(gMain, WM_PICK_DROP, 0, 0);
                }
                redraw_all();
                return 0;
            }
            if (collapse && collapseIndex >= 0) {
                f->selected = { collapseIndex };
                f->selectionAnchor = collapseIndex;
            }
            redraw(*f);
            return 0;
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        POINT pt; GetCursorPos(&pt);
        POINT local = pt; ScreenToClient(hwnd, &local);
        if (tabCount > 1 && local.y >= ui::TITLE_H && local.y < ui::TITLE_H + ui::TAB_H) {
            int t = ui::tab_at(local.x, local.y, fs.cx, tabCount);
            if (t >= 0) { show_tab_menu(hwnd, fi, t, pt); return 0; }
        }
        int idx = fr.collapsed ? -1 : tile_at(*f, local);
        if (idx >= 0) {
            normalize_selection(*f);
            if (!selection_has(f->selected, idx)) {
                f->selected = { idx };
                f->selectionAnchor = idx;
            } else {
                f->selectionAnchor = idx;
            }
            redraw(*f);
            show_item_menu(hwnd, fi, idx, pt);
        } else {
            // Right-clicking empty content is the desktop background menu; like
            // Explorer, it drops the current selection first. The title area
            // keeps the selection so it can act as the frame's own menu.
            if (!fr.collapsed && local.y >= ui::content_top(tabCount) && !f->selected.empty()) {
                clear_selection(*f);
                redraw(*f);
            }
            show_group_menu(hwnd, fi, pt);
        }
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop = (HDROP)wp;
        std::vector<std::wstring> paths;
        UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < n; ++i) {
            wchar_t buf[MAX_PATH]{};
            if (DragQueryFileW(drop, i, buf, MAX_PATH)) paths.push_back(buf);
        }
        DragFinish(drop);
        add_paths(fi, paths);
        f->dropActive = false;
        position_frame(*f);
        return 0;
    }
    case WM_KEYDOWN: {
        if (fr.collapsed) return 0;
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (wp == VK_ESCAPE) {
            if (f->marqueeActive) {
                f->marqueeActive = false;
                f->marqueeBase.clear();
                ReleaseCapture();
            }
            clear_selection(*f);
            redraw(*f);
            return 0;
        }
        if (wp == 'A' && ctrl) {
            select_all_visible(*f);
            redraw(*f);
            return 0;
        }
        if (wp == VK_F2) {
            normalize_selection(*f);
            if (f->selected.size() == 1) rename_item_in_frame(fi, f->selected[0]);
            return 0;
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (gTabDrag.active || gTabDrag.pending) {
            gTabDrag = TabDragState{};
            hide_ghost();
            set_drop_highlight({});
        }
        if (f->marqueeActive) {
            f->marqueeActive = false;
            f->marqueeBase.clear();
            redraw(*f);
        }
        if (f->resizing) {
            f->resizing = false;
            f->resizeEdges = RE_NONE;
        }
        if (f->dragIndex >= 0 || f->dragActive) {
            f->dragIndex = -1; f->dragActive = false; f->hoverIndex = -1;
            f->dragItems.clear(); f->clickCollapse = false; f->clickCollapseIndex = -1;
            hide_ghost();
            set_drop_highlight({});
            redraw(*f);
        }
        break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Add icons dialog
// ---------------------------------------------------------------------------
static LRESULT CALLBACK AddProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        RECT rc; GetClientRect(hwnd, &rc);
        gAddList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | LBS_MULTIPLESEL | LBS_SORT,
            12, 12, rc.right - 24, rc.bottom - 56, hwnd, nullptr, gInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            rc.right - 168, rc.bottom - 36, 72, 26, hwnd, (HMENU)IDM_DLG_OK, gInst, nullptr);
        CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            rc.right - 88, rc.bottom - 36, 72, 26, hwnd, (HMENU)IDM_DLG_CANCEL, gInst, nullptr);
        for (const auto& p : gAddCandidates)
            SendMessageW(gAddList, LB_ADDSTRING, 0, (LPARAM)desk::display_name(p).c_str());
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDM_DLG_OK) {
            int count = (int)SendMessageW(gAddList, LB_GETCOUNT, 0, 0);
            std::vector<std::wstring> picked;
            for (int i = 0; i < count; ++i) {
                if (SendMessageW(gAddList, LB_GETSEL, i, 0)) {
                    wchar_t buf[512]{};
                    SendMessageW(gAddList, LB_GETTEXT, i, (LPARAM)buf);
                    for (const auto& p : gAddCandidates)
                        if (desk::display_name(p) == buf) { picked.push_back(p); break; }
                }
            }
            int fi = (int)(INT_PTR)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
            add_paths(fi, picked);
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wp) == IDM_DLG_CANCEL) { DestroyWindow(hwnd); return 0; }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK RenameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        RECT rc; GetClientRect(hwnd, &rc);
        HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HWND label = CreateWindowExW(0, L"STATIC", gRenameLabel.c_str(),
            WS_CHILD | WS_VISIBLE, 14, 14, rc.right - 28, 22, hwnd, nullptr, gInst, nullptr);
        gRenameEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", gRenameText.c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            14, 40, rc.right - 28, 26, hwnd, (HMENU)2001, gInst, nullptr);
        HWND ok = CreateWindowExW(0, L"BUTTON", L"确定",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            rc.right - 178, rc.bottom - 42, 76, 28, hwnd, (HMENU)IDOK, gInst, nullptr);
        HWND cancel = CreateWindowExW(0, L"BUTTON", L"取消",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            rc.right - 94, rc.bottom - 42, 76, 28, hwnd, (HMENU)IDCANCEL, gInst, nullptr);
        for (HWND h : { label, gRenameEdit, ok, cancel }) SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
        SendMessageW(gRenameEdit, EM_LIMITTEXT, 260, 0);
        SendMessageW(gRenameEdit, EM_SETSEL, 0, -1);
        SetFocus(gRenameEdit);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            int n = GetWindowTextLengthW(gRenameEdit);
            std::wstring value((size_t)n, L'\0');
            if (n > 0) GetWindowTextW(gRenameEdit, value.data(), n + 1);
            gRenameText = value;
            gRenameAccepted = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool prompt_text(const wchar_t* title, const std::wstring& label,
                        const std::wstring& initial, std::wstring& result) {
    gRenameLabel = label;
    gRenameText = initial;
    gRenameAccepted = false;
    gRenameEdit = nullptr;
    int sw = (int)GetSystemMetrics(SM_CXSCREEN);
    int sh = (int)GetSystemMetrics(SM_CYSCREEN);
    int w = 440, h = 180;
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, CLASS_RENAME,
        title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        (sw - w) / 2, (sh - h) / 2, w, h, gMain, nullptr, gInst, nullptr);
    if (!dlg) return false;
    SetForegroundWindow(dlg);
    MSG msg;
    while (IsWindow(dlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            DestroyWindow(dlg);
            break;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            HWND focus = GetFocus();
            if (focus == gRenameEdit || focus == GetDlgItem(dlg, IDOK)) {
                SendMessageW(dlg, WM_COMMAND, IDOK, 0);
                continue;
            }
        }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    result = gRenameText;
    return gRenameAccepted;
}

static void rename_item_in_frame(int fi, int idx) {
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return;
    int gi = active_tab_group(gCfg.frames[fi]);
    if (gi < 0 || gi >= (int)gCfg.groups.size()) return;
    auto& items = gCfg.groups[gi].items;
    if (idx < 0 || idx >= (int)items.size()) return;
    DeskItem& item = items[idx];
    std::wstring current = desk::display_name(desk::utf8_to_wide(item.path));
    std::wstring value;
    if (!prompt_text(L"重命名", L"新名称（F2）：", current, value)) return;
    std::wstring err;
    if (!rename_item(gCfg, item, value, err)) {
        MessageBoxW(gMain, err.c_str(), L"重命名失败", MB_OK | MB_ICONWARNING);
        return;
    }
    save_config(gCfg);
    Frame* f = frame_by_index(fi);
    if (f) position_frame(*f);
}

static void create_new_in_frame(int fi, bool folder) {
    if (fi < 0 || fi >= (int)gCfg.frames.size()) return;
    FrameCfg& fr = gCfg.frames[fi];
    int gi = active_tab_group(fr);
    if (gi < 0 || gi >= (int)gCfg.groups.size()) return;

    wchar_t desktopBuf[32768]{};
    SHGetFolderPathW(nullptr, CSIDL_DESKTOP, nullptr, SHGFP_TYPE_CURRENT, desktopBuf);
    std::wstring desktop = desktopBuf;
    std::wstring lib = library_dir() + L"\\User";
    SHCreateDirectoryExW(nullptr, lib.c_str(), nullptr);

    const std::wstring base = folder ? L"新建文件夹" : L"新建文本文档";
    std::wstring libPath, deskPath, label;
    auto exists = [](const std::wstring& p) {
        return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
    };
    for (int n = 1; n < 10000; ++n) {
        label = n == 1 ? base : base + L" (" + std::to_wstring(n) + L")";
        if (!folder) label += L".txt";
        libPath = lib + L"\\" + label;
        deskPath = desktop.empty() ? L"" : desktop + L"\\" + label;
        if (!exists(libPath) && !exists(deskPath)) break;
        libPath.clear();
    }
    if (libPath.empty()) {
        MessageBoxW(gMain, L"无法生成不重复的新名称。", L"新建失败", MB_OK | MB_ICONWARNING);
        return;
    }

    if (folder) {
        if (!CreateDirectoryW(libPath.c_str(), nullptr)) {
            std::wstring msg = L"新建文件夹失败（错误 " + std::to_wstring(GetLastError()) + L"）";
            MessageBoxW(gMain, msg.c_str(), L"新建文件夹", MB_OK | MB_ICONWARNING);
            return;
        }
    } else {
        HANDLE h = CreateFileW(libPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            std::wstring msg = L"新建文本文档失败（错误 " + std::to_wstring(GetLastError()) + L"）";
            MessageBoxW(gMain, msg.c_str(), L"新建文本文档", MB_OK | MB_ICONWARNING);
            return;
        }
        CloseHandle(h);
    }

    DeskGroup& g = gCfg.groups[gi];
    DeskItem di;
    di.path = desk::wide_to_utf8(libPath);
    di.origin = desk::wide_to_utf8(deskPath);
    Frame* f = frame_by_index(fi);
    if (f && gMenuFrame == fi) {
        int tabCount = (int)fr.tabs.size();
        if (gMenuLocal.y >= ui::content_top(tabCount)) {
            POINT c = cell_at(gMenuLocal, tabCount);
            int col = std::clamp((int)c.x, 0, fr.cols - 1);
            int row = std::max(0, (int)c.y + f->scrollRow);
            bool occupied = false;
            for (const auto& it : g.items)
                if (it.col == col && it.row == row) { occupied = true; break; }
            if (!occupied) { di.col = col; di.row = row; }
        }
    }
    g.items.push_back(std::move(di));
    int idx = (int)g.items.size() - 1;
    if (fr.auto_rows) fit_rows(fr);
    else auto_layout(g, fr);
    if (f) {
        f->selected = { idx };
        f->selectionAnchor = idx;
        f->clickCollapse = false;
        f->clickCollapseIndex = -1;
        int row = g.items[idx].row;
        if (row >= f->scrollRow + fr.rows)
            f->scrollRow = std::max(0, row - fr.rows + 1);
    }
    save_config(gCfg);
    if (f) position_frame(*f);
    animate_landing(fi, gi);
    rename_item_in_frame(fi, idx);
}

static void rename_selected_item() {
    int gi = active_group_for_frame(gMenuFrame);
    if (gi < 0) return;
    std::vector<int> chosen = current_menu_selection();
    if (chosen.size() != 1) return;
    rename_item_in_frame(gMenuFrame, chosen[0]);
}

static void rename_group_by_index(int gi) {
    if (gi < 0 || gi >= (int)gCfg.groups.size()) return;
    std::wstring value;
    if (!prompt_text(L"重命名分类", L"分类名称：",
                     desk::utf8_to_wide(gCfg.groups[gi].name), value)) return;
    if (value.empty()) {
        MessageBoxW(gMain, L"分类名称不能为空。", L"重命名分类", MB_OK | MB_ICONWARNING);
        return;
    }
    std::string newName = desk::wide_to_utf8(value);
    for (size_t i = 0; i < gCfg.groups.size(); ++i)
        if ((int)i != gi && gCfg.groups[i].name == newName) {
            MessageBoxW(gMain, L"已经有同名分类了。", L"重命名分类", MB_OK | MB_ICONWARNING);
            return;
        }
    gCfg.groups[gi].name = desk::wide_to_utf8(value);
    save_config(gCfg);
    redraw_all();
}

static void open_add_dialog(int fi) {
    gAddCandidates.clear();
    for (const auto& p : desk::enum_desktop_files()) {
        std::string u = desk::wide_to_utf8(p);
        bool in = false;
        for (const auto& g : gCfg.groups)
            for (const auto& it : g.items) if (it.path == u) { in = true; break; }
        if (!in) gAddCandidates.push_back(p);
    }
    int sw = (int)GetSystemMetrics(SM_CXSCREEN), sh = (int)GetSystemMetrics(SM_CYSCREEN);
    int w = 380, h = 420;
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, CLASS_ADD,
        L"移入图标到收纳框（也可直接把桌面文件拖进框）", WS_CAPTION | WS_SYSMENU | WS_POPUP | WS_VISIBLE,
        (sw - w) / 2, (sh - h) / 2, w, h, gMain, nullptr, gInst, nullptr);
    if (!dlg) return;
    SetWindowLongPtrW(dlg, GWLP_USERDATA, (LONG_PTR)fi);
    SetForegroundWindow(dlg);
    MSG msg;
    while (IsWindow(dlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { DestroyWindow(dlg); break; }
        if (!IsDialogMessageW(dlg, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
}

// ---------------------------------------------------------------------------
// Frame management
// ---------------------------------------------------------------------------
static void create_frame(int fi) {
    if (fi >= (int)gCfg.frames.size()) return;
    Frame f;
    f.frameIndex = fi;
    FrameCfg& fr = gCfg.frames[fi];
    fit_rows(fr);
    SIZE s = frame_size(fr);
    f.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, CLASS_FRAME, nullptr,
        WS_POPUP | WS_VISIBLE, fr.x, fr.y, s.cx, s.cy,
        nullptr, nullptr, gInst, nullptr);
    if (!f.hwnd) return;
    DragAcceptFiles(f.hwnd, TRUE);
    gFrames.push_back(f);
    size_t idx = gFrames.size() - 1;
    SetWindowLongPtrW(f.hwnd, GWLP_USERDATA, (LONG_PTR)idx);
    position_frame(gFrames[idx]);
}

static void rebuild_frames() {
    gTabDrag = TabDragState{};
    gGhostAnim.active = false;
    gGuideSt.on = false;
    for (auto& f : gFrames) if (f.hwnd) DestroyWindow(f.hwnd);
    gFrames.clear();
    for (size_t i = 0; i < gCfg.frames.size(); ++i) create_frame((int)i);
    // Keep the config in sync with where the windows actually ended up, so a
    // restart never places a frame somewhere else than the last visible state.
    for (auto& f : gFrames) {
        if (!f.hwnd || f.frameIndex >= (int)gCfg.frames.size()) continue;
        RECT rc{}; GetWindowRect(f.hwnd, &rc);
        gCfg.frames[f.frameIndex].x = rc.left;
        gCfg.frames[f.frameIndex].y = rc.top;
    }
    save_config(gCfg);   // persist fit_rows results + real positions
}

static void toggle_pure_mode() {
    gPureMode = !gPureMode;
    for (auto& f : gFrames) {
        ShowWindow(f.hwnd, gPureMode ? SW_HIDE : SW_SHOWNA);
        // Layered frames are painted with UpdateLayeredWindow rather than
        // WM_PAINT, so a hidden frame needs an explicit repaint when shown
        // again.  Without this the frame is "visible" but its layered content
        // is empty after leaving pure mode.
        if (!gPureMode) position_frame(f);
    }
    if (gPureMode) {
        desk::set_native_icons_visible(false);
    } else {
        // The double-click / pure-mode toggle controls the organizer and the
        // native desktop icons together.  Do not let "hide system icons when
        // the desktop is empty" keep the icons hidden when the user switches
        // the organizer back on.
        desk::set_native_icons_visible(true);
    }
}

static void classify_all() {
    // Collect every item from every group plus unassigned desktop files.
    std::vector<std::wstring> all;
    std::map<std::string, std::string> origins;
    for (auto& g : gCfg.groups) {
        for (const auto& it : g.items) {
            all.push_back(desk::utf8_to_wide(it.path));
            if (!it.origin.empty()) origins[it.path] = it.origin;
        }
        g.items.clear();
    }
    for (const auto& p : desk::enum_desktop_files()) {
        bool found = false;
        for (const auto& q : all) if (q == p) { found = true; break; }
        if (!found) all.push_back(p);
    }
    int fallbackGroup = fallback_group_index(gCfg);

    std::vector<int> picks(all.size(), -1);
    std::vector<std::wstring> unknownNames;
    std::vector<size_t> unknownAt;
    for (size_t i = 0; i < all.size(); ++i) {
        picks[i] = classify_path(all[i], gCfg);
        if (picks[i] == fallbackGroup && gCfg.ai.enabled) {
            unknownNames.push_back(desk::display_name(all[i]));
            unknownAt.push_back(i);
        }
    }
    // Only items no local rule matched are sent to the optional model.
    if (!unknownNames.empty()) {
        std::vector<std::string> gnames;
        for (const auto& g : gCfg.groups) gnames.push_back(g.name);
        auto guesses = ai_classify(unknownNames, gnames, gCfg.ai);
        for (size_t k = 0; k < guesses.size() && k < unknownAt.size(); ++k) {
            if (guesses[k].empty()) continue;
            for (size_t gi = 0; gi < gCfg.groups.size(); ++gi)
                if (gCfg.groups[gi].name == guesses[k]) { picks[unknownAt[k]] = (int)gi; break; }
        }
    }
    for (size_t i = 0; i < all.size(); ++i) {
        int gi = picks[i];
        if (gi < 0 || gi >= (int)gCfg.groups.size()) gi = 0;
        DeskItem di; di.path = desk::wide_to_utf8(all[i]);
        auto oi = origins.find(di.path);
        if (oi != origins.end()) di.origin = oi->second;
        gCfg.groups[gi].items.push_back(di);
    }
    for (auto& fr : gCfg.frames)
        for (int gi : fr.tabs) {
            auto_layout(gCfg.groups[gi], fr);
        }
    save_config(gCfg);
    for (auto& fr : gCfg.frames) fit_rows(fr);
    for (auto& f : gFrames) position_frame(f);
}

static void append_failed_paths(std::wstring& msg, const std::vector<std::wstring>& paths) {
    for (size_t i = 0; i < paths.size() && i < 6; ++i)
        msg += L"\n  • " + desk::display_name(paths[i]);
    if (paths.size() > 6) msg += L"\n  …";
}

static void ingest_desktop_now() {
    DesktopMoveResult res;
    // Explicit "collect" clears the keep-on-desktop exceptions.
    move_desktop_items_to_library(gCfg, res, L"", L"", L"", false);
    if (res.moved > 0 || res.added > 0) {
        for (auto& fr : gCfg.frames)
            for (int gi : fr.tabs)
                if (gi >= 0 && gi < (int)gCfg.groups.size())
                    auto_layout(gCfg.groups[gi], fr);
        rebuild_frames();
    }
    refresh_native_icon_visibility();
    std::wstring msg = L"已把 " + std::to_wstring(res.moved) + L" 个桌面项目移入收纳库";
    if (res.added > 0) msg += L"（其中新发现 " + std::to_wstring(res.added) + L" 个）";
    msg += L"。";
    if (res.released > 0) {
        msg += L"\n\n有 " + std::to_wstring(res.released) +
               L" 个识别不出的快捷方式已退回桌面（收纳框只收能认出来的快捷方式）。";
    }
    if (res.failed > 0) {
        msg += L"\n\n有 " + std::to_wstring(res.failed) +
               L" 个项目没有移动成功（可能正在使用或权限不足）：";
        append_failed_paths(msg, res.failedPaths);
        msg += L"\n\n关闭占用这些文件的程序后可以重试。";
    } else if (res.moved == 0) {
        msg = L"桌面上没有待收纳的项目。";
    }
    MessageBoxW(gMain, msg.c_str(), L"收纳桌面项目",
                MB_OK | (res.failed > 0 ? MB_ICONWARNING : MB_ICONINFORMATION));
}

static void restore_desktop_now() {
    int r = MessageBoxW(gMain,
        L"将把收纳库里的桌面项目全部移回原来的桌面位置，并从收纳框中移除。\n\n"
        L"这些文件会留在桌面，不会被启动自动收纳再次抓回；新放到桌面的其他文件仍按设置处理。是否继续？",
        L"全部移出到桌面", MB_YESNO | MB_ICONQUESTION);
    if (r != IDYES) return;
    DesktopRestoreResult res;
    restore_library_items(gCfg, res);
    if (res.restored > 0) {
        for (auto& fr : gCfg.frames)
            for (int gi : fr.tabs)
                if (gi >= 0 && gi < (int)gCfg.groups.size())
                    auto_layout(gCfg.groups[gi], fr);
        rebuild_frames();
    }
    refresh_native_icon_visibility();
    std::wstring msg;
    if (res.restored > 0)
        msg = L"已把 " + std::to_wstring(res.restored) + L" 个项目移回桌面。";
    else
        msg = L"收纳库里没有可移出的桌面项目。";
    if (res.failed > 0) {
        msg += L"\n\n有 " + std::to_wstring(res.failed) + L" 个项目移出失败：";
        append_failed_paths(msg, res.failedPaths);
    } else if (res.restored > 0) {
        msg += L"\n\n它们会留在桌面，不会被自动收纳再次抓回。";
    }
    MessageBoxW(gMain, msg.c_str(), L"全部移出到桌面",
                MB_OK | (res.failed > 0 ? MB_ICONWARNING : MB_ICONINFORMATION));
}

static void open_library_dir() {
    std::wstring lib = library_dir();
    SHCreateDirectoryExW(nullptr, lib.c_str(), nullptr);
    ShellExecuteW(nullptr, L"open", lib.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

static void apply_settings_global() {
    refresh_native_icon_visibility();
    ui::set_scale(gCfg.settings.frame_scale / 100.0f);
    ui::set_icon_size(gCfg.settings.icon_size);
    for (auto& f : gFrames) position_frame(f);
}

// Frames are real top-level popup windows, so once activated they can end up
// above ordinary application windows. Desktop organizers are expected to live
// at the desktop layer: always visible on the wallpaper, never over an app.
// When another application is in the foreground we re-insert every frame just
// above the shell (desktop) window in the Z-order, which keeps them below all
// normal windows without hiding them behind the wallpaper.
// Walk down the Z-order from a frame to the desktop shell. If any visible
// window belonging to another application is met on the way, the frame is
// floating above an app and must be pushed back down to the desktop layer.
static bool is_desktop_chrome(HWND h) {
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    return wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 ||
           wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0;
}

// The desktop icon list (SHELLDLL_DefView) is hosted by Progman OR by a
// WorkerW (wallpaper engines / multi-monitor setups). GetShellWindow() only
// returns Progman, so anchoring there can put frames UNDER the WorkerW that
// owns the icon view -- explorer then eats every click, right-click and drop.
static HWND desktop_anchor() {
    HWND prog = GetShellWindow();
    HWND w = nullptr;
    while ((w = FindWindowExW(nullptr, w, L"WorkerW", nullptr)) != nullptr)
        if (FindWindowExW(w, nullptr, L"SHELLDLL_DefView", nullptr)) return w;
    if (prog && FindWindowExW(prog, nullptr, L"SHELLDLL_DefView", nullptr)) return prog;
    return prog;
}

// Healthy state: walking DOWN the Z-order from a frame reaches the desktop
// anchor without meeting another app (frames live above the desktop icon layer,
// below every app). Anything else means the frame is either covering an app or
// buried under explorer's icon view (input swallowed).
static bool frame_needs_fix(HWND frame, HWND anchor) {
    HWND h = frame;
    for (int i = 0; i < 256; ++i) {
        h = GetWindow(h, GW_HWNDNEXT);   // next lower window
        if (!h) return true;              // anchor is above us -> under the desktop
        if (h == anchor) return false;   // reached the desktop layer cleanly
        if (!IsWindowVisible(h) || is_desktop_chrome(h)) continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid != GetCurrentProcessId()) return true;  // app below the frame
    }
    return false;
}

static void enforce_desktop_zorder() {
    if (!gCfg.settings.desktop_only || gPureMode || gDraggingWindow) return;
    HWND anchor = desktop_anchor();
    if (!anchor) return;
    for (auto& f : gFrames) {
        if (!f.hwnd || !IsWindow(f.hwnd)) continue;
        if (!frame_needs_fix(f.hwnd, anchor)) continue;
        SetWindowPos(f.hwnd, anchor, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
}

static void open_settings() {
    settings::Hooks hooks;
    hooks.on_apply = []() { save_config(gCfg); for (auto& f : gFrames) position_frame(f); };
    hooks.on_rebuild = []() { for (auto& f : gFrames) if (f.hwnd) { /* no-op */ } rebuild_frames(); };
    hooks.on_classify = []() { classify_all(); };
    hooks.on_global = []() { apply_settings_global(); };
    settings::show(gInst, gMain, gCfg, hooks);
}

// ---------------------------------------------------------------------------
// Tray / main message-only window
// ---------------------------------------------------------------------------
static LRESULT CALLBACK MouseHookProc(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0 && wp == WM_MOUSEWHEEL) {
        // Layered popup frames never take focus, so Windows may not deliver
        // WM_MOUSEWHEEL to them. Route wheel input under the cursor ourselves.
        MSLLHOOKSTRUCT* ms = (MSLLHOOKSTRUCT*)lp;
        HWND h = WindowFromPoint(ms->pt);
        wchar_t cls[64]{};
        if (h) GetClassNameW(h, cls, 64);
        if (wcscmp(cls, L"DesktopButlerNativeFrame") == 0) {
            POINT p = ms->pt; ScreenToClient(h, &p);
            PostMessageW(h, WM_MOUSEWHEEL,
                         MAKEWPARAM(0, (short)HIWORD(ms->mouseData)),
                         MAKELPARAM(p.x, p.y));
            return 1;
        }
    }
    if (code >= 0 && wp == WM_LBUTTONDOWN) {
        MSLLHOOKSTRUCT* ms = (MSLLHOOKSTRUCT*)lp;
        DWORD now = GetTickCount();
        POINT pt = ms->pt;
        bool dbl = (now - gHookClickTime <= 350) &&
                   abs(pt.x - gHookClickPt.x) <= 12 && abs(pt.y - gHookClickPt.y) <= 12;
        gHookClickTime = now; gHookClickPt = pt;
        if (dbl && gMain && desk::is_empty_desktop_point(pt))
            PostMessageW(gMain, WM_CHECK_DBL, (WPARAM)pt.x, (LPARAM)pt.y);
    }
    return CallNextHookEx(gMouseHook, code, wp, lp);
}

static LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    // Forward owner-draw shell menu messages so Windows draws its own icons.
    if (gShell.cm3 || gShell.cm) {
        if (msg == WM_INITMENUPOPUP || msg == WM_DRAWITEM || msg == WM_MEASUREITEM ||
            msg == WM_MENUCHAR || msg == WM_MENUSELECT) {
            LRESULT result = 0;
            if (gShell.handle(msg, wp, lp, &result)) return result;
        }
    }
    switch (msg) {
    case WM_TIMER:
        if (wp == IDT_ANIM) anim_tick();
        else if (wp == IDT_ZORDER) enforce_desktop_zorder();
        return 0;
    case WM_CREATE: {
        NOTIFYICONDATAW ni{};
        ni.cbSize = sizeof(ni); ni.hWnd = hwnd; ni.uID = 1;
        ni.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        ni.uCallbackMessage = WM_TRAYICON;
        ni.hIcon = (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
        wcscpy_s(ni.szTip, L"XiaoU Desk \u00b7 \u5c0fU\u684c\u9762");
        Shell_NotifyIconW(NIM_ADD, &ni);
        RegisterHotKey(hwnd, 1, MOD_CONTROL | MOD_SHIFT, 'D');
        upd::cleanup_old();
        start_update_check(true);  // 启动时静默查一次，有新版本才弹托盘气泡
        return 0;
    }
    case WM_TRAYICON:
        if (lp == WM_LBUTTONUP || lp == WM_RBUTTONUP) show_tray_menu();
        return 0;
    case WM_HOTKEY:
        if (wp == 1) toggle_pure_mode();
        return 0;
    case WM_COMMAND:
        handle_menu_command(LOWORD(wp));
        return 0;
    case WM_TOGGLE_PURE: toggle_pure_mode(); return 0;
    case WM_UPDATE_RESULT: {
        int mode = (int)wp;
        gUpdBusy = false;
        if (!gUpdOk) {
            if (mode != 2)
                MessageBoxW(nullptr, (L"没能查到最新版本。\n\n" + gUpdErr).c_str(),
                            L"XiaoU Desk · 更新", MB_OK | MB_ICONWARNING);
            return 0;
        }
        if (upd::compare_version(gUpdLatest.tag, upd::kVersion) <= 0) {
            gUpdTag.clear();
            if (mode != 2)
                MessageBoxW(nullptr, (std::wstring(L"已经是最新版本 v") + upd::kVersion).c_str(),
                            L"XiaoU Desk · 更新", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        gUpdTag = gUpdLatest.tag;
        if (mode == 2) {
            // 后台查到新版：托盘气泡提示一次，不打断操作
            NOTIFYICONDATAW ni{};
            ni.cbSize = sizeof(ni);
            ni.hWnd = hwnd;
            ni.uID = 1;
            ni.uFlags = NIF_INFO;
            ni.dwInfoFlags = NIIF_INFO;
            wcscpy_s(ni.szInfoTitle, L"XiaoU Desk 有新版本");
            swprintf_s(ni.szInfo, L"最新 %ls，右键托盘图标选「检查更新…」即可升级",
                       gUpdTag.c_str());
            Shell_NotifyIconW(NIM_MODIFY, &ni);
            return 0;
        }
        std::wstring msg = L"当前版本 v" + std::wstring(upd::kVersion) + L"\n最新版本 " +
                           gUpdTag +
                           L"\n\n现在下载并更新吗？装好后 XiaoU Desk 会自动重启，"
                           L"桌面收纳与配置都不受影响。";
        if (MessageBoxW(nullptr, msg.c_str(), L"XiaoU Desk · 发现新版本",
                        MB_YESNO | MB_ICONINFORMATION) == IDYES) {
            gUpdBusy = true;
            CreateThread(nullptr, 0, update_apply_thread, nullptr, 0, nullptr);
        }
        return 0;
    }
    case WM_UPDATE_DONE: {
        gUpdBusy = false;
        if (!wp) {
            MessageBoxW(nullptr, (L"下载新版本失败。\n\n" + gUpdErr).c_str(),
                        L"XiaoU Desk · 更新失败", MB_OK | MB_ICONWARNING);
            return 0;
        }
        std::wstring tmp = upd::temp_file(L"XiaoUDesk.new.exe");
        std::wstring err;
        if (upd::replace_self_and_restart(tmp, &err)) {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);  // 更新器在本进程退出后拉起新版
            return 0;
        }
        MessageBoxW(nullptr, err.c_str(), L"XiaoU Desk · 更新失败", MB_OK | MB_ICONERROR);
        return 0;
    }
    case WM_CHECK_DBL: {
        POINT pt = { (int)wp, (int)lp };
        if (desk::is_empty_desktop_point(pt) && frames_at(pt).empty() &&
            !desk::is_desktop_icon_point(pt))
            toggle_pure_mode();
        return 0;
    }
    case WM_REFRESH_ALL: rebuild_frames(); return 0;
    case WM_OPEN_ADD: open_add_dialog((int)wp); return 0;
    case WM_OPEN_SETTINGS: open_settings(); return 0;
    case WM_EXTERNAL_ACTION:
        switch ((int)wp) {
        case ACT_SHOW:
            if (gPureMode) toggle_pure_mode();
            break;
        case ACT_SETTINGS:
            PostMessageW(hwnd, WM_OPEN_SETTINGS, 0, 0);
            break;
        case ACT_COLLECT:
            ingest_desktop_now();
            break;
        case ACT_LIBRARY:
            open_library_dir();
            break;
        case ACT_RESTORE:
            restore_desktop_now();
            break;
        case ACT_VIEW:
            if (!gLaunchViewPath.empty()) show_image_viewer(gLaunchViewPath);
            break;
        default:
            break;
        }
        return 0;
    case WM_PICK_DROP: pick_drop_target_from_pending(); return 0;
    case WM_DESTROY: {
        NOTIFYICONDATAW ni{}; ni.cbSize = sizeof(ni); ni.hWnd = hwnd; ni.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &ni);
        UnregisterHotKey(hwnd, 1);
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int parse_launch_action() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int action = ACT_NONE;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (_wcsicmp(argv[i], L"/show") == 0) action = ACT_SHOW;
            else if (_wcsicmp(argv[i], L"/settings") == 0) action = ACT_SETTINGS;
            else if (_wcsicmp(argv[i], L"/collect") == 0) action = ACT_COLLECT;
            else if (_wcsicmp(argv[i], L"/library") == 0) action = ACT_LIBRARY;
            else if (_wcsicmp(argv[i], L"/restore") == 0) action = ACT_RESTORE;
            else if (_wcsicmp(argv[i], L"/view") == 0) {
                if (i + 1 < argc) { gLaunchViewPath = argv[++i]; action = ACT_VIEW; }
            }
        }
        LocalFree(argv);
    }
    return action;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    (void)nCmdShow;
    gInst = hInst;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int launchAction = parse_launch_action();
    HANDLE singleInstance = CreateMutexW(nullptr, FALSE, L"Local\\XiaoUDeskSingleInstance");
    if (singleInstance && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (launchAction != ACT_NONE) {
            HWND main = nullptr;
            for (int i = 0; i < 100 && !main; ++i) {
                main = FindWindowW(CLASS_MAIN, nullptr);
                if (!main) Sleep(50);
            }
            if (main) PostMessageW(main, WM_EXTERNAL_ACTION, launchAction, 0);
            CloseHandle(singleInstance);
            return 0;
        }
        MessageBoxW(nullptr,
            L"已经有一个 XiaoU Desk 在运行了。\n\n请使用已打开的程序，或先关掉它再启动。",
            L"XiaoU Desk · 已有程序运行",
            MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
        CloseHandle(singleInstance);
        return 0;
    }
    gStartupAction = launchAction;
    InitCommonControls();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    Gdiplus::GdiplusStartupInput gsi;
    Gdiplus::GdiplusStartup(&gGdiplusToken, &gsi, nullptr);
    desk::register_desktop_context_menu();

    auto reg = [&](const wchar_t* name, WNDPROC proc, HICON icon = nullptr) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc); wc.lpfnWndProc = proc; wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW); wc.hIcon = icon;
        wc.lpszClassName = name;
        RegisterClassExW(&wc);
    };
    reg(CLASS_MAIN, MainProc, (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_APPICON),
        IMAGE_ICON, 0, 0, LR_DEFAULTCOLOR | LR_DEFAULTSIZE));
    reg(CLASS_FRAME, FrameProc);
    reg(CLASS_ADD, AddProc);
    reg(CLASS_RENAME, RenameProc);
    reg(CLASS_GHOST, DefWindowProcW);
    reg(CLASS_GUIDE, DefWindowProcW);
    reg(CLASS_VIEWER, ViewerProc);

    gCfg = load_config();
    if (!gCfg.initialized || gCfg.frames.empty()) first_run_setup();
    if (gCfg.settings.auto_ingest_desktop) {
        move_desktop_items_to_library(gCfg, gStartupMove);
    }
    ui::set_scale(gCfg.settings.frame_scale / 100.0f);
    ui::set_icon_size(gCfg.settings.icon_size);
    for (auto& fr : gCfg.frames)
        for (int gi : fr.tabs)
            if (gi >= 0 && gi < (int)gCfg.groups.size()) auto_layout(gCfg.groups[gi], fr);
    refresh_native_icon_visibility();

    gMain = CreateWindowExW(0, CLASS_MAIN, L"XiaoU Desk",
                            WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    ShowWindow(gMain, SW_HIDE);

    rebuild_frames();
    if (gStartupMove.failed > 0) {
        std::wstring msg = L"有 " + std::to_wstring(gStartupMove.failed) +
            L" 个桌面项目没能搬进收纳库（可能正在使用或权限不足），它们还在桌面。\n\n";
        for (size_t i = 0; i < gStartupMove.failedPaths.size() && i < 6; ++i)
            msg += L"  • " + desk::display_name(gStartupMove.failedPaths[i]) + L"\n";
        if (gStartupMove.failedPaths.size() > 6) msg += L"  …\n";
        msg += L"\n关闭占用这些文件的程序后，可在托盘菜单 “桌面项目 → 收纳桌面项目” 重试。";
        MessageBoxW(gMain, msg.c_str(), L"部分桌面项目未移入收纳库",
                    MB_OK | MB_ICONWARNING | MB_TOPMOST);
    }
    if (gStartupAction != ACT_NONE)
        PostMessageW(gMain, WM_EXTERNAL_ACTION, gStartupAction, 0);
    SetTimer(gMain, IDT_ZORDER, 300, nullptr);
    gMouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHookProc, hInst, 0);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (gMouseHook) UnhookWindowsHookEx(gMouseHook);
    gShell.release();
    Gdiplus::GdiplusShutdown(gGdiplusToken);
    CoUninitialize();
    if (singleInstance) CloseHandle(singleInstance);
    return 0;
}

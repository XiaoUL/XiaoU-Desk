#pragma once
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wtypes.h>
#ifndef _PROPID_DEFINED
#define _PROPID_DEFINED
typedef ULONG PROPID;
#endif
#include <gdiplus.h>
#include <string>
#include <vector>
#include <functional>

namespace ui {

// Geometry (physical pixels). These are runtime values so the whole frame can
// be zoomed from the settings center; set_scale() rescales all of them together,
// including hit-testing helpers, so drawing and mouse input never disagree.
extern int TITLE_H;    // header with title + buttons
extern int TAB_H;     // tab strip, only when a frame hosts >1 group
extern int CELL_W;
extern int CELL_H;
extern int PAD_X;
extern int PAD_Y;
extern int PAD_BOTTOM;
extern int RADIUS;
extern int SHADOW;    // reserved margin for the drop shadow

float scale();
void  set_scale(float s);        // 0.70 .. 1.30

inline int frame_width(int cols) { return PAD_X * 2 + cols * CELL_W + SHADOW; }
int content_top(int tabCount);
int frame_height(int rows, int tabCount);
RECT tile_rect(int col, int row, int tabCount);

constexpr int BTN_ADD      = 0;
constexpr int BTN_SETTINGS = 1;
constexpr int BTN_COLLAPSE = 2;
constexpr int BTN_NONE     = -1;

// Tab-strip hit testing (local x,y). Returns tab index, or special values.
constexpr int TAB_NONE    = -1;
constexpr int TAB_ASSIGN  = -100;   // "assign to group" drop-down button
constexpr int TAB_DETACH  = -101;   // "detach tab into its own frame" button

// Palette. accent/glass/border/text are 0xRRGGBB.
struct Theme {
    const wchar_t* name;
    DWORD accent;
    DWORD glassTop;
    DWORD glassBottom;
    DWORD border;
    DWORD text;
    DWORD subtext;
    bool  dark;
};

const Theme& theme_at(int index);
int theme_count();
void set_custom_color(DWORD rgb);      // override accent for the "自定义" theme
const Theme theme_for(int index, DWORD customColor, bool useCustom);

int icon_size();
void set_icon_size(int px);

// Title-bar button hit test by local coordinate (window width w).
int title_button_at(int x, int y, int w);
// Tab hit test; tabCount = number of tabs, w = window width.
int tab_at(int x, int y, int w, int tabCount);

struct Tile {
    std::wstring label;
    HICON icon = nullptr;
    int col = 0;
    int row = 0;
    float offsetX = 0.0f;   // temporary slide offset while making room
    float offsetY = 0.0f;
};

struct TabLabel {
    std::wstring name;
    bool active = false;
};

// Draw the whole independent frame window.
void draw_frame(HDC hdc, int w, int h, const std::wstring& title,
               int themeIndex, DWORD customColor, bool useCustom,
               int opacity, bool collapsed,
               const std::vector<TabLabel>& tabs,
               const std::vector<Tile>& tiles,
               int hoverIndex, int dragIndex, bool dropActive,
               int tabBtnHover, float pulse = 0.0f,
               int landTile = -1, float landP = 1.0f,
               int scrollTop = 0, int totalRows = 0, int visibleRows = 0,
               const std::vector<int>& selectedTiles = {},
               const RECT* marquee = nullptr,
               bool animatingCollapse = false,
               float arrowP = -1.0f);

// Drag ghost (small translucent window following the cursor).
void draw_ghost(HDC hdc, int w, int h, HICON icon, const std::wstring& label,
               float scale = 1.0f, float alpha = 1.0f);

// Glowing alignment line shown while a frame is snapped to another frame's edge.
void draw_snap_guide(HDC hdc, int w, int h, bool vertical, float alpha);

// Render per-pixel-alpha content into a layered window via UpdateLayeredWindow.
void paint_layered(HWND hwnd, int w, int h,
                   const std::function<void(HDC)>& draw);

} // namespace ui

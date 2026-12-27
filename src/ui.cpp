#include "ui.hpp"
#include <algorithm>
#include <cstring>
#include <cmath>

namespace ui {
namespace {
using namespace Gdiplus;

// Internal geometry, scaled together with the exported geometry below so that
// drawing and hit-testing always agree at any zoom level.
int TAB_W = 90;
int TAB_ASSIGN_W = 74;
int TAB_DETACH_W = 56;
int TAB_BTN_GAP = 4;
int BTN_W = 28;
int BTN_GAP = 4;
int BTN_RIGHT = 12;

float g_scale = 1.0f;
int g_icon_size = 48;
DWORD g_custom_color = 0x5B8DEF;

// Round a base (100%) pixel value to the current zoom level.
int S(int base) { return std::max(1, (int)std::lround(base * g_scale)); }
REAL SR(int base) { return (REAL)base * g_scale; }

Color c(DWORD rgb, BYTE a) {
    return Color(a, (BYTE)((rgb >> 16) & 0xFF), (BYTE)((rgb >> 8) & 0xFF), (BYTE)(rgb & 0xFF));
}

Color fade(Color x, float a) {
    if (a < 0.0f) a = 0.0f; if (a > 1.0f) a = 1.0f;
    return Color((BYTE)(x.GetAlpha() * a), x.GetRed(), x.GetGreen(), x.GetBlue());
}

float ease_out(float p) { float q = 1.0f - p; return 1.0f - q * q * q; }

void build_rounded(GraphicsPath& p, int x, int y, int w, int h, int r) {
    if (w <= 0 || h <= 0) return;
    r = std::min(r, std::min(w, h) / 2);
    p.AddArc(x, y, 2 * r, 2 * r, 180, 90);
    p.AddArc(x + w - 2 * r, y, 2 * r, 2 * r, 270, 90);
    p.AddArc(x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90);
    p.AddArc(x, y + h - 2 * r, 2 * r, 2 * r, 90, 90);
    p.CloseFigure();
}

void fill_rounded(Graphics& g, int x, int y, int w, int h, int r, const Brush& brush) {
    GraphicsPath p; build_rounded(p, x, y, w, h, r);
    g.FillPath(&brush, &p);
}

float text_width(Graphics& g, Font& f, const std::wstring& s) {
    if (s.empty()) return 0.0f;
    RectF bb;
    g.MeasureString(s.c_str(), (INT)s.size(), &f, PointF(0, 0), &bb);
    return bb.Width;
}

std::wstring fit_line(Graphics& g, Font& f, std::wstring s, float maxW) {
    if (text_width(g, f, s) <= maxW) return s;
    while (!s.empty() && text_width(g, f, s + L"…") > maxW) s.pop_back();
    return s + L"…";
}

void wrap_two_lines(Graphics& g, Font& f, const std::wstring& s, float maxW,
                    std::wstring& a, std::wstring& b) {
    a.clear(); b.clear();
    if (text_width(g, f, s) <= maxW) { a = s; return; }
    size_t mid = s.size() / 2;
    size_t split = mid;
    float bestDiff = 1e9f;
    for (size_t i = std::max<size_t>(1, mid - 4); i <= std::min(s.size() - 1, mid + 4); ++i) {
        if (s[i] == L' ') continue;
        float w1 = text_width(g, f, s.substr(0, i));
        float w2 = text_width(g, f, s.substr(i));
        float d = (float)fabs(w1 - w2);
        if (d < bestDiff) { bestDiff = d; split = i; }
    }
    a = fit_line(g, f, s.substr(0, split), maxW);
    b = fit_line(g, f, s.substr(split), maxW);
}

int tab_width(int bw, int tabCount) {
    if (tabCount <= 1) return 0;
    int available = bw - PAD_X * 2;   // tab strip no longer hosts action buttons
    int n = std::min(tabCount, 6);
    if (n < 1) n = 1;
    return std::max(S(48), available / n);
}

} // namespace

const Theme& theme_at(int index) {
    static const Theme themes[] = {
        { L"云母白", 0x2F7BEA, 0xFAFCFF, 0xE8EDF6, 0xFFFFFF, 0x1A2130, 0x6B7688, false },
        { L"深空黑", 0x6FA8FF, 0x242932, 0x161A21, 0x3C4453, 0xF2F5FA, 0x98A3B5, true  },
        { L"极光蓝", 0x4FC3F7, 0x123049, 0x0B1D30, 0x2C6898, 0xEAF7FF, 0x8DBBD9, true  },
        { L"暮光紫", 0xB79BFF, 0x2B2245, 0x191431, 0x574A85, 0xF6F1FF, 0xB4A6D8, true  },
        { L"薄荷青", 0x5FE0B4, 0x12332D, 0x0B221E, 0x2E7967, 0xEBFFF8, 0x8FCDBB, true  },
        { L"砂金",   0xF2C57C, 0x393024, 0x231B13, 0x826843, 0xFFF6E8, 0xC7B08A, true  },
        { L"自定义", 0x5B8DEF, 0x22272F, 0x14181F, 0x3A4250, 0xF3F6FB, 0x9BA6B6, true  },
    };
    if (index < 0 || index >= (int)(sizeof(themes) / sizeof(themes[0]))) index = 0;
    return themes[index];
}

int theme_count() { return 7; }

void set_custom_color(DWORD rgb) { g_custom_color = rgb & 0xFFFFFF; }

const Theme theme_for(int index, DWORD customColor, bool useCustom) {
    if (useCustom || index >= theme_count() - 1) {
        static Theme custom;
        custom.name = L"自定义";
        custom.accent = customColor & 0xFFFFFF;
        custom.glassTop = 0x22272F;
        custom.glassBottom = 0x14181F;
        custom.border = customColor & 0xFFFFFF;
        custom.text = 0xF3F6FB;
        custom.subtext = 0x9BA6B6;
        custom.dark = true;
        return custom;
    }
    return theme_at(index);
}

// Exported geometry (physical pixels at the current zoom).
int TITLE_H = 42, TAB_H = 34, CELL_W = 96, CELL_H = 104;
int PAD_X = 14, PAD_Y = 10, PAD_BOTTOM = 14, RADIUS = 14, SHADOW = 8;

float scale() { return g_scale; }
void set_scale(float s) {
    g_scale = std::clamp(s, 0.70f, 1.30f);
    TITLE_H = S(42);  TAB_H = S(34);
    CELL_W  = S(96);  CELL_H = S(104);
    PAD_X   = S(14);  PAD_Y = S(10);
    PAD_BOTTOM = S(14); RADIUS = S(14); SHADOW = S(8);
    TAB_W = S(90); TAB_ASSIGN_W = S(74); TAB_DETACH_W = S(56);
    TAB_BTN_GAP = S(4);
    BTN_W = S(28); BTN_GAP = S(4); BTN_RIGHT = S(12);
}

int icon_size() { return std::clamp(S(g_icon_size), 20, 96); }
void set_icon_size(int px) { g_icon_size = std::clamp(px, 32, 64); }

int content_top(int tabCount) { return TITLE_H + (tabCount > 1 ? TAB_H : 0); }

int frame_height(int rows, int tabCount) {
    return content_top(tabCount) + PAD_Y + rows * CELL_H + PAD_BOTTOM + SHADOW;
}

RECT tile_rect(int col, int row, int tabCount) {
    RECT r;
    r.left = PAD_X + col * CELL_W;
    r.top = content_top(tabCount) + PAD_Y + row * CELL_H;
    r.right = r.left + CELL_W;
    r.bottom = r.top + CELL_H;
    return r;
}

int title_button_at(int x, int y, int w) {
    w -= SHADOW;
    if (y < S(6) || y > TITLE_H - S(4)) return BTN_NONE;
    int right = w - BTN_RIGHT;
    int collapseL = right - BTN_W;
    int settingsL = collapseL - BTN_GAP - BTN_W;
    if (x >= collapseL && x <= right) return BTN_COLLAPSE;
    if (x >= settingsL && x < collapseL) return BTN_SETTINGS;
    return BTN_NONE;
}

int tab_at(int x, int y, int w, int tabCount) {
    if (tabCount <= 1 || y < TITLE_H || y >= TITLE_H + TAB_H) return TAB_NONE;
    int bw = w - SHADOW;
    int tw = tab_width(bw, tabCount);
    int n = std::min(tabCount, 6);
    int left = PAD_X;
    for (int i = 0; i < n; ++i) {
        if (x >= left + i * tw && x < left + (i + 1) * tw) return i;
    }
    return TAB_NONE;
}

void draw_frame(HDC hdc, int w, int h, const std::wstring& title,
                int themeIndex, DWORD customColor, bool useCustom,
                int opacity, bool collapsed,
                const std::vector<TabLabel>& tabs,
                const std::vector<Tile>& tiles,
                int hoverIndex, int dragIndex, bool dropActive,
                int tabBtnHover, float pulse, int landTile, float landP,
                int scrollTop, int totalRows, int visibleRows,
                const std::vector<int>& selectedTiles, const RECT* marquee,
                bool animatingCollapse, float arrowP) {
    using namespace Gdiplus;
    const Theme t = theme_for(themeIndex, customColor, useCustom);
    const int bw = w - SHADOW;
    const bool drawCollapsed = collapsed && !animatingCollapse;
    const int bh = (drawCollapsed ? TITLE_H + (tabs.size() > 1 ? TAB_H : 0) : h - SHADOW);
    const int tabCount = (int)tabs.size();
    if (arrowP < 0.0f) arrowP = collapsed ? 1.0f : 0.0f;

    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);

    BYTE a = (BYTE)std::clamp(opacity * 240 / 100, 90, 246);
    BYTE lineA = (BYTE)std::min(255, a + 10);

    // Soft drop shadow
    for (int i = 3; i >= 1; --i) {
        int off = i * S(2);
        SolidBrush sh(Color((BYTE)(12 + i * 5), 0, 0, 0));
        fill_rounded(g, off, off + 1, bw, bh, RADIUS + S(2), sh);
    }

    // Acrylic body
    LinearGradientBrush body(Point(0, 0), Point(0, bh),
        c(t.glassTop, a), c(t.glassBottom, (BYTE)std::min(255, a + 6)));
    fill_rounded(g, 0, 0, bw, bh, RADIUS, body);

    // Top sheen
    {
        GraphicsPath p; build_rounded(p, 0, 0, bw, bh, RADIUS);
        Region clip(&p);
        g.SetClip(&clip);
        LinearGradientBrush sheen(Point(0, 0), Point(0, std::min(bh, S(90))),
            Color(t.dark ? 26 : 70, 255, 255, 255), Color(0, 255, 255, 255));
        g.FillRectangle(&sheen, 0, 0, bw, std::min(bh, S(90)));
        g.ResetClip();
    }

    // Hairline border + inner highlight
    Pen borderPen(dropActive ? c(t.accent, 255) : c(t.border, lineA),
                  dropActive ? 2.0f : 1.0f);
    GraphicsPath outline; build_rounded(outline, 0.5f, 0.5f, bw - 1, bh - 1, RADIUS);
    g.DrawPath(&borderPen, &outline);
    Pen inner(c(t.border, (BYTE)(t.dark ? 40 : 120)), 1.0f);
    GraphicsPath innerPath; build_rounded(innerPath, S(2), S(2), bw - S(4), bh - S(4), RADIUS - S(2));
    g.DrawPath(&inner, &innerPath);

    // Ripple that expands outward for one moment after a landing / snap.
    if (pulse > 0.01f) {
        int grow = (int)(SR(7) * (1.0f - pulse));
        Pen glow(c(t.accent, (BYTE)(205 * pulse)), 1.5f + 2.0f * pulse);
        GraphicsPath gp;
        build_rounded(gp, (REAL)(-grow / 2.0f), (REAL)(-grow / 2.0f),
                      (REAL)(bw + grow), (REAL)(bh + grow), RADIUS + grow / 2);
        g.DrawPath(&glow, &gp);
    }

    Font titleFont(L"Microsoft YaHei UI", 11.0f * g_scale, FontStyleBold, UnitPixel);
    Font subFont(L"Microsoft YaHei UI", 8.5f * g_scale, FontStyleRegular, UnitPixel);
    Font symFont(L"Segoe UI Symbol", 11.5f * g_scale, FontStyleRegular, UnitPixel);
    Font labelFont(L"Microsoft YaHei UI", 9.5f * g_scale, FontStyleRegular, UnitPixel);
    Font tabFont(L"Microsoft YaHei UI", 9.5f * g_scale, FontStyleRegular, UnitPixel);
    SolidBrush textBrush(c(t.text, 255));
    SolidBrush subBrush(c(t.subtext, 235));
    SolidBrush accentBrush(c(t.accent, 255));
    SolidBrush shadowBrush(Color(90, 0, 0, 0));
    StringFormat sf;
    sf.SetAlignment(StringAlignmentNear);
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);

    // Accent marker + title
    SolidBrush marker(c(t.accent, 230));
    fill_rounded(g, PAD_X + 1, TITLE_H / 2 - S(8), S(4), S(16), S(2), marker);
    int titleL = PAD_X + S(13);
    int btnL = bw - BTN_RIGHT - 2 * BTN_W - BTN_GAP;
    RectF titleRect((REAL)titleL, SR(3), (REAL)std::max(S(40), btnL - titleL - S(8)), (REAL)(TITLE_H - S(6)));
    g.DrawString(title.c_str(), (int)title.size(), &titleFont, titleRect, &sf, &textBrush);

    // Title-bar buttons
    sf.SetAlignment(StringAlignmentCenter);
    int right = bw - BTN_RIGHT;
    int gearX = right - 2 * BTN_W - BTN_GAP;
    int collapseX = right - BTN_W;
    SolidBrush btnBg(Color(t.dark ? 26 : 40, 255, 255, 255));
    fill_rounded(g, gearX, S(7), BTN_W, TITLE_H - S(14), S(7), btnBg);
    fill_rounded(g, collapseX, S(7), BTN_W, TITLE_H - S(14), S(7), btnBg);
    g.DrawString(L"⚙", 1, &symFont,
        RectF((REAL)gearX, SR(6), (REAL)BTN_W, (REAL)(TITLE_H - S(12))), &sf, &textBrush);
    {
        Pen chev(c(t.text, 255), std::max(1.4f, 1.65f * g_scale));
        chev.SetStartCap(LineCapRound);
        chev.SetEndCap(LineCapRound);
        chev.SetLineJoin(LineJoinRound);
        GraphicsState st = g.Save();
        g.TranslateTransform((REAL)(collapseX + BTN_W / 2), (REAL)(TITLE_H / 2));
        g.RotateTransform(180.0f * std::clamp(arrowP, 0.0f, 1.0f));
        PointF pts[3] = {
            PointF((REAL)-S(4), (REAL)-S(2)),
            PointF(0.0f, (REAL)S(2)),
            PointF((REAL)S(4), (REAL)-S(2)),
        };
        g.DrawLines(&chev, pts, 3);
        g.Restore(st);
    }

    // Tab strip (only for stacked frames)
    if (tabCount > 1) {
        Pen sep(c(t.border, (BYTE)(t.dark ? 70 : 120)), 1.0f);
        g.DrawLine(&sep, (REAL)PAD_X, (REAL)(TITLE_H - 0.5f), (REAL)(bw - PAD_X), (REAL)(TITLE_H - 0.5f));
        int tw = tab_width(bw, tabCount);
        int n = std::min(tabCount, 6);
        for (int i = 0; i < n; ++i) {
            const TabLabel& tl = tabs[i];
            int x = PAD_X + i * tw;
            int y = TITLE_H + S(4);
            int th = TAB_H - S(8);
            if (tl.active) {
                SolidBrush active(Color(t.dark ? 42 : 34,
                    (BYTE)((t.accent >> 16) & 0xFF), (BYTE)((t.accent >> 8) & 0xFF), (BYTE)(t.accent & 0xFF)));
                fill_rounded(g, x + S(2), y, tw - S(4), th, S(7), active);
                SolidBrush bar(c(t.accent, 245));
                g.FillRectangle(&bar, x + tw / 2 - S(12), y + th - S(3), S(24), S(3));
            }
            std::wstring label = fit_line(g, tabFont, tl.name, (float)(tw - S(14)));
            g.DrawString(label.c_str(), (int)label.size(), &tabFont,
                RectF((REAL)(x + S(2)), (REAL)y, (REAL)(tw - S(4)), (REAL)(th - S(2))), &sf,
                tl.active ? &textBrush : &subBrush);
        }
        (void)tabBtnHover;   // tab strip is purely navigational now
    }

    if (drawCollapsed) return;

    // While collapsing, clip the scrolling content to the shrinking body so the
    // icons disappear smoothly with the bottom edge instead of popping away.
    GraphicsPath animClip;
    if (animatingCollapse) {
        build_rounded(animClip, 0, 0, bw, bh, RADIUS);
        g.SetClip(&animClip);
    }

    // Content separator
    Pen csep(c(t.border, (BYTE)(t.dark ? 60 : 110)), 1.0f);
    g.DrawLine(&csep, (REAL)PAD_X, (REAL)(content_top(tabCount) - 1), (REAL)(bw - PAD_X),
               (REAL)(content_top(tabCount) - 1));

    if (dropActive) {
        SolidBrush overlay(Color(28, (BYTE)((t.accent >> 16) & 0xFF),
            (BYTE)((t.accent >> 8) & 0xFF), (BYTE)(t.accent & 0xFF)));
        g.FillRectangle(&overlay, S(3), content_top(tabCount), bw - S(6),
                        bh - content_top(tabCount) - S(3));
    }

    const float maxW = (float)(CELL_W - S(10));
    for (size_t i = 0; i < tiles.size(); ++i) {
        const Tile& tile = tiles[i];
        RECT r = tile_rect(tile.col, tile.row, tabCount);
        if (tile.offsetX != 0.0f || tile.offsetY != 0.0f) {
            int ox = (int)std::lround(tile.offsetX);
            int oy = (int)std::lround(tile.offsetY);
            OffsetRect(&r, ox, oy);
        }
        if (!animatingCollapse && r.bottom > bh) continue;
        bool hovered = ((int)i == hoverIndex);
        bool dragged = ((int)i == dragIndex);
        bool selected = std::find(selectedTiles.begin(), selectedTiles.end(), (int)i) != selectedTiles.end();
        bool landing = ((int)i == landTile && landP < 0.999f);
        float lp = landing ? landP : 1.0f;
        if (landing) {
            int grow = (int)(SR(20) * (1.0f - lp));
            SolidBrush glow(Color((BYTE)(95 * (1.0f - lp)),
                (BYTE)((t.accent >> 16) & 0xFF), (BYTE)((t.accent >> 8) & 0xFF),
                (BYTE)(t.accent & 0xFF)));
            fill_rounded(g, r.left + S(3) - grow / 2, r.top + S(2) - grow / 2,
                         CELL_W - S(6) + grow, CELL_H - S(6) + grow, S(10) + grow / 2, glow);
        }

        if (hovered || dragged) {
            SolidBrush hl(dragged
                ? Color(46, (BYTE)((t.accent >> 16) & 0xFF), (BYTE)((t.accent >> 8) & 0xFF), (BYTE)(t.accent & 0xFF))
                : Color(t.dark ? 22 : 40, 255, 255, 255));
            fill_rounded(g, r.left + S(3), r.top + S(2), CELL_W - S(6), CELL_H - S(6), S(10), hl);
            Pen edge(dragged ? c(t.accent, 200) : c(t.border, t.dark ? 60 : 130),
                     dragged ? 1.4f : 1.0f);
            GraphicsPath hp; build_rounded(hp, r.left + S(3), r.top + S(2), CELL_W - S(6), CELL_H - S(6), S(10));
            g.DrawPath(&edge, &hp);
        }

        // Explorer-style selected state: tinted tile with an accent tick.
        if (selected) {
            SolidBrush sel(Color(66, (BYTE)((t.accent >> 16) & 0xFF),
                                 (BYTE)((t.accent >> 8) & 0xFF), (BYTE)(t.accent & 0xFF)));
            fill_rounded(g, r.left + S(3), r.top + S(2), CELL_W - S(6), CELL_H - S(6), S(10), sel);
            Pen selEdge(c(t.accent, 225), 1.6f);
            GraphicsPath sp; build_rounded(sp, r.left + S(3), r.top + S(2), CELL_W - S(6), CELL_H - S(6), S(10));
            g.DrawPath(&selEdge, &sp);
            int bs = std::max(S(15), S(17));
            int bx = r.right - S(5) - bs;
            int by = r.top + S(5);
            SolidBrush badge(c(t.accent, 255));
            g.FillEllipse(&badge, (REAL)bx, (REAL)by, (REAL)bs, (REAL)bs);
            Pen tick(Color(255, 255, 255, 255), std::max(1.4f, SR(1.6f)));
            REAL x0 = (REAL)bx + bs * 0.27f, y0 = (REAL)by + bs * 0.54f;
            REAL x1 = (REAL)bx + bs * 0.43f, y1 = (REAL)by + bs * 0.70f;
            REAL x2 = (REAL)bx + bs * 0.75f, y2 = (REAL)by + bs * 0.34f;
            g.DrawLine(&tick, x0, y0, x1, y1);
            g.DrawLine(&tick, x1, y1, x2, y2);
        }

        if (tile.icon) {
            Bitmap* bmp = Bitmap::FromHICON(tile.icon);
            if (bmp) {
                int isz = (int)(icon_size() * (0.62f + 0.38f * lp));
                int ix = r.left + (CELL_W - isz) / 2;
                int iy = r.top + S(12) + (S(48) - isz) / 2;
                if (landing) {
                    ImageAttributes ia;
                    ColorMatrix cm{};
                    cm.m[0][0] = cm.m[1][1] = cm.m[2][2] = cm.m[4][4] = 1.0f;
                    cm.m[3][3] = lp;
                    ia.SetColorMatrix(&cm);
                    g.DrawImage(bmp, Rect(ix, iy, isz, isz), 0, 0,
                                (INT)bmp->GetWidth(), (INT)bmp->GetHeight(), UnitPixel, &ia);
                } else {
                    g.DrawImage(bmp, Rect(ix, iy, isz, isz));
                }
                delete bmp;
            }
        }

        std::wstring l1, l2;
        wrap_two_lines(g, labelFont, tile.label, maxW, l1, l2);
        RectF line1((REAL)(r.left + S(5)), (REAL)(r.top + S(62)), maxW, SR(17));
        RectF line2((REAL)(r.left + S(5)), (REAL)(r.top + S(78)), maxW, SR(17));
        sf.SetAlignment(StringAlignmentCenter);
        SolidBrush landBrush(fade(c(t.text, 255), lp));
        Brush* useBrush = landing ? (Brush*)&landBrush : (Brush*)&textBrush;
        if (!l1.empty()) {
            if (t.dark)
                g.DrawString(l1.c_str(), (int)l1.size(), &labelFont,
                    RectF(line1.X + 0.6f, line1.Y + 0.8f, line1.Width, line1.Height), &sf, &shadowBrush);
            g.DrawString(l1.c_str(), (int)l1.size(), &labelFont, line1, &sf, useBrush);
        }
        if (!l2.empty()) {
            if (t.dark)
                g.DrawString(l2.c_str(), (int)l2.size(), &labelFont,
                    RectF(line2.X + 0.6f, line2.Y + 0.8f, line2.Width, line2.Height), &sf, &shadowBrush);
            g.DrawString(l2.c_str(), (int)l2.size(), &labelFont, line2, &sf, useBrush);
        }
    }

    // Rubber-band selection (drag on empty space).
    if (marquee) {
        int left = std::min(marquee->left, marquee->right);
        int right = std::max(marquee->left, marquee->right);
        int top = std::min(marquee->top, marquee->bottom);
        int bottom = std::max(marquee->top, marquee->bottom);
        top = std::max(top, content_top(tabCount));
        bottom = std::min(bottom, bh);
        left = std::max(left, 0);
        right = std::min(right, bw);
        if (right > left && bottom > top) {
            GraphicsPath bodyClip; build_rounded(bodyClip, 0, 0, bw, bh, RADIUS);
            g.SetClip(&bodyClip);
            g.SetClip(RectF(0.0f, (REAL)content_top(tabCount), (REAL)bw,
                            (REAL)(bh - content_top(tabCount))), CombineModeIntersect);
            SolidBrush fill(Color(48, (BYTE)((t.accent >> 16) & 0xFF),
                                  (BYTE)((t.accent >> 8) & 0xFF), (BYTE)(t.accent & 0xFF)));
            g.FillRectangle(&fill, left, top, right - left, bottom - top);
            Pen border(c(t.accent, 235), 1.2f);
            g.DrawRectangle(&border, left, top, right - left, bottom - top);
            g.ResetClip();
        }
    }

    // Scroll indicator: more icon rows exist than fit; the wheel moves through them.
    if (!collapsed && !animatingCollapse && totalRows > visibleRows && visibleRows > 0) {
        int trackTop = content_top(tabCount) + PAD_Y + S(2);
        int trackH = bh - trackTop - PAD_BOTTOM - S(2);
        if (trackH > S(20)) {
            int barW = std::max(3, S(4));
            int barX = bw - PAD_X + S(3);
            SolidBrush track(Color(t.dark ? 32 : 46, 255, 255, 255));
            fill_rounded(g, barX, trackTop, barW, trackH, barW / 2, track);
            int thumbH = std::max(S(24), trackH * visibleRows / totalRows);
            int denom = std::max(1, totalRows - visibleRows);
            int thumbY = trackTop + (int)((trackH - thumbH) * (long long)scrollTop / denom);
            SolidBrush thumb(Color(t.dark ? 120 : 145,
                (BYTE)((t.accent >> 16) & 0xFF), (BYTE)((t.accent >> 8) & 0xFF),
                (BYTE)(t.accent & 0xFF)));
            fill_rounded(g, barX - S(1), thumbY, barW + S(2), thumbH,
                         (barW + S(2)) / 2, thumb);
        }
    }

    // Resize grip: a soft corner pad with three diagonal lines, easy to grab.
    if (!animatingCollapse) {
        int gs = std::max(S(14), S(16));
        SolidBrush pad(Color(t.dark ? 42 : 58, 255, 255, 255));
        fill_rounded(g, bw - gs - S(3), bh - gs - S(3), gs, gs, S(5), pad);
        Pen grip(c(t.subtext, 195), 1.2f);
        for (int i = 0; i < 3; ++i)
            g.DrawLine(&grip, (REAL)(bw - S(14)), (REAL)(bh - S(6) - i * S(4)),
                       (REAL)(bw - S(6) - i * S(4)), (REAL)(bh - S(14)));
    }
    if (animatingCollapse) g.ResetClip();
}

void draw_ghost(HDC hdc, int w, int h, HICON icon, const std::wstring& label,
               float scale, float alpha) {
    using namespace Gdiplus;
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    if (alpha < 0.0f) alpha = 0.0f; if (alpha > 1.0f) alpha = 1.0f;
    if (scale < 0.5f) scale = 0.5f; if (scale > 1.2f) scale = 1.2f;
    g.TranslateTransform((REAL)w / 2, (REAL)h / 2);
    g.ScaleTransform(scale, scale);
    g.TranslateTransform((REAL)-w / 2, (REAL)-h / 2);
    SolidBrush bg(fade(Color(205, 28, 32, 40), alpha));
    fill_rounded(g, 1, 1, w - 4, h - 4, 12, bg);
    Pen bd(fade(Color(220, 255, 255, 255), alpha), 1.0f);
    GraphicsPath p; build_rounded(p, 1, 1, w - 4, h - 4, 12);
    g.DrawPath(&bd, &p);
    if (icon) {
        Bitmap* bmp = Bitmap::FromHICON(icon);
        if (bmp) {
            ImageAttributes ia;
            ColorMatrix cm{};
            cm.m[0][0] = cm.m[1][1] = cm.m[2][2] = cm.m[4][4] = 1.0f;
            cm.m[3][3] = alpha;
            ia.SetColorMatrix(&cm);
            g.DrawImage(bmp, Rect(w / 2 - 20, 8, 40, 40), 0, 0,
                        (INT)bmp->GetWidth(), (INT)bmp->GetHeight(), UnitPixel, &ia);
            delete bmp;
        }
    }
    Font f(L"Microsoft YaHei UI", 9.0f, FontStyleRegular, UnitPixel);
    SolidBrush tb(fade(Color(255, 245, 248, 255), alpha));
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    std::wstring s = label;
    while (!s.empty() && text_width(g, f, s) > (float)(w - 16)) s.pop_back();
    if (!label.empty() && s.size() < label.size()) s += L"…";
    g.DrawString(s.c_str(), (int)s.size(), &f, RectF(4, (REAL)(h - 26), (REAL)(w - 10), 20), &sf, &tb);
}

void draw_snap_guide(HDC hdc, int w, int h, bool vertical, float alpha) {
    using namespace Gdiplus;
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    if (alpha < 0.0f) alpha = 0.0f; if (alpha > 1.0f) alpha = 1.0f;
    const BYTE a = (BYTE)(225 * alpha);
    const REAL cx = (REAL)w / 2, cy = (REAL)h / 2;
    for (int i = 3; i >= 1; --i) {
        Pen halo(Color((BYTE)(a * (0.16f + (4 - i) * 0.06f)), 96, 170, 255),
                 (REAL)(2 + i * 4));
        if (vertical) g.DrawLine(&halo, cx, (REAL)0, cx, (REAL)h);
        else g.DrawLine(&halo, (REAL)0, cy, (REAL)w, cy);
    }
    Pen core(Color(a, 255, 255, 255), 1.4f);
    if (vertical) g.DrawLine(&core, cx, (REAL)0, cx, (REAL)h);
    else g.DrawLine(&core, (REAL)0, cy, (REAL)w, cy);
    SolidBrush dot(Color(a, 255, 255, 255));
    if (vertical) {
        g.FillEllipse(&dot, RectF(cx - 3, 0, 6, 6));
        g.FillEllipse(&dot, RectF(cx - 3, (REAL)h - 6, 6, 6));
    } else {
        g.FillEllipse(&dot, RectF(0, cy - 3, 6, 6));
        g.FillEllipse(&dot, RectF((REAL)w - 6, cy - 3, 6, 6));
    }
}

void paint_layered(HWND hwnd, int w, int h, const std::function<void(HDC)>& draw) {
    if (w <= 0 || h <= 0) return;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) { DeleteDC(mem); ReleaseDC(nullptr, screen); return; }
    HBITMAP old = (HBITMAP)SelectObject(mem, bmp);
    std::memset(bits, 0, (size_t)w * h * 4);
    draw(mem);
    SIZE sz{ w, h };
    POINT src{ 0, 0 };
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(hwnd, nullptr, nullptr, &sz, mem, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

} // namespace ui

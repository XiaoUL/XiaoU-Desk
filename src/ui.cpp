#include "ui.hpp"
#include <algorithm>
#include <cstring>
#include <cmath>

namespace ui {
namespace {
using namespace Gdiplus;

constexpr int TAB_W = 90;
constexpr int TAB_ASSIGN_W = 74;
constexpr int TAB_DETACH_W = 56;
constexpr int TAB_BTN_GAP = 4;
constexpr int BTN_W = 28;
constexpr int BTN_GAP = 4;
constexpr int BTN_RIGHT = 12;

int g_icon_size = 48;
DWORD g_custom_color = 0x5B8DEF;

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
    int available = bw - PAD_X * 2 - TAB_ASSIGN_W - TAB_DETACH_W - TAB_BTN_GAP;
    int n = std::min(tabCount, 4);
    if (n < 1) n = 1;
    return std::max(48, available / n);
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

int icon_size() { return g_icon_size; }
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
    if (y < 6 || y > TITLE_H - 4) return BTN_NONE;
    int right = w - BTN_RIGHT;
    int collapseL = right - BTN_W;
    int settingsL = collapseL - BTN_GAP - BTN_W;
    int addL = settingsL - BTN_GAP - BTN_W;
    if (x >= collapseL && x <= right) return BTN_COLLAPSE;
    if (x >= settingsL && x < collapseL) return BTN_SETTINGS;
    if (x >= addL && x < settingsL) return BTN_ADD;
    return BTN_NONE;
}

int tab_at(int x, int y, int w, int tabCount) {
    if (tabCount <= 1 || y < TITLE_H || y >= TITLE_H + TAB_H) return TAB_NONE;
    int bw = w - SHADOW;
    int tw = tab_width(bw, tabCount);
    int n = std::min(tabCount, 4);
    int left = PAD_X;
    for (int i = 0; i < n; ++i) {
        if (x >= left + i * tw && x < left + (i + 1) * tw) return i;
    }
    int assignL = bw - PAD_X - TAB_ASSIGN_W;
    if (x >= assignL && x <= bw - PAD_X) return TAB_ASSIGN;
    int detachL = assignL - TAB_BTN_GAP - TAB_DETACH_W;
    if (x >= detachL && x < detachL + TAB_DETACH_W) return TAB_DETACH;
    return TAB_NONE;
}

void draw_frame(HDC hdc, int w, int h, const std::wstring& title,
                int themeIndex, DWORD customColor, bool useCustom,
                int opacity, bool collapsed,
                const std::vector<TabLabel>& tabs,
                const std::vector<Tile>& tiles,
                int hoverIndex, int dragIndex, bool dropActive,
                int tabBtnHover, float pulse, int landTile, float landP) {
    using namespace Gdiplus;
    const Theme t = theme_for(themeIndex, customColor, useCustom);
    const int bw = w - SHADOW;
    const int bh = (collapsed ? TITLE_H + (tabs.size() > 1 ? TAB_H : 0) : h - SHADOW);
    const int tabCount = (int)tabs.size();

    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);

    BYTE a = (BYTE)std::clamp(opacity * 240 / 100, 90, 246);
    BYTE lineA = (BYTE)std::min(255, a + 10);

    // Soft drop shadow
    for (int i = 3; i >= 1; --i) {
        int off = i * 2;
        SolidBrush sh(Color((BYTE)(12 + i * 5), 0, 0, 0));
        fill_rounded(g, off, off + 1, bw, bh, RADIUS + 2, sh);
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
        LinearGradientBrush sheen(Point(0, 0), Point(0, std::min(bh, 90)),
            Color(t.dark ? 26 : 70, 255, 255, 255), Color(0, 255, 255, 255));
        g.FillRectangle(&sheen, 0, 0, bw, std::min(bh, 90));
        g.ResetClip();
    }

    // Hairline border + inner highlight
    Pen borderPen(dropActive ? c(t.accent, 255) : c(t.border, lineA),
                  dropActive ? 2.0f : 1.0f);
    GraphicsPath outline; build_rounded(outline, 0.5f, 0.5f, bw - 1, bh - 1, RADIUS);
    g.DrawPath(&borderPen, &outline);
    Pen inner(c(t.border, (BYTE)(t.dark ? 40 : 120)), 1.0f);
    GraphicsPath innerPath; build_rounded(innerPath, 2, 2, bw - 4, bh - 4, RADIUS - 2);
    g.DrawPath(&inner, &innerPath);

    // Ripple that expands outward for one moment after a landing / snap.
    if (pulse > 0.01f) {
        int grow = (int)(7.0f * (1.0f - pulse));
        Pen glow(c(t.accent, (BYTE)(205 * pulse)), 1.5f + 2.0f * pulse);
        GraphicsPath gp;
        build_rounded(gp, (REAL)(-grow / 2.0f), (REAL)(-grow / 2.0f),
                      (REAL)(bw + grow), (REAL)(bh + grow), RADIUS + grow / 2);
        g.DrawPath(&glow, &gp);
    }

    Font titleFont(L"Microsoft YaHei UI", 11.0f, FontStyleBold, UnitPixel);
    Font subFont(L"Microsoft YaHei UI", 8.5f, FontStyleRegular, UnitPixel);
    Font symFont(L"Segoe UI Symbol", 11.5f, FontStyleRegular, UnitPixel);
    Font labelFont(L"Microsoft YaHei UI", 9.5f, FontStyleRegular, UnitPixel);
    Font tabFont(L"Microsoft YaHei UI", 9.5f, FontStyleRegular, UnitPixel);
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
    fill_rounded(g, PAD_X + 1, TITLE_H / 2 - 8, 4, 16, 2, marker);
    int titleL = PAD_X + 13;
    int btnL = bw - BTN_RIGHT - 3 * BTN_W - 2 * BTN_GAP;
    RectF titleRect((REAL)titleL, 3.0f, (REAL)std::max(40, btnL - titleL - 8), (REAL)(TITLE_H - 6));
    g.DrawString(title.c_str(), (int)title.size(), &titleFont, titleRect, &sf, &textBrush);

    // Title-bar buttons
    sf.SetAlignment(StringAlignmentCenter);
    int right = bw - BTN_RIGHT;
    struct Btn { int x; const wchar_t* s; };
    Btn btns[3] = {
        { right - 3 * BTN_W - 2 * BTN_GAP, L"＋" },
        { right - 2 * BTN_W - BTN_GAP,     L"⚙" },
        { right - BTN_W,                   collapsed ? L"▾" : L"▴" },
    };
    for (const Btn& b : btns) {
        SolidBrush bb(Color(t.dark ? 26 : 40, 255, 255, 255));
        fill_rounded(g, b.x, 7, BTN_W, TITLE_H - 14, 7, bb);
        g.DrawString(b.s, 1, &symFont, RectF((REAL)b.x, 6.0f, (REAL)BTN_W, (REAL)(TITLE_H - 12)),
                     &sf, &textBrush);
    }

    // Tab strip (only for stacked frames)
    if (tabCount > 1) {
        Pen sep(c(t.border, (BYTE)(t.dark ? 70 : 120)), 1.0f);
        g.DrawLine(&sep, (REAL)PAD_X, (REAL)(TITLE_H - 0.5f), (REAL)(bw - PAD_X), (REAL)(TITLE_H - 0.5f));
        int tw = tab_width(bw, tabCount);
        int n = std::min(tabCount, 4);
        for (int i = 0; i < n; ++i) {
            const TabLabel& tl = tabs[i];
            int x = PAD_X + i * tw;
            int y = TITLE_H + 4;
            int th = TAB_H - 8;
            if (tl.active) {
                SolidBrush active(Color(t.dark ? 42 : 34,
                    (BYTE)((t.accent >> 16) & 0xFF), (BYTE)((t.accent >> 8) & 0xFF), (BYTE)(t.accent & 0xFF)));
                fill_rounded(g, x + 2, y, tw - 4, th, 7, active);
                SolidBrush bar(c(t.accent, 245));
                g.FillRectangle(&bar, x + tw / 2 - 12, y + th - 3, 24, 3);
            }
            std::wstring label = fit_line(g, tabFont, tl.name, (float)(tw - 14));
            g.DrawString(label.c_str(), (int)label.size(), &tabFont,
                RectF((REAL)(x + 2), (REAL)y, (REAL)(tw - 4), (REAL)(th - 2)), &sf,
                tl.active ? &textBrush : &subBrush);
        }
        int ax = bw - PAD_X - TAB_ASSIGN_W;
        int dx = ax - TAB_BTN_GAP - TAB_DETACH_W;
        SolidBrush db(tabBtnHover == 1 ? Color(60, 255, 255, 255)
                                      : Color(t.dark ? 22 : 30, 255, 255, 255));
        fill_rounded(g, dx, TITLE_H + 4, TAB_DETACH_W, TAB_H - 8, 7, db);
        g.DrawString(L"拆出", 2, &tabFont,
            RectF((REAL)dx, (REAL)(TITLE_H + 4), (REAL)TAB_DETACH_W, (REAL)(TAB_H - 10)),
            &sf, &subBrush);
        SolidBrush ab(tabBtnHover == 2 ? Color(60, 255, 255, 255)
                                      : Color(t.dark ? 22 : 30, 255, 255, 255));
        fill_rounded(g, ax, TITLE_H + 4, TAB_ASSIGN_W, TAB_H - 8, 7, ab);
        g.DrawString(L"分配 ▾", 4, &tabFont,
            RectF((REAL)ax, (REAL)(TITLE_H + 4), (REAL)TAB_ASSIGN_W, (REAL)(TAB_H - 10)),
            &sf, &subBrush);
    }

    if (collapsed) return;

    // Content separator
    Pen csep(c(t.border, (BYTE)(t.dark ? 60 : 110)), 1.0f);
    g.DrawLine(&csep, (REAL)PAD_X, (REAL)(content_top(tabCount) - 1), (REAL)(bw - PAD_X),
               (REAL)(content_top(tabCount) - 1));

    if (dropActive) {
        SolidBrush overlay(Color(28, (BYTE)((t.accent >> 16) & 0xFF),
            (BYTE)((t.accent >> 8) & 0xFF), (BYTE)(t.accent & 0xFF)));
        g.FillRectangle(&overlay, 3, content_top(tabCount), bw - 6,
                        bh - content_top(tabCount) - 3);
    }

    const float maxW = (float)(CELL_W - 10);
    for (size_t i = 0; i < tiles.size(); ++i) {
        const Tile& tile = tiles[i];
        RECT r = tile_rect(tile.col, tile.row, tabCount);
        if (r.bottom > bh) continue;
        bool hovered = ((int)i == hoverIndex);
        bool dragged = ((int)i == dragIndex);
        bool landing = ((int)i == landTile && landP < 0.999f);
        float lp = landing ? landP : 1.0f;
        if (landing) {
            int grow = (int)(20.0f * (1.0f - lp));
            SolidBrush glow(Color((BYTE)(95 * (1.0f - lp)),
                (BYTE)((t.accent >> 16) & 0xFF), (BYTE)((t.accent >> 8) & 0xFF),
                (BYTE)(t.accent & 0xFF)));
            fill_rounded(g, r.left + 3 - grow / 2, r.top + 2 - grow / 2,
                         CELL_W - 6 + grow, CELL_H - 6 + grow, 10 + grow / 2, glow);
        }

        if (hovered || dragged) {
            SolidBrush hl(dragged
                ? Color(46, (BYTE)((t.accent >> 16) & 0xFF), (BYTE)((t.accent >> 8) & 0xFF), (BYTE)(t.accent & 0xFF))
                : Color(t.dark ? 22 : 40, 255, 255, 255));
            fill_rounded(g, r.left + 3, r.top + 2, CELL_W - 6, CELL_H - 6, 10, hl);
            Pen edge(dragged ? c(t.accent, 200) : c(t.border, t.dark ? 60 : 130),
                     dragged ? 1.4f : 1.0f);
            GraphicsPath hp; build_rounded(hp, r.left + 3, r.top + 2, CELL_W - 6, CELL_H - 6, 10);
            g.DrawPath(&edge, &hp);
        }

        if (tile.icon) {
            Bitmap* bmp = Bitmap::FromHICON(tile.icon);
            if (bmp) {
                int isz = (int)(icon_size() * (0.62f + 0.38f * lp));
                int ix = r.left + (CELL_W - isz) / 2;
                int iy = r.top + 12 + (48 - isz) / 2;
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
        RectF line1((REAL)(r.left + 5), (REAL)(r.top + 62), maxW, 17.0f);
        RectF line2((REAL)(r.left + 5), (REAL)(r.top + 78), maxW, 17.0f);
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

    // Resize grip
    Pen grip(c(t.subtext, 150), 1.0f);
    for (int i = 0; i < 3; ++i)
        g.DrawLine(&grip, (REAL)(bw - 13), (REAL)(bh - 6 - i * 4),
                   (REAL)(bw - 6 - i * 4), (REAL)(bh - 13));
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

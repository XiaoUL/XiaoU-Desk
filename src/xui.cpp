#include "xui.hpp"
#include <gdiplus.h>
#include <string>

namespace xui {
namespace {

using namespace Gdiplus;

// Shared palette with the settings center / installer.
const DWORD ACCENT = 0x4C8BF6;
const DWORD TEXT   = 0x1E293B;
const DWORD BORDER = 0xD6E0F0;
const DWORD HOVER  = 0xAEC4EC;
const DWORD SUB    = 0x6B7A90;

HINSTANCE gInst = nullptr;
const wchar_t* CHECK_CLASS = L"XiaoUCheck";
const wchar_t* PROP_OLD   = L"XiaoUOldProc";
const wchar_t* PROP_HOVER = L"XiaoUHover";

Color col(DWORD rgb, BYTE a = 255) {
    return Color(a, (BYTE)((rgb >> 16) & 0xFF), (BYTE)((rgb >> 8) & 0xFF),
                 (BYTE)(rgb & 0xFF));
}

void rounded(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r) {
    if (w <= 0 || h <= 0) return;
    r = r * 2 > w ? w / 2 : (r * 2 > h ? h / 2 : r);
    p.AddArc(x, y, 2*r, 2*r, 180, 90);
    p.AddArc(x+w-2*r, y, 2*r, 2*r, 270, 90);
    p.AddArc(x+w-2*r, y+h-2*r, 2*r, 2*r, 0, 90);
    p.AddArc(x, y+h-2*r, 2*r, 2*r, 90, 90);
    p.CloseFigure();
}

struct State {
    std::wstring text;
    bool on = false, hover = false, down = false, focus = false;
    HFONT font = nullptr;
};

State* st(HWND h) { return (State*)GetWindowLongPtrW(h, GWLP_USERDATA); }

void notify(HWND h) {
    HWND p = GetParent(h);
    if (p) SendMessageW(p, WM_COMMAND,
                         MAKEWPARAM((WORD)GetDlgCtrlID(h), BN_CLICKED), (LPARAM)h);
}

// ---- self-drawn checkbox -------------------------------------------------
void paint_check(HWND h) {
    State* s = st(h);
    if (!s) return;
    PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
    RECT rc; GetClientRect(h, &rc);
    int w = rc.right, hh = rc.bottom;

    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bm = CreateCompatibleBitmap(dc, w, hh);
    HGDIOBJ old = SelectObject(mem, bm);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        SolidBrush bg(col(0xFFFFFF));
        g.FillRectangle(&bg, 0, 0, w, hh);

        // soft hover pill behind the whole row
        if (s->hover) {
            GraphicsPath hp; rounded(hp, -2.0f, 1.0f, 24.0f, (REAL)hh - 2.0f, 7.0f);
            SolidBrush hb(col(0xF0F6FF));
            g.FillPath(&hb, &hp);
        }

        REAL by = (REAL)(hh - 18) / 2.0f;
        if (s->focus) {
            Pen fr(col(ACCENT, 55), 2.0f);
            GraphicsPath frp; rounded(frp, -2.0f, by - 2.0f, 22.0f, 22.0f, 8.0f);
            g.DrawPath(&fr, &frp);
        }
        GraphicsPath box; rounded(box, 1.0f, by, 18.0f, 18.0f, 6.0f);
        DWORD fill = s->on ? ACCENT : (s->hover ? 0xEDF3FF : 0xFFFFFF);
        DWORD edge = s->on ? ACCENT : (s->focus ? ACCENT : (s->hover ? HOVER : 0xC3D0E8));
        SolidBrush fb(col(fill)); g.FillPath(&fb, &box);
        Pen pen(col(edge), s->on || s->focus ? 1.6f : 1.2f);
        g.DrawPath(&pen, &box);

        if (s->on) {
            Pen tick(col(0xFFFFFF), 2.0f);
            tick.SetStartCap(LineCapRound); tick.SetEndCap(LineCapRound);
            g.DrawLine(&tick, 4.6f, by + 9.0f, 8.2f, by + 12.6f);
            g.DrawLine(&tick, 8.2f, by + 12.6f, 14.8f, by + 5.6f);
        }
        Font f(L"Microsoft YaHei UI", 11.5f, FontStyleRegular, UnitPixel);
        SolidBrush tb(col(TEXT));
        g.DrawString(s->text.c_str(), -1, &f, PointF(27.0f, (REAL)(hh - 18) / 2.0f - 1.0f), &tb);
    }
    BitBlt(dc, 0, 0, w, hh, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old); DeleteObject(bm); DeleteDC(mem);
    // Windows sometimes paints a thin square L-edge around custom child
    // controls; cover it with the card's white so only our rounded box shows.
    HDC wdc = GetWindowDC(h);
    {
        Graphics eg(wdc);
        Pen ep(col(0xFFFFFF), 2.0f);
        eg.DrawRectangle(&ep, 0.0f, 0.0f, (REAL)w - 1.0f, (REAL)hh - 1.0f);
    }
    ReleaseDC(h, wdc);
    EndPaint(h, &ps);
}

LRESULT CALLBACK CheckProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    State* s = st(h);
    switch (m) {
    case WM_PAINT: paint_check(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCPAINT: return 0;   // no system frame on our custom control
    case WM_MOUSEMOVE:
        if (s && !s->hover) { s->hover = true; InvalidateRect(h, nullptr, FALSE);
            TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0}; TrackMouseEvent(&t); }
        return 0;
    case WM_MOUSELEAVE:
        if (s) { s->hover = false; s->down = false; InvalidateRect(h, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONDOWN:
        if (s) { s->down = true; SetFocus(h); InvalidateRect(h, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONUP:
        if (s && s->down) {
            s->down = false; s->on = !s->on;
            InvalidateRect(h, nullptr, FALSE); notify(h);
        }
        return 0;
    case WM_SETFOCUS: case WM_KILLFOCUS:
        if (s) { s->focus = (m == WM_SETFOCUS); InvalidateRect(h, nullptr, FALSE); }
        return 0;
    case WM_KEYDOWN:
        if (s && wp == VK_SPACE) { s->on = !s->on; InvalidateRect(h, nullptr, FALSE); notify(h); }
        return 0;
    case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS | DLGC_BUTTON;
    case WM_SETFONT:
        if (s) s->font = (HFONT)wp;
        return 0;
    case WM_GETFONT: return s ? (LRESULT)s->font : 0;
    case WM_ENABLE: InvalidateRect(h, nullptr, FALSE); break;
    case WM_NCDESTROY: delete s; SetWindowLongPtrW(h, GWLP_USERDATA, 0); break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// ---- rounded border / combobox arrow for native EDIT / COMBOBOX / LISTBOX --
bool is_combo(HWND h) {
    wchar_t c[64]{}; GetClassNameW(h, c, 64);
    return wcscmp(c, L"ComboBox") == 0 || wcscmp(c, L"COMBOBOX") == 0;
}

void paint_frame(HWND h) {
    HDC dc = GetWindowDC(h);
    if (!dc) return;
    RECT rc; GetWindowRect(h, &rc);
    int w = rc.right - rc.left, hh = rc.bottom - rc.top;
    bool focus = GetFocus() == h;
    bool hover = GetPropW(h, PROP_HOVER) != nullptr;
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        // The classic EDIT/COMBOBOX border is a rectangle. Erase the four
        // square corners with the card's white so only our rounded outline
        // remains (SetWindowRgn alone cannot hide those pixels).
        Region outer(Rect(0, 0, w, hh));
        GraphicsPath ip; rounded(ip, 0.0f, 0.0f, (REAL)w, (REAL)hh, 8.0f);
        Region innerR(&ip);
        outer.Exclude(&innerR);
        SolidBrush card(col(0xFFFFFF));
        g.FillRegion(&card, &outer);
        if (focus) {
            Pen halo(col(ACCENT, 42), 3.0f);
            GraphicsPath hp; rounded(hp, -1.0f, -1.0f, (REAL)w + 2.0f, (REAL)hh + 2.0f, 10.0f);
            g.DrawPath(&halo, &hp);
        }
        // Cover the square border the system/theme draws on EDIT & COMBOBOX,
        // then draw our own soft rounded one on top of it.
        GraphicsPath cv; rounded(cv, 1.2f, 1.2f, (REAL)w - 2.4f, (REAL)hh - 2.4f, 7.0f);
        Pen cover(col(0xFFFFFF), 3.2f);
        g.DrawPath(&cover, &cv);
        GraphicsPath p; rounded(p, 1.0f, 1.0f, (REAL)w - 2.0f, (REAL)hh - 2.0f, 7.5f);
        Pen pen(col(focus ? ACCENT : (hover ? HOVER : 0xC7D6EF)), focus ? 1.8f : 1.4f);
        g.DrawPath(&pen, &p);

        if (is_combo(h) && w > 60) {
            // custom arrow plate replacing the flat system chevron
            REAL aw = 26.0f, ah = (REAL)hh - 6.0f, ax = (REAL)w - aw - 3.0f, ay = 3.0f;
            GraphicsPath ap; rounded(ap, ax, ay, aw, ah, 6.0f);
            SolidBrush ab(col(hover ? 0xE4EEFF : 0xEEF3FC));
            g.FillPath(&ab, &ap);
            Pen ae(col(0xDCE6F7), 1.0f); g.DrawPath(&ae, &ap);
            REAL cx = ax + aw / 2.0f, cy = (REAL)hh / 2.0f;
            Pen cp(col(focus ? ACCENT : SUB), 1.7f);
            cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound);
            g.DrawLine(&cp, cx - 4.0f, cy - 2.2f, cx, cy + 1.8f);
            g.DrawLine(&cp, cx, cy + 1.8f, cx + 4.0f, cy - 2.2f);
            Pen sep(col(0xE3EAF6), 1.0f);
            g.DrawLine(&sep, ax - 2.0f, 5.0f, ax - 2.0f, (REAL)hh - 5.0f);
        }
    }
    ReleaseDC(h, dc);
}

LRESULT CALLBACK FrameProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    WNDPROC old = (WNDPROC)GetPropW(h, PROP_OLD);
    LRESULT r = old ? CallWindowProcW(old, h, m, wp, lp)
                    : DefWindowProcW(h, m, wp, lp);
    switch (m) {
    case WM_PAINT:
    case WM_NCPAINT:
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        paint_frame(h);
        break;
    case WM_MOUSEMOVE:
        if (!GetPropW(h, PROP_HOVER)) {
            SetPropW(h, PROP_HOVER, (HANDLE)1);
            TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            // Let the control's own WM_PAINT repaint the rounded frame. Drawing
            // straight into GetWindowDC here fights with the dialog's buffered
            // paint and makes the outline flicker while the cursor moves.
            InvalidateRect(h, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        RemovePropW(h, PROP_HOVER);
        InvalidateRect(h, nullptr, FALSE);
        break;
    case WM_NCDESTROY:
        RemovePropW(h, PROP_HOVER);
        RemovePropW(h, PROP_OLD);
        break;
    }
    return r;
}

} // namespace

void init(HINSTANCE inst) {
    if (gInst) return;
    gInst = inst;
    WNDCLASSEXW wc{}; wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = CheckProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = CHECK_CLASS;
    wc.cbWndExtra = sizeof(void*);
    RegisterClassExW(&wc);
}

HWND checkbox(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h) {
    init(gInst);
    HWND c = CreateWindowExW(0, CHECK_CLASS, text,
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, gInst, nullptr);
    if (c) {
        State* s = new State;
        s->text = text ? text : L"";
        SetWindowLongPtrW(c, GWLP_USERDATA, (LONG_PTR)s);
        HFONT f = (HFONT)SendMessageW(parent, WM_GETFONT, 0, 0);
        if (!f) f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        s->font = f;
    }
    return c;
}

bool checked(HWND c) { State* s = st(c); return s && s->on; }
void set_check(HWND c, bool on) {
    State* s = st(c);
    if (s) { s->on = on; InvalidateRect(c, nullptr, FALSE); }
    else SendMessageW(c, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
}

void style_edit(HWND c) {
    if (!c) return;
    // Remove native borders; our subclass paints a rounded one instead.
    LONG ex = GetWindowLongW(c, GWL_EXSTYLE);
    SetWindowLongW(c, GWL_EXSTYLE, ex & ~WS_EX_CLIENTEDGE & ~WS_EX_STATICEDGE);
    LONG stl = GetWindowLongW(c, GWL_STYLE);
    SetWindowLongW(c, GWL_STYLE, stl & ~WS_BORDER);

    // Disable the visual-style (uxtheme) border so our rounded frame is the
    // only outline on EDIT / COMBOBOX / LISTBOX.
    typedef HRESULT (WINAPI* SetWindowThemeFn)(HWND, LPCWSTR, LPCWSTR);
    if (HMODULE ux = LoadLibraryW(L"uxtheme.dll")) {
        auto fn = (SetWindowThemeFn)GetProcAddress(ux, "SetWindowTheme");
        if (fn) fn(c, L"", L"");
        FreeLibrary(ux);
    }
    wchar_t cls[64]{}; GetClassNameW(c, cls, 64);
    if (wcscmp(cls, L"Edit") == 0 || wcscmp(cls, L"EDIT") == 0)
        SendMessageW(c, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELONG(10, 8));

    WNDPROC old = (WNDPROC)GetWindowLongPtrW(c, GWLP_WNDPROC);
    if ((void*)old == (void*)FrameProc) return;
    SetPropW(c, PROP_OLD, (HANDLE)old);
    SetWindowLongPtrW(c, GWLP_WNDPROC, (LONG_PTR)FrameProc);
    SetWindowPos(c, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
}

void paint_button(HDC dc, const RECT& rc, const wchar_t* text,
                  bool primary, bool hover, bool pressed, bool focus) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    GraphicsPath p; rounded(p, 0.5f, 0.5f, (REAL)w - 1.0f, (REAL)h - 1.0f, 8.0f);
    DWORD base = primary ? ACCENT : 0xFFFFFF;
    if (hover && !primary) base = 0xF0F5FF;
    if (pressed) base = primary ? 0x3B78DC : 0xE4ECFC;
    SolidBrush bg(col(base)); g.FillPath(&bg, &p);
    Pen edge(col(primary ? 0x3B78DC : (hover ? ACCENT : BORDER)), focus ? 1.6f : 1.2f);
    g.DrawPath(&edge, &p);
    if (focus) { Pen halo(col(ACCENT, 50), 2.5f);
        GraphicsPath hp; rounded(hp, -1.0f, -1.0f, (REAL)w + 2.0f, (REAL)h + 2.0f, 10.0f);
        g.DrawPath(&halo, &hp); }
    Font f(L"Microsoft YaHei UI", 11.0f, primary ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush tb(col(primary ? 0xFFFFFF : TEXT));
    RectF box(0.0f, 0.0f, (REAL)w, (REAL)h);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
    sf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(text ? text : L"", -1, &f, box, &sf, &tb);
}

} // namespace xui

#include "xui.hpp"
#include <gdiplus.h>
#include <string>

namespace xui {
namespace {

using namespace Gdiplus;

const DWORD ACCENT = 0x4C6EF6;
const DWORD TEXT   = 0x1E293B;
const DWORD BORDER = 0xD8E0EE;
const DWORD SUB    = 0x7C889C;

HINSTANCE gInst = nullptr;
const wchar_t* CHECK_CLASS = L"XiaoUCheck";
const wchar_t* PROP_OLD = L"XiaoUOldProc";

Color col(DWORD rgb, BYTE a = 255) {
    return Color(a, (BYTE)((rgb >> 16) & 0xFF), (BYTE)((rgb >> 8) & 0xFF),
                 (BYTE)(rgb & 0xFF));
}

void rounded(GraphicsPath& p, REAL x, REAL y, REAL w, REAL h, REAL r) {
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

void paint_check(HWND h) {
    State* s = st(h);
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

        REAL by = (REAL)(hh - 18) / 2.0f;
        GraphicsPath box; rounded(box, 1.0f, by, 18.0f, 18.0f, 5.0f);
        DWORD fill = s->on ? ACCENT : (s->hover ? 0xEDF3FF : 0xFFFFFF);
        DWORD edge = s->on ? ACCENT : (s->focus ? ACCENT : BORDER);
        SolidBrush fb(col(fill)); g.FillPath(&fb, &box);
        Pen pen(col(edge), s->on || s->focus ? 1.6f : 1.0f);
        g.DrawPath(&pen, &box);

        if (s->on) {
            Pen tick(col(0xFFFFFF), 2.0f);
            tick.SetStartCap(LineCapRound); tick.SetEndCap(LineCapRound);
            g.DrawLine(&tick, 4.5f, by + 9.0f, 8.0f, by + 12.5f);
            g.DrawLine(&tick, 8.0f, by + 12.5f, 15.0f, by + 5.5f);
        }
        if (s->focus) {
            Pen fr(col(ACCENT, 70), 1.5f);
            GraphicsPath frp; rounded(frp, -1.5f, by - 2.0f, 21.0f, 22.0f, 6.5f);
            g.DrawPath(&fr, &frp);
        }
        Font f(L"Microsoft YaHei UI", 11.0f, FontStyleRegular, UnitPixel);
        SolidBrush tb(col(TEXT));
        g.DrawString(s->text.c_str(), -1, &f, PointF(26.0f, (REAL)(hh - 18) / 2.0f - 1.0f), &tb);
    }
    BitBlt(dc, 0, 0, w, hh, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old); DeleteObject(bm); DeleteDC(mem);
    EndPaint(h, &ps);
}

LRESULT CALLBACK CheckProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    State* s = st(h);
    switch (m) {
    case WM_PAINT: paint_check(h); return 0;
    case WM_ERASEBKGND: return 1;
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

// ---- native control border subclass ------------------------------------
LRESULT CALLBACK FrameProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    WNDPROC old = (WNDPROC)GetPropW(h, PROP_OLD);
    LRESULT r = old ? CallWindowProcW(old, h, m, wp, lp)
                    : DefWindowProcW(h, m, wp, lp);
    if (m == WM_PAINT || m == WM_NCPAINT || m == WM_SETFOCUS || m == WM_KILLFOCUS) {
        HDC dc = GetWindowDC(h);
        RECT rc; GetWindowRect(h, &rc);
        int w = rc.right - rc.left, hh = rc.bottom - rc.top;
        bool focus = (GetFocus() == h) || (m == WM_SETFOCUS);
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            GraphicsPath p; rounded(p, 0.5f, 0.5f, (REAL)w - 1.0f, (REAL)hh - 1.0f, 6.0f);
            Pen pen(col(focus ? ACCENT : BORDER), focus ? 1.6f : 1.0f);
            g.DrawPath(&pen, &p);
            if (focus) {
                Pen halo(col(ACCENT, 45), 3.0f);
                GraphicsPath hp; rounded(hp, -1.0f, -1.0f, (REAL)w + 2.0f, (REAL)hh + 2.0f, 8.0f);
                g.DrawPath(&halo, &hp);
            }
        }
        ReleaseDC(h, dc);
    }
    if (m == WM_NCDESTROY) RemovePropW(h, PROP_OLD);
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
    wc.hbrBackground = nullptr;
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
    // Remove the native border; our subclass paints a rounded one.
    LONG ex = GetWindowLongW(c, GWL_EXSTYLE);
    SetWindowLongW(c, GWL_EXSTYLE, ex & ~WS_EX_CLIENTEDGE & ~WS_EX_STATICEDGE);
    LONG stl = GetWindowLongW(c, GWL_STYLE);
    SetWindowLongW(c, GWL_STYLE, stl & ~WS_BORDER);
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
    GraphicsPath p; rounded(p, 0.5f, 0.5f, (REAL)w - 1.0f, (REAL)h - 1.0f, 7.0f);
    DWORD base = primary ? ACCENT : 0xFFFFFF;
    if (hover && !primary) base = 0xF0F5FF;
    if (pressed) base = primary ? 0x3B5BD9 : 0xE4ECFC;
    SolidBrush bg(col(base)); g.FillPath(&bg, &p);
    Pen edge(col(primary ? 0x3B5BD9 : (hover ? ACCENT : BORDER)), focus ? 1.6f : 1.0f);
    g.DrawPath(&edge, &p);
    if (focus) { Pen halo(col(ACCENT, 50), 2.5f);
        GraphicsPath hp; rounded(hp, -1.0f, -1.0f, (REAL)w + 2.0f, (REAL)h + 2.0f, 9.0f);
        g.DrawPath(&halo, &hp); }
    Font f(L"Microsoft YaHei UI", 11.0f, primary ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush tb(col(primary ? 0xFFFFFF : TEXT));
    RectF box(0.0f, 0.0f, (REAL)w, (REAL)h);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
    sf.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(text ? text : L"", -1, &f, box, &sf, &tb);
}

} // namespace xui

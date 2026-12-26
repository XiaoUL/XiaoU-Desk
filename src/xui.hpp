#pragma once
#include <windows.h>

// Small shared custom-control kit: rounded checkboxes, rounded edit/combo
// borders and owner-draw buttons. Used by the settings center and installer.
namespace xui {

void init(HINSTANCE inst);

// Self-drawn checkbox, sends WM_COMMAND/BN_CLICKED to the parent.
HWND checkbox(HWND parent, int id, const wchar_t* text, int x, int y, int w, int h);
bool checked(HWND c);
void set_check(HWND c, bool on);

// Rounded focus-aware border for native EDIT / COMBOBOX / LISTBOX controls.
void style_edit(HWND c);

// Paint an owner-draw button (call from WM_DRAWITEM).
void paint_button(HDC dc, const RECT& rc, const wchar_t* text,
                  bool primary, bool hover, bool pressed, bool focus);

} // namespace xui

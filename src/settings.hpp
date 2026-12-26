#pragma once
#include <windows.h>
#include <functional>
#include "config.hpp"

namespace settings {

struct Hooks {
    std::function<void()> on_apply;      // appearance changed -> redraw frames
    std::function<void()> on_rebuild;    // frame/group structure changed
    std::function<void()> on_classify;   // re-run classification rules
    std::function<void()> on_global;    // global settings changed
};

// Modal settings window. cfg is modified in place; hooks apply changes live.
void show(HINSTANCE inst, HWND parent, AppConfig& cfg, const Hooks& hooks);

} // namespace settings

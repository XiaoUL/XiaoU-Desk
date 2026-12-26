#pragma once
#include <string>
#include <vector>
#include "json.hpp"

// A real shortcut / file that lives INSIDE a frame tab.
struct DeskItem {
    std::string path;   // UTF-8 absolute path (.lnk / .exe / any file)
    int col = -1;      // grid column, -1 = auto place
    int row = -1;
};

// A logical group of icons. Keywords drive automatic classification.
struct DeskGroup {
    std::string name = "常用软件";
    std::vector<std::string> keywords;
    std::vector<DeskItem> items;
};

// A real independent window. It may host several groups as tabs (stacked frames).
struct FrameCfg {
    int x = 60;
    int y = 60;
    int cols = 4;
    int rows = 4;
    int theme = 0;
    int opacity = 88;
    bool use_custom = false;
    unsigned int custom_color = 0x5B8DEF;   // 0xRRGGBB
    bool collapsed = false;
    bool auto_rows = true;      // fit height to the active tab unless user resized
    std::vector<int> tabs;   // indices into AppConfig::groups
    int active = 0;          // index into tabs
};

struct GlobalSettings {
    bool hide_native_icons = true;
    bool auto_start = false;
    int  icon_size = 48;
    bool snap_enabled = true;     // snap frames to each other's edges while dragging
    bool animations = true;       // drag ghost, landing, pulse and snap guide
};

struct AppConfig {
    std::vector<DeskGroup> groups;
    std::vector<FrameCfg>  frames;
    GlobalSettings settings;
    bool initialized = false;
};

std::string config_path();
AppConfig load_config();
void save_config(const AppConfig& cfg);

// Default groups + classification keywords.
AppConfig default_config();

// Classify a file into a group index using display-name keyword matching.
int classify_group(const std::wstring& displayName, const AppConfig& cfg);

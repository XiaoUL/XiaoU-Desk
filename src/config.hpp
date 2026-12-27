#pragma once
#include <string>
#include <vector>
#include "json.hpp"

// A real shortcut / file that lives INSIDE a frame tab.
struct DeskItem {
    std::string path;   // UTF-8 absolute path (.lnk / .exe / any file)
    std::string origin; // original desktop path when physically moved to the library
    int col = -1;      // grid column, -1 = auto place
    int row = -1;
};

// A logical group of icons. Keywords drive automatic classification.
struct DeskGroup {
    std::string name = "其他文件";
    std::vector<std::string> keywords;
    // Lower-case extensions without a leading dot (for example "pdf").
    std::vector<std::string> extensions;
    bool folders = false;           // this rule catches desktop directories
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
    int  frame_scale = 100;      // whole-frame zoom, percent (70..130)
    bool desktop_only = true;     // keep frames at the desktop Z-order, never above apps
    bool snap_enabled = true;     // snap frames to each other's edges while dragging
    bool animations = true;       // drag ghost, landing, pulse and snap guide
    bool auto_ingest_desktop = true; // move new desktop items into the managed library
};

// Optional OpenAI-compatible classifier, used only for items no rule matched.
struct AiSettings {
    bool enabled = false;
    std::string endpoint = "https://api.openai.com/v1/chat/completions";
    std::string model = "gpt-4o-mini";
    std::string api_key;
    int timeout_ms = 8000;
};

struct AppConfig {
    std::vector<DeskGroup> groups;
    std::vector<FrameCfg>  frames;
    GlobalSettings settings;
    AiSettings ai;
    bool initialized = false;
    int rules_version = 2;          // migration marker for built-in categories
    // Desktop paths the user explicitly moved out of the library. Auto-ingest
    // leaves them alone; a manual ingest or re-adding the file clears them.
    std::vector<std::string> keep_on_desktop;
};

std::string config_path();
AppConfig load_config();
void save_config(const AppConfig& cfg);

// Default groups + classification keywords.
AppConfig default_config();

// Classify a file into a group index. `evidence` is the display name plus
// shortcut target / URL (see desk::classify_evidence) for much better accuracy.
int classify_group(const std::wstring& displayName, const std::wstring& evidence,
                   const AppConfig& cfg);
inline int classify_group(const std::wstring& displayName, const AppConfig& cfg) {
    return classify_group(displayName, displayName, cfg);
}

// Full path-aware classification: directories -> folder group, file types ->
// extension groups, shortcuts/ executables -> keyword groups, rest -> fallback.
int classify_path(const std::wstring& path, const AppConfig& cfg);
// True when the path is a shortcut/executable that no rule understands; such
// entries stay on the desktop instead of being collected into the frame.
bool is_unrecognized_shortcut(const std::wstring& path, const AppConfig& cfg);
// Index of the group that catches everything not matched by a local rule.
int fallback_group_index(const AppConfig& cfg);

// Shareable classification rule file (JSON). Exports only group names,
// keywords, extensions and folder flags; importing replaces the group set and
// reclassifies every known desktop item.
std::string rules_to_json(const AppConfig& cfg);
bool export_rules_file(const AppConfig& cfg, const std::wstring& path, std::string& error);
bool import_rules_file(const std::wstring& path, AppConfig& cfg, std::string& error);

// Restore the built-in category profile and reclassify all items.
bool apply_default_profile(AppConfig& cfg);

// Managed library for real desktop files. It lives outside the install folder so
// updates/uninstalls never delete user files.
std::wstring library_dir();

struct DesktopMoveResult {
    int moved = 0;      // top-level desktop entries physically moved
    int added = 0;      // newly discovered desktop entries (moved or failed)
    int released = 0;   // unrecognised shortcuts sent back to the desktop
    int failed = 0;
    std::vector<std::wstring> failedPaths;
};
struct DesktopRestoreResult {
    int restored = 0;
    int failed = 0;
    std::vector<std::wstring> failedPaths;
};

// Physically move every top-level desktop file/folder into Library\User or
// Library\Public, update existing frame items, and classify newly discovered
// entries. Empty root arguments mean the real current desktop and library.
void move_desktop_items_to_library(AppConfig& cfg, DesktopMoveResult& result,
                                   const std::wstring& userDesktop = L"",
                                   const std::wstring& publicDesktop = L"",
                                   const std::wstring& libraryRoot = L"",
                                   bool honor_keep = true);

// Move one top-level desktop path (for "add" / Explorer drop) into the
// library. Returns false when the path is not a top-level desktop item or the
// move fails. On success outPath is the new library path and outOrigin the
// original desktop path.
bool move_desktop_path_to_library(AppConfig& cfg, const std::wstring& source,
                                  std::wstring& outPath, std::wstring& outOrigin);
bool is_desktop_top_level_path(const std::wstring& path);

// Move one item back to its original desktop path (or the user's Desktop as a
// fallback). The item stays in its group; the caller removes it when desired.
bool move_item_to_desktop(AppConfig& cfg, DeskItem& item,
                          std::wstring& outPath, std::wstring& error);

// Rename the real file/folder behind an item. newLabel follows display_name():
// shortcut/program extensions stay hidden and are preserved. Origin is kept in
// sync so a later restore uses the new name.
bool rename_item(AppConfig& cfg, DeskItem& item, const std::wstring& newLabel,
                 std::wstring& error);

// Move library items back to their original desktop path (or the user's Desktop
// when the original location is unavailable) and remove them from the frames.
void restore_library_items(AppConfig& cfg, DesktopRestoreResult& result,
                           const std::wstring& userDesktop = L"",
                           const std::wstring& publicDesktop = L"",
                           const std::wstring& libraryRoot = L"");

// Ask the configured model to name the best group for a batch of unknown items.
// Returns group names in the same order; empty string means "no answer".
std::vector<std::string> ai_classify(const std::vector<std::wstring>& names,
                                     const std::vector<std::string>& groupNames,
                                     const AiSettings& ai);

#include "config.hpp"
#include "desktop.hpp"
#include <fstream>
#include <algorithm>
#include <shlobj.h>
#include <sstream>
#include <cctype>

static std::wstring s_config_dir() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir = exe;
    size_t slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) dir.resize(slash);
    std::wstring portable = dir + L"\\portable.txt";
    if (GetFileAttributesW(portable.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::wstring dataDir = dir + L"\\data";
        CreateDirectoryW(dataDir.c_str(), nullptr);
        return dataDir;
    }
    wchar_t appdata[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appdata))) {
        std::wstring folder = std::wstring(appdata) + L"\\DesktopButler-Native";
        CreateDirectoryW(folder.c_str(), nullptr);
        return folder;
    }
    return dir;
}

std::string config_path() {
    return desk::wide_to_utf8(s_config_dir() + L"\\config-v3.json");
}

static std::string legacy_path() {
    return desk::wide_to_utf8(s_config_dir() + L"\\config-v2.json");
}

static std::string lower_utf8(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

static std::wstring lower_wide(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

AppConfig default_config() {
    AppConfig c;
    auto add = [&](const char* name, std::vector<std::string> kw) {
        DeskGroup g;
        g.name = name;
        g.keywords = std::move(kw);
        c.groups.push_back(std::move(g));
    };
    add("设计创作", { "autocad", "autodesk", "fusion", "adobe", "photoshop", "illustrator",
                     "davinci", "blackmagic", "creality", "blender", "figma", "剪映",
                     "cap ", "设计", "建模", "渲染", "pr", "ae" });
    add("开发工具", { "visual studio", "vscode", "code", "python", "git", "pycharm",
                     "jetbrains", "docker", "node", "postman", "fiddler", "terminal",
                     "powershell", "android studio", "xcode", "开发", "编译", "sdk",
                     "bandizip", "7-zip", "winrar", "清理", "launcher" });
    add("影音娱乐", { "bilibili", "bilidown", "云盘", "百度网盘", "123云", "steam",
                     "epic", "网易云", "qq音乐", "视频", "音乐", "播放器", "游戏",
                     "netflix", "youtube", "potplayer", "obs" });
    add("办公文档", { "word", "excel", "powerpoint", "office", "wps", "pdf", "notion",
                     "腾讯文档", "笔记", "文档", "表格", "ppt", "xmind", "obsidian" });
    add("常用软件", {});   // fallback group
    c.frames.clear();
    c.settings.hide_native_icons = true;
    c.initialized = true;
    return c;
}

int classify_group(const std::wstring& displayName, const AppConfig& cfg) {
    std::wstring low = lower_wide(displayName);
    int fallback = -1;
    for (size_t gi = 0; gi < cfg.groups.size(); ++gi) {
        const DeskGroup& g = cfg.groups[gi];
        if (g.keywords.empty() && fallback < 0) fallback = (int)gi;
        for (const auto& kw : g.keywords) {
            if (kw.empty()) continue;
            std::wstring k = lower_wide(desk::utf8_to_wide(kw));
            if (low.find(k) != std::wstring::npos) return (int)gi;
        }
    }
    return fallback >= 0 ? fallback : (cfg.groups.empty() ? -1 : 0);
}

static void parse_items(const Json& j, std::vector<DeskItem>& out) {
    if (j.type != Json::Array) return;
    for (const Json& it : j.arr) {
        DeskItem di;
        if (it.type == Json::Object) {
            di.path = it.at("path").as_string();
            di.col = it.at("col").as_int(-1);
            di.row = it.at("row").as_int(-1);
        } else {
            di.path = it.as_string();
        }
        if (!di.path.empty()) out.push_back(std::move(di));
    }
}

AppConfig load_config() {
    AppConfig cfg;
    std::ifstream f(config_path(), std::ios::binary);
    if (!f) {
        // One-time migration from the v2 layout (groups were windows then).
        std::ifstream old(legacy_path(), std::ios::binary);
        if (old) {
            std::ostringstream ss; ss << old.rdbuf();
            try {
                Json root = JsonParser(ss.str()).parse();
                const Json& groups = root.at("groups");
                if (groups.type == Json::Array) {
                    for (const Json& g : groups.arr) {
                        DeskGroup dg;
                        dg.name = g.at("name").as_string("常用软件");
                        parse_items(g.at("items"), dg.items);
                        FrameCfg fr;
                        fr.x = g.at("x").as_int(60);
                        fr.y = g.at("y").as_int(60);
                        fr.cols = std::clamp(g.at("cols").as_int(4), 1, 10);
                        fr.rows = std::clamp(g.at("rows").as_int(4), 1, 12);
                        fr.theme = g.at("theme").as_int(0);
                        fr.opacity = std::clamp(g.at("opacity").as_int(88), 40, 100);
                        fr.collapsed = g.at("collapsed").as_bool(false);
                        fr.tabs.push_back((int)cfg.groups.size());
                        cfg.groups.push_back(std::move(dg));
                        cfg.frames.push_back(std::move(fr));
                    }
                }
                cfg.settings.hide_native_icons = root.at("hide_native_icons").as_bool(true);
                cfg.initialized = !cfg.groups.empty();
            } catch (...) { cfg = AppConfig(); }
        }
        return cfg;
    }
    std::ostringstream ss; ss << f.rdbuf();
    try {
        Json root = JsonParser(ss.str()).parse();
        cfg.initialized = root.at("initialized").as_bool(false);
        Json st = root.at("settings");
        cfg.settings.hide_native_icons = st.at("hide_native_icons").as_bool(true);
        cfg.settings.auto_start = st.at("auto_start").as_bool(false);
        cfg.settings.icon_size = std::clamp(st.at("icon_size").as_int(48), 32, 64);
        cfg.settings.snap_enabled = st.at("snap_enabled").as_bool(true);
        cfg.settings.animations = st.at("animations").as_bool(true);

        const Json& groups = root.at("groups");
        if (groups.type == Json::Array) {
            for (const Json& g : groups.arr) {
                DeskGroup dg;
                dg.name = g.at("name").as_string("分组");
                const Json& kw = g.at("keywords");
                if (kw.type == Json::Array)
                    for (const Json& k : kw.arr) dg.keywords.push_back(k.as_string());
                parse_items(g.at("items"), dg.items);
                cfg.groups.push_back(std::move(dg));
            }
        }
        const Json& frames = root.at("frames");
        if (frames.type == Json::Array) {
            for (const Json& jf : frames.arr) {
                FrameCfg fr;
                fr.x = jf.at("x").as_int(60);
                fr.y = jf.at("y").as_int(60);
                fr.cols = std::clamp(jf.at("cols").as_int(4), 1, 10);
                fr.rows = std::clamp(jf.at("rows").as_int(4), 1, 12);
                fr.theme = jf.at("theme").as_int(0);
                fr.opacity = std::clamp(jf.at("opacity").as_int(88), 40, 100);
                fr.use_custom = jf.at("use_custom").as_bool(false);
                fr.custom_color = (DWORD)jf.at("custom_color").as_int(0x5B8DEF);
                fr.collapsed = jf.at("collapsed").as_bool(false);
                fr.auto_rows = jf.at("auto_rows").as_bool(true);
                fr.active = jf.at("active").as_int(0);
                const Json& tabs = jf.at("tabs");
                if (tabs.type == Json::Array)
                    for (const Json& t : tabs.arr) {
                        int v = t.as_int(-1);
                        if (v >= 0 && v < (int)cfg.groups.size()) fr.tabs.push_back(v);
                    }
                if (fr.tabs.empty()) continue;
                if (fr.active < 0 || fr.active >= (int)fr.tabs.size()) fr.active = 0;
                cfg.frames.push_back(std::move(fr));
            }
        }
    } catch (...) {
        cfg = AppConfig();
    }
    if (cfg.groups.empty() && cfg.initialized) cfg = default_config();
    return cfg;
}

void save_config(const AppConfig& cfg) {
    std::ostringstream ss;
    ss << "{\n  \"initialized\": " << (cfg.initialized ? "true" : "false") << ",\n";
    ss << "  \"settings\": {\"hide_native_icons\": "
       << (cfg.settings.hide_native_icons ? "true" : "false")
       << ", \"auto_start\": " << (cfg.settings.auto_start ? "true" : "false")
       << ", \"icon_size\": " << cfg.settings.icon_size
       << ", \"snap_enabled\": " << (cfg.settings.snap_enabled ? "true" : "false")
       << ", \"animations\": " << (cfg.settings.animations ? "true" : "false") << "},\n";
    ss << "  \"groups\": [";
    for (size_t gi = 0; gi < cfg.groups.size(); ++gi) {
        const DeskGroup& g = cfg.groups[gi];
        if (gi) ss << ",";
        ss << "\n    {\"name\": " << json_escape(g.name) << ", \"keywords\": [";
        for (size_t k = 0; k < g.keywords.size(); ++k) {
            if (k) ss << ", ";
            ss << json_escape(g.keywords[k]);
        }
        ss << "], \"items\": [";
        for (size_t ii = 0; ii < g.items.size(); ++ii) {
            if (ii) ss << ", ";
            ss << "{\"path\": " << json_escape(g.items[ii].path)
               << ", \"col\": " << g.items[ii].col
               << ", \"row\": " << g.items[ii].row << "}";
        }
        ss << "]}";
    }
    ss << "\n  ],\n  \"frames\": [";
    for (size_t fi = 0; fi < cfg.frames.size(); ++fi) {
        const FrameCfg& fr = cfg.frames[fi];
        if (fi) ss << ",";
        ss << "\n    {\"x\": " << fr.x << ", \"y\": " << fr.y
           << ", \"cols\": " << fr.cols << ", \"rows\": " << fr.rows
           << ", \"theme\": " << fr.theme << ", \"opacity\": " << fr.opacity
           << ", \"use_custom\": " << (fr.use_custom ? "true" : "false")
           << ", \"custom_color\": " << (int)(fr.custom_color & 0xFFFFFF)
           << ", \"collapsed\": " << (fr.collapsed ? "true" : "false")
           << ", \"auto_rows\": " << (fr.auto_rows ? "true" : "false")
           << ", \"active\": " << fr.active << ", \"tabs\": [";
        for (size_t t = 0; t < fr.tabs.size(); ++t) {
            if (t) ss << ", ";
            ss << fr.tabs[t];
        }
        ss << "]}";
    }
    ss << "\n  ]\n}\n";
    std::ofstream f(config_path(), std::ios::binary | std::ios::trunc);
    if (f) f << ss.str();
}

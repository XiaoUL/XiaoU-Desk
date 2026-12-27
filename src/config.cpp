#include "config.hpp"
#include "desktop.hpp"
#include <fstream>
#include <algorithm>
#include <shlobj.h>
#include <sstream>
#include <cctype>
#include <cwchar>
#include <cwctype>
#include <map>
#include <set>
#include <winhttp.h>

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

static std::wstring normalize_path(const std::wstring& p) {
    if (p.empty()) return p;
    wchar_t buf[32768]{};
    DWORD n = GetFullPathNameW(p.c_str(), 32768, buf, nullptr);
    if (n > 0 && n < 32768) return std::wstring(buf, n);
    return p;
}

static std::wstring path_extension(const std::wstring& p) {
    size_t slash = p.find_last_of(L"\\/");
    size_t dot = p.rfind(L'.');
    if (dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash)) return L"";
    return lower_wide(p.substr(dot + 1));
}

static bool launchable_extension(const std::wstring& ext) {
    return ext == L"lnk" || ext == L"url" || ext == L"exe" || ext == L"bat" ||
           ext == L"cmd" || ext == L"msi" || ext == L"com" || ext == L"appref-ms" ||
           ext == L"scr";
}

static bool contains_keyword(const std::wstring& hay, const std::wstring& needle) {
    if (needle.empty()) return false;
    bool ascii_word = true;
    for (wchar_t c : needle) {
        if (c > 127 || !(std::iswalnum(c) || c == L' ')) {
            ascii_word = false;
            break;
        }
    }
    if (!ascii_word) return hay.find(needle) != std::wstring::npos;
    size_t pos = 0;
    while ((pos = hay.find(needle, pos)) != std::wstring::npos) {
        bool left = pos == 0 || !std::iswalnum(hay[pos - 1]);
        size_t end = pos + needle.size();
        bool right = end >= hay.size() || !std::iswalnum(hay[end]);
        if (left && right) return true;
        ++pos;
    }
    return false;
}

int fallback_group_index(const AppConfig& cfg) {
    for (size_t i = 0; i < cfg.groups.size(); ++i) {
        const DeskGroup& g = cfg.groups[i];
        if (g.keywords.empty() && g.extensions.empty() && !g.folders) return (int)i;
    }
    return cfg.groups.empty() ? -1 : (int)cfg.groups.size() - 1;
}

AppConfig default_config() {
    AppConfig c;
    auto add = [&](const char* name, std::vector<std::string> kw,
                   std::vector<std::string> exts, bool folders) {
        DeskGroup g;
        g.name = name;
        g.keywords = std::move(kw);
        g.extensions = std::move(exts);
        g.folders = folders;
        c.groups.push_back(std::move(g));
    };
    add("聊天", {
        "微信", "wechat", "企业微信", "wework", "qq", "tim", "钉钉", "dingtalk",
        "飞书", "feishu", "lark", "腾讯会议", "wemeet", "zoom", "microsoft teams",
        "slack", "discord", "telegram", "skype", "whatsapp", "line", "messenger",
        "微博", "weibo", "小红书", "知乎", "zhihu", "贴吧", "陌陌", "探探",
        "soul", "聊天", "社交", "通讯", "会议" }, {}, false);
    add("游戏", {
        "steam", "steamapps", "rungameid", "epic games", "epicgames", "battle.net",
        "battlenet", "暴雪", "战网", "origin", "uplay", "ubisoft connect", "育碧",
        "gog galaxy", "wegame", "qq游戏", "腾讯游戏", "网易游戏", "米哈游", "hoyoverse",
        "riot", "英雄联盟", "league of legends", "无畏契约", "valorant", "原神",
        "genshin", "崩坏", "honkai", "绝区零", "王者荣耀", "和平精英", "pubg",
        "绝地求生", "永劫无间", "counter-strike", "csgo", "dota", "刀塔",
        "穿越火线", "地下城与勇士", "dnf", "魔兽世界", "world of warcraft",
        "梦幻西游", "minecraft", "我的世界", "roblox", "terraria", "星露谷",
        "stardew", "赛博朋克", "cyberpunk", "艾尔登", "elden ring", "只狼",
        "sekiro", "黑神话", "wukong", "巫师", "witcher", "gta", "荒野大镖客",
        "red dead", "模拟人生", "the sims", "文明", "civilization", "全面战争",
        "total war", "方舟", "ark:", "怪物猎人", "monster hunter", "生化危机",
        "resident evil", "拳皇", "街霸", "帝国时代", "age of empires", "红色警戒",
        "星际争霸", "starcraft", "暗黑破坏神", "diablo", "流放之路", "炉石传说",
        "hearthstone", "游戏", "game", "网咖", "对战平台", "云游戏", "start云",
        "xbox", "playstation", "nintendo", "底特律", "化身为人", "devil may cry" }, {}, false);
    add("文件夹", {}, {}, true);
    add("文档", {
        "wps", "金山办公", "kingsoft", "office", "word", "excel", "powerpoint",
        "onenote", "腾讯文档", "docs.qq", "石墨文档", "飞书文档", "notion",
        "obsidian", "语雀", "印象笔记", "evernote", "有道云笔记", "xmind",
        "幕布", "mindmaster", "mindmap", "脑图", "思维导图", "pdf", "acrobat",
        "福昕", "foxit", "万兴pdf", "pdf阅读", "扫描", "ocr", "白描", "百度文库",
        "坚果云", "亿方云", "文档", "表格", "演示", "ppt", "记账", "财务",
        "发票", "合同", "简历", "办公" }, {
        "doc", "docx", "docm", "xls", "xlsx", "xlsm", "xlsb", "ppt", "pptx",
        "pptm", "pdf", "txt", "md", "rtf", "odt", "ods", "odp", "wps", "et",
        "dps", "ofd", "epub", "mobi", "csv", "tsv" }, false);
    add("图片", {
        "photoshop", "lightroom", "illustrator", "krita", "inkscape", "procreate",
        "美图秀秀", "canva", "可画", "稿定设计", "创客贴", "画图", "看图",
        "截图", "snipaste", "snagit", "paint", "acdsee", "irfanview", "honeyview",
        "光影魔术手" }, {
        "jpg", "jpeg", "png", "gif", "bmp", "webp", "tif", "tiff", "ico",
        "svg", "heic", "avif", "psd", "ai", "eps", "raw", "cr2", "nef", "arw",
        "dng", "jfif" }, false);
    add("其他文件", {}, {}, false);   // fallback group
    c.frames.clear();
    c.settings.hide_native_icons = true;
    c.rules_version = 2;
    c.initialized = true;
    return c;
}

static int group_index_by_name(const AppConfig& cfg, const std::wstring& name) {
    std::string n = desk::wide_to_utf8(name);
    for (size_t i = 0; i < cfg.groups.size(); ++i)
        if (cfg.groups[i].name == n) return (int)i;
    return -1;
}

static int classify_group_ex(const std::wstring& displayName, const std::wstring& evidence,
                             const AppConfig& cfg, bool* matched);
static int extension_group_index(const AppConfig& cfg, const std::wstring& ext);

int classify_group(const std::wstring& displayName, const std::wstring& evidence,
                   const AppConfig& cfg) {
    return classify_group_ex(displayName, evidence, cfg, nullptr);
}

static int classify_group_ex(const std::wstring& displayName, const std::wstring& evidence,
                             const AppConfig& cfg, bool* matched) {
    if (matched) *matched = false;
    std::wstring low = lower_wide(evidence.empty() ? displayName : evidence);
    int fallback = fallback_group_index(cfg);

    // Hard signals from shortcut targets: a steam:// URL or a path inside a
    // game launcher's library is a game even if its label says "Shortcut".
    bool launcher = low.find(L"steam://") != std::wstring::npos ||
                     low.find(L"steamapps") != std::wstring::npos ||
                     low.find(L"rungameid") != std::wstring::npos ||
                     low.find(L"epic games") != std::wstring::npos ||
                     low.find(L"epicgameslauncher") != std::wstring::npos ||
                     low.find(L"battle.net") != std::wstring::npos ||
                     low.find(L"riot games") != std::wstring::npos ||
                     low.find(L"wegame") != std::wstring::npos;
    if (launcher) {
        int g = group_index_by_name(cfg, L"游戏");
        if (g >= 0) {
            if (matched) *matched = true;
            return g;
        }
    }

    // Longest keyword wins, so "visual studio" beats "studio" and
    // "microsoft teams" does not get mistaken for a generic tool.
    int best = -1; size_t bestLen = 0;
    for (size_t gi = 0; gi < cfg.groups.size(); ++gi) {
        for (const auto& kw : cfg.groups[gi].keywords) {
            if (kw.empty()) continue;
            std::wstring k = lower_wide(desk::utf8_to_wide(kw));
            if (k.size() < bestLen) continue;
            if (!contains_keyword(low, k)) continue;
            if (k.size() <= bestLen) continue;
            bestLen = k.size(); best = (int)gi;
        }
    }
    if (best >= 0) {
        if (matched) *matched = true;
        return best;
    }
    return fallback >= 0 ? fallback : (cfg.groups.empty() ? -1 : 0);
}

// A shortcut/executable that no rule understands: no extension rule, no
// launcher signal and no keyword. Those look like anonymous icons in the frame
// (the shell only has a generic shortcut picture for them), so they are left on
// the desktop instead of being swept into "其他文件".
bool is_unrecognized_shortcut(const std::wstring& path, const AppConfig& cfg) {
    if (path.empty() || cfg.groups.empty()) return false;
    std::wstring p = normalize_path(path);
    std::wstring ext = path_extension(p);
    if (!launchable_extension(ext)) return false;
    if (extension_group_index(cfg, ext) >= 0) return false;
    bool matched = false;
    classify_group_ex(desk::display_name(p), desk::classify_evidence(p), cfg, &matched);
    return !matched;
}

static int folder_group_index(const AppConfig& cfg) {
    for (size_t i = 0; i < cfg.groups.size(); ++i)
        if (cfg.groups[i].folders) return (int)i;
    return -1;
}

static int extension_group_index(const AppConfig& cfg, const std::wstring& ext) {
    std::wstring tail = ext;
    if (!tail.empty() && tail[0] == L'.') tail.erase(0, 1);
    if (tail.empty()) return -1;
    for (size_t i = 0; i < cfg.groups.size(); ++i) {
        for (const auto& raw : cfg.groups[i].extensions) {
            std::wstring e = lower_wide(desk::utf8_to_wide(raw));
            if (!e.empty() && e[0] == L'.') e.erase(0, 1);
            if (e == tail) return (int)i;
        }
    }
    return -1;
}

int classify_path(const std::wstring& path, const AppConfig& cfg) {
    if (path.empty() || cfg.groups.empty()) return -1;
    std::wstring p = normalize_path(path);
    DWORD attr = GetFileAttributesW(p.c_str());
    bool isDir = attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
    if (attr == INVALID_FILE_ATTRIBUTES && !p.empty() &&
        (p.back() == L'\\' || p.back() == L'/')) isDir = true;

    int fallback = fallback_group_index(cfg);
    if (isDir) {
        int g = folder_group_index(cfg);
        return g >= 0 ? g : fallback;
    }

    std::wstring ext = path_extension(p);
    int eg = extension_group_index(cfg, ext);
    if (eg >= 0) return eg;

    // Application shortcuts / executables carry app names in their labels and
    // targets (Steam/Epic URLs, .lnk target paths, etc.), so keyword rules apply
    // only to them. Ordinary scripts or data files stay in "其他文件" instead of
    // being matched by a substring in their filename.
    if (launchable_extension(ext)) {
        std::wstring display = desk::display_name(p);
        std::wstring evidence = desk::classify_evidence(p);
        return classify_group(display, evidence, cfg);
    }
    return fallback;
}

static bool old_builtin_name(const std::string& name) {
    static const char* names[] = {
        "游戏", "聊天社交", "办公文档", "设计创作", "开发工具",
        "影音娱乐", "系统工具", "常用软件"
    };
    for (const char* n : names) if (name == n) return true;
    return false;
}

static void auto_place_group(DeskGroup& g, const FrameCfg& fr) {
    int cols = std::max(1, fr.cols);
    for (size_t i = 0; i < g.items.size(); ++i) {
        g.items[i].col = (int)(i % cols);
        g.items[i].row = (int)(i / cols);
    }
}

// Replace the group set with a profile, keep existing frame positions and
// redistribute the groups across those frames, then reclassify every item that
// was already known plus every current desktop item. User files are never
// moved or deleted.
static void apply_group_profile(AppConfig& cfg, const std::vector<DeskGroup>& profile) {
    if (profile.empty()) return;

    std::map<std::wstring, std::wstring> unique;
    std::map<std::wstring, std::string> origins;
    auto add_path = [&](const std::wstring& raw) {
        if (raw.empty()) return;
        std::wstring p = normalize_path(raw);
        if (p.empty()) return;
        unique.emplace(lower_wide(p), p);
    };
    for (const auto& g : cfg.groups) {
        for (const auto& it : g.items) {
            std::wstring p = normalize_path(desk::utf8_to_wide(it.path));
            add_path(p);
            if (!it.origin.empty() && !p.empty())
                origins.emplace(lower_wide(p), it.origin);
        }
    }
    for (const auto& p : desk::enum_desktop_files()) add_path(p);

    std::vector<std::wstring> paths;
    paths.reserve(unique.size());
    for (const auto& kv : unique) paths.push_back(kv.second);
    std::sort(paths.begin(), paths.end(), [](const std::wstring& a, const std::wstring& b) {
        std::wstring da = lower_wide(desk::display_name(a));
        std::wstring db = lower_wide(desk::display_name(b));
        if (da != db) return da < db;
        return lower_wide(a) < lower_wide(b);
    });

    std::vector<FrameCfg> oldFrames = cfg.frames;
    cfg.groups.clear();
    for (const auto& g : profile) {
        DeskGroup ng = g;
        ng.items.clear();
        cfg.groups.push_back(std::move(ng));
    }

    int n = (int)cfg.groups.size();
    int oldN = (int)oldFrames.size();
    int target = oldN > 0 ? oldN : std::min(3, std::max(1, (n + 1) / 2));
    int need = (n + 5) / 6;          // the tab strip shows at most six tabs
    if (target < need) target = need;
    if (target > n) target = n;

    cfg.frames.clear();
    const int presets[] = { 0, 2, 3 };
    int screenW = (int)GetSystemMetrics(SM_CXSCREEN);
    int screenH = (int)GetSystemMetrics(SM_CYSCREEN);
    (void)screenH;
    int slotW = std::max(360, screenW / 3);
    for (int i = 0; i < target; ++i) {
        FrameCfg fr;
        if (i < oldN) {
            fr = oldFrames[i];
        } else {
            fr = FrameCfg{};
            fr.cols = 4;
            fr.rows = 4;
            fr.theme = presets[i % 3];
            fr.opacity = 88;
            fr.x = 40 + (i % 3) * slotW;
            fr.y = 48 + (i / 3) * 560;
        }
        fr.tabs.clear();
        fr.active = 0;
        fr.collapsed = false;
        cfg.frames.push_back(std::move(fr));
    }

    int base = n / target, extra = n % target, gi = 0;
    for (int i = 0; i < target; ++i) {
        int count = base + (i < extra ? 1 : 0);
        for (int k = 0; k < count; ++k) cfg.frames[i].tabs.push_back(gi++);
    }

    int fallback = fallback_group_index(cfg);
    for (const auto& p : paths) {
        int g = classify_path(p, cfg);
        if (g < 0 || g >= (int)cfg.groups.size()) g = fallback;
        if (g < 0 || g >= (int)cfg.groups.size()) g = 0;
        DeskItem di;
        di.path = desk::wide_to_utf8(p);
        auto oi = origins.find(lower_wide(p));
        if (oi != origins.end()) di.origin = oi->second;
        cfg.groups[g].items.push_back(std::move(di));
    }
    for (auto& fr : cfg.frames)
        for (int tab : fr.tabs)
            if (tab >= 0 && tab < (int)cfg.groups.size())
                auto_place_group(cfg.groups[tab], fr);

    cfg.rules_version = 2;
    cfg.initialized = true;
}

// One-time upgrade from the pre-1.2.5 built-in groups to the new, type-based
// categories. Custom groups are left untouched; those users can use the
// "restore defaults" button in the settings center.
static void migrate_builtin_profile(AppConfig& cfg) {
    if (!cfg.initialized || cfg.rules_version >= 2) return;
    bool oldProfile = !cfg.groups.empty();
    for (const auto& g : cfg.groups) {
        if (!old_builtin_name(g.name)) { oldProfile = false; break; }
    }
    if (oldProfile) {
        apply_group_profile(cfg, default_config().groups);
        cfg.settings.hide_native_icons = true;
    }
    cfg.rules_version = 2;
    save_config(cfg);
}

static void parse_items(const Json& j, std::vector<DeskItem>& out) {
    if (j.type != Json::Array) return;
    for (const Json& it : j.arr) {
        DeskItem di;
        if (it.type == Json::Object) {
            di.path = it.at("path").as_string();
            di.origin = it.at("origin").as_string();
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
                cfg.rules_version = 0;
            } catch (...) { cfg = AppConfig(); }
        }
        migrate_builtin_profile(cfg);
        return cfg;
    }
    std::ostringstream ss; ss << f.rdbuf();
    try {
        Json root = JsonParser(ss.str()).parse();
        cfg.initialized = root.at("initialized").as_bool(false);
        cfg.rules_version = root.at("rules_version").as_int(0);
        Json st = root.at("settings");
        cfg.settings.hide_native_icons = st.at("hide_native_icons").as_bool(true);
        cfg.settings.auto_start = st.at("auto_start").as_bool(false);
        cfg.settings.icon_size = std::clamp(st.at("icon_size").as_int(48), 32, 64);
        cfg.settings.frame_scale = std::clamp(st.at("frame_scale").as_int(100), 70, 130);
        cfg.settings.desktop_only = st.at("desktop_only").as_bool(true);
        cfg.settings.snap_enabled = st.at("snap_enabled").as_bool(true);
        cfg.settings.animations = st.at("animations").as_bool(true);
        cfg.settings.auto_ingest_desktop = st.at("auto_ingest_desktop").as_bool(true);

        Json ai = root.at("ai");
        cfg.ai.enabled = ai.at("enabled").as_bool(false);
        cfg.ai.endpoint = ai.at("endpoint").as_string(cfg.ai.endpoint);
        cfg.ai.model = ai.at("model").as_string(cfg.ai.model);
        cfg.ai.api_key = ai.at("api_key").as_string("");
        cfg.ai.timeout_ms = std::clamp(ai.at("timeout_ms").as_int(8000), 1000, 60000);

        const Json& groups = root.at("groups");
        if (groups.type == Json::Array) {
            for (const Json& g : groups.arr) {
                DeskGroup dg;
                dg.name = g.at("name").as_string("分组");
                const Json& kw = g.at("keywords");
                if (kw.type == Json::Array)
                    for (const Json& k : kw.arr) dg.keywords.push_back(k.as_string());
                const Json& ex = g.at("extensions");
                if (ex.type == Json::Array) {
                    for (const Json& e : ex.arr) {
                        std::string v = lower_utf8(e.as_string());
                        if (!v.empty() && v[0] == '.') v.erase(0, 1);
                        if (!v.empty()) dg.extensions.push_back(v);
                    }
                }
                dg.folders = g.at("folders").as_bool(false);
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
        const Json& keep = root.at("keep_on_desktop");
        if (keep.type == Json::Array)
            for (const Json& k : keep.arr) {
                std::string p = k.as_string();
                if (!p.empty()) cfg.keep_on_desktop.push_back(std::move(p));
            }
    } catch (...) {
        cfg = AppConfig();
    }
    if (cfg.groups.empty() && cfg.initialized) cfg = default_config();
    migrate_builtin_profile(cfg);
    return cfg;
}

void save_config(const AppConfig& cfg) {
    std::ostringstream ss;
    ss << "{\n  \"initialized\": " << (cfg.initialized ? "true" : "false")
       << ",\n  \"rules_version\": " << cfg.rules_version << ",\n";
    ss << "  \"settings\": {\"hide_native_icons\": "
       << (cfg.settings.hide_native_icons ? "true" : "false")
       << ", \"auto_start\": " << (cfg.settings.auto_start ? "true" : "false")
       << ", \"icon_size\": " << cfg.settings.icon_size
       << ", \"frame_scale\": " << cfg.settings.frame_scale
       << ", \"desktop_only\": " << (cfg.settings.desktop_only ? "true" : "false")
       << ", \"snap_enabled\": " << (cfg.settings.snap_enabled ? "true" : "false")
       << ", \"animations\": " << (cfg.settings.animations ? "true" : "false")
       << ", \"auto_ingest_desktop\": " << (cfg.settings.auto_ingest_desktop ? "true" : "false") << "},\n";
    ss << "  \"ai\": {\"enabled\": " << (cfg.ai.enabled ? "true" : "false")
       << ", \"endpoint\": " << json_escape(cfg.ai.endpoint)
       << ", \"model\": " << json_escape(cfg.ai.model)
       << ", \"api_key\": " << json_escape(cfg.ai.api_key)
       << ", \"timeout_ms\": " << cfg.ai.timeout_ms << "},\n";
    ss << "  \"groups\": [";
    for (size_t gi = 0; gi < cfg.groups.size(); ++gi) {
        const DeskGroup& g = cfg.groups[gi];
        if (gi) ss << ",";
        ss << "\n    {\"name\": " << json_escape(g.name) << ", \"keywords\": [";
        for (size_t k = 0; k < g.keywords.size(); ++k) {
            if (k) ss << ", ";
            ss << json_escape(g.keywords[k]);
        }
        ss << "], \"extensions\": [";
        for (size_t k = 0; k < g.extensions.size(); ++k) {
            if (k) ss << ", ";
            ss << json_escape(g.extensions[k]);
        }
        ss << "], \"folders\": " << (g.folders ? "true" : "false") << ", \"items\": [";
        for (size_t ii = 0; ii < g.items.size(); ++ii) {
            if (ii) ss << ", ";
            ss << "{\"path\": " << json_escape(g.items[ii].path);
            if (!g.items[ii].origin.empty())
                ss << ", \"origin\": " << json_escape(g.items[ii].origin);
            ss << ", \"col\": " << g.items[ii].col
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
    ss << "\n  ],\n  \"keep_on_desktop\": [";
    for (size_t i = 0; i < cfg.keep_on_desktop.size(); ++i) {
        if (i) ss << ", ";
        ss << json_escape(cfg.keep_on_desktop[i]);
    }
    ss << "]\n}\n";
    std::ofstream f(config_path(), std::ios::binary | std::ios::trunc);
    if (f) f << ss.str();
}

// ---------------------------------------------------------------------------
// Shareable classification rules. The file is plain JSON so it can be edited
// and sent to another XiaoU Desk user; importing it replaces the current group
// definitions and reclassifies all items.
static std::string trim_utf8(std::string s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    size_t z = s.find_last_not_of(" \t\r\n");
    return s.substr(a, z - a + 1);
}

std::string rules_to_json(const AppConfig& cfg) {
    std::ostringstream ss;
    ss << "{\n  \"format\": \"xiao-u-desk-rules\",\n  \"version\": 1,\n  \"rules\": [";
    for (size_t gi = 0; gi < cfg.groups.size(); ++gi) {
        const DeskGroup& g = cfg.groups[gi];
        if (gi) ss << ",";
        ss << "\n    {\"name\": " << json_escape(g.name) << ", \"keywords\": [";
        for (size_t k = 0; k < g.keywords.size(); ++k) {
            if (k) ss << ", ";
            ss << json_escape(g.keywords[k]);
        }
        ss << "], \"extensions\": [";
        for (size_t k = 0; k < g.extensions.size(); ++k) {
            if (k) ss << ", ";
            ss << json_escape(g.extensions[k]);
        }
        ss << "], \"folders\": " << (g.folders ? "true" : "false") << "}";
    }
    ss << "\n  ]\n}\n";
    return ss.str();
}

bool export_rules_file(const AppConfig& cfg, const std::wstring& path, std::string& error) {
    error.clear();
    if (cfg.groups.empty()) { error = "没有可导出的分类规则"; return false; }
    if (path.empty()) { error = "文件路径为空"; return false; }
    std::ofstream f(path.c_str(), std::ios::binary | std::ios::trunc);
    if (!f) { error = "无法写入规则文件"; return false; }
    std::string text = rules_to_json(cfg);
    f.write(text.data(), (std::streamsize)text.size());
    if (!f) { error = "写入规则文件失败"; return false; }
    return true;
}

static bool parse_rule_text(const std::string& text, std::vector<DeskGroup>& out,
                            std::string& error) {
    try {
        Json root = JsonParser(text).parse();
        const Json* arr = nullptr;
        if (root.type == Json::Array) arr = &root;
        else if (root.at("rules").type == Json::Array) arr = &root.at("rules");
        else if (root.at("groups").type == Json::Array) arr = &root.at("groups");
        if (!arr || arr->arr.empty()) {
            error = "不是有效的分类规则文件（缺少 rules 数组）";
            return false;
        }
        if (arr->arr.size() > 64) {
            error = "分组数量过多（最多 64 个）";
            return false;
        }
        std::set<std::string> names;
        for (const Json& jg : arr->arr) {
            if (jg.type != Json::Object) {
                error = "规则数组里存在非对象项目";
                return false;
            }
            DeskGroup g;
            g.name = trim_utf8(jg.at("name").as_string());
            if (g.name.empty()) { error = "分组名称不能为空"; return false; }
            if (!names.insert(g.name).second) {
                error = "分组名称重复：" + g.name;
                return false;
            }
            std::set<std::string> kseen;
            const Json& kw = jg.at("keywords");
            if (kw.type == Json::Array) {
                for (const Json& k : kw.arr) {
                    std::string v = trim_utf8(k.as_string());
                    if (v.empty()) continue;
                    if (kseen.insert(lower_utf8(v)).second) g.keywords.push_back(std::move(v));
                }
            }
            std::set<std::string> eseen;
            const Json& ex = jg.at("extensions");
            if (ex.type == Json::Array) {
                for (const Json& e : ex.arr) {
                    std::string v = trim_utf8(e.as_string());
                    if (v.empty()) continue;
                    v = lower_utf8(v);
                    if (!v.empty() && v[0] == '.') v.erase(0, 1);
                    if (!v.empty() && eseen.insert(v).second) g.extensions.push_back(std::move(v));
                }
            }
            g.folders = jg.at("folders").as_bool(false);
            out.push_back(std::move(g));
        }
        return !out.empty();
    } catch (...) {
        error = "规则文件不是有效的 JSON";
        return false;
    }
}

bool import_rules_file(const std::wstring& path, AppConfig& cfg, std::string& error) {
    error.clear();
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) { error = "无法打开规则文件"; return false; }
    std::ostringstream ss;
    ss << f.rdbuf();
    std::string text = ss.str();
    if (text.size() > 2 * 1024 * 1024) { error = "规则文件过大"; return false; }
    if (text.size() >= 3 &&
        (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF) {
        text.erase(0, 3);
    }
    std::vector<DeskGroup> groups;
    if (!parse_rule_text(text, groups, error)) return false;
    apply_group_profile(cfg, groups);
    return true;
}

bool apply_default_profile(AppConfig& cfg) {
    apply_group_profile(cfg, default_config().groups);
    return true;
}

// ---------------------------------------------------------------------------
// Managed library for real desktop files. This is deliberately outside the
// install directory so an update or uninstall can never delete user files.
std::wstring library_dir() {
    wchar_t exe[32768]{};
    GetModuleFileNameW(nullptr, exe, 32768);
    std::wstring dir = exe;
    size_t k = dir.find_last_of(L"\\/");
    if (k != std::wstring::npos) dir.resize(k);
    if (GetFileAttributesW((dir + L"\\portable.txt").c_str()) != INVALID_FILE_ATTRIBUTES)
        return s_config_dir() + L"\\Library";

    wchar_t local[32768]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr,
                                   SHGFP_TYPE_CURRENT, local)))
        return std::wstring(local) + L"\\DesktopButler-Native\\Library";
    return s_config_dir() + L"\\Library";
}

static std::wstring normalize_root(std::wstring p) {
    p = normalize_path(p);
    while (p.size() > 3 && (p.back() == L'\\' || p.back() == L'/')) p.pop_back();
    return p;
}

static std::wstring special_folder(int csidl) {
    wchar_t buf[32768]{};
    if (FAILED(SHGetFolderPathW(nullptr, csidl, nullptr, SHGFP_TYPE_CURRENT, buf))) return L"";
    return normalize_root(buf);
}

static std::wstring path_parent(const std::wstring& p) {
    size_t k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? L"" : p.substr(0, k);
}

static std::wstring path_name(const std::wstring& p) {
    size_t k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? p : p.substr(k + 1);
}

static bool same_path_ci(const std::wstring& a, const std::wstring& b) {
    return lower_wide(normalize_root(a)) == lower_wide(normalize_root(b));
}

static int desktop_source_kind(const std::wstring& path,
                               const std::wstring& userRoot,
                               const std::wstring& publicRoot) {
    std::wstring parent = path_parent(normalize_path(path));
    if (!userRoot.empty() && same_path_ci(parent, userRoot)) return 1;
    if (!publicRoot.empty() && same_path_ci(parent, publicRoot)) return 2;
    return 0;
}

static std::wstring unique_destination(const std::wstring& dest, bool isDir) {
    if (GetFileAttributesW(dest.c_str()) == INVALID_FILE_ATTRIBUTES) return dest;
    std::wstring folder = path_parent(dest);
    std::wstring name = path_name(dest);
    std::wstring base = name, ext;
    if (!isDir) {
        size_t dot = name.rfind(L'.');
        if (dot != std::wstring::npos && dot > 0) {
            base = name.substr(0, dot);
            ext = name.substr(dot);
        }
    }
    for (int n = 2; n < 10000; ++n) {
        std::wstring cand = folder + L"\\" + base + L" (" + std::to_wstring(n) + L")" + ext;
        if (GetFileAttributesW(cand.c_str()) == INVALID_FILE_ATTRIBUTES) return cand;
    }
    return L"";
}

static bool move_path(const std::wstring& src, const std::wstring& dest) {
    if (MoveFileExW(src.c_str(), dest.c_str(),
                    MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH)) return true;
    // Same-volume moves are the common case. If desktop and library live on
    // different volumes (redirected Desktop), let the shell perform the copy.
    if (GetLastError() != ERROR_NOT_SAME_DEVICE) return false;
    std::wstring from = src;
    from.push_back(L'\0');
    from.push_back(L'\0');
    std::wstring to = dest;
    to.push_back(L'\0');
    to.push_back(L'\0');
    SHFILEOPSTRUCTW fo{};
    fo.wFunc = FO_MOVE;
    fo.pFrom = from.c_str();
    fo.pTo = to.c_str();
    fo.fFlags = FOF_NO_UI | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    return SHFileOperationW(&fo) == 0 && !fo.fAnyOperationsAborted;
}

static std::wstring keep_key(const std::wstring& path) {
    return lower_wide(normalize_path(path));
}

static bool keep_has(const AppConfig& cfg, const std::wstring& path) {
    std::wstring key = keep_key(path);
    if (key.empty()) return false;
    for (const auto& p : cfg.keep_on_desktop)
        if (keep_key(desk::utf8_to_wide(p)) == key) return true;
    return false;
}

static void keep_add(AppConfig& cfg, const std::wstring& path) {
    std::wstring p = normalize_path(path);
    if (p.empty() || keep_has(cfg, p)) return;
    cfg.keep_on_desktop.push_back(desk::wide_to_utf8(p));
}

static void keep_remove(AppConfig& cfg, const std::wstring& path) {
    std::wstring key = keep_key(path);
    if (key.empty()) return;
    cfg.keep_on_desktop.erase(
        std::remove_if(cfg.keep_on_desktop.begin(), cfg.keep_on_desktop.end(),
            [&](const std::string& p) {
                return keep_key(desk::utf8_to_wide(p)) == key;
            }),
        cfg.keep_on_desktop.end());
}

// Send shortcuts that no rule understands back to where they came from. They are
// recognised by nothing, so the frame can only draw a generic picture for them.
// Only the catch-all group is cleaned: a shortcut that sits in a content group
// got there by a rule that did understand it.
static int release_unrecognized_shortcuts(AppConfig& cfg, const std::wstring& userRoot,
                                          const std::wstring& publicRoot) {
    (void)publicRoot;
    int fallback = fallback_group_index(cfg);
    if (fallback < 0 || fallback >= (int)cfg.groups.size()) return 0;
    int released = 0;
    DeskGroup& g = cfg.groups[fallback];
    for (size_t i = 0; i < g.items.size();) {
            std::wstring src = normalize_path(desk::utf8_to_wide(g.items[i].path));
            std::wstring origin = normalize_path(desk::utf8_to_wide(g.items[i].origin));
            if (src.empty() || origin.empty() || !is_unrecognized_shortcut(src, cfg)) { ++i; continue; }
            if (GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES ||
                desktop_source_kind(src, userRoot, special_folder(CSIDL_COMMON_DESKTOPDIRECTORY))) {
                ++i;   // already on a desktop, or gone
                continue;
            }
            std::wstring target = origin;
            std::wstring parent = path_parent(target);
            if (parent.empty() || GetFileAttributesW(parent.c_str()) == INVALID_FILE_ATTRIBUTES) {
                if (userRoot.empty()) { ++i; continue; }
                target = userRoot + L"\\" + path_name(src);
            }
            target = unique_destination(target, false);
            if (target.empty() || !move_path(src, target)) { ++i; continue; }
            g.items.erase(g.items.begin() + i);
            keep_add(cfg, target);
            ++released;
    }
    return released;
}

void move_desktop_items_to_library(AppConfig& cfg, DesktopMoveResult& result,
                                   const std::wstring& userDesktop,
                                   const std::wstring& publicDesktop,
                                   const std::wstring& libraryRoot,
                                   bool honor_keep) {
    result = DesktopMoveResult{};
    const std::wstring userRoot = normalize_root(userDesktop.empty() ? special_folder(CSIDL_DESKTOP) : userDesktop);
    const std::wstring publicRoot = normalize_root(publicDesktop.empty() ? special_folder(CSIDL_COMMON_DESKTOPDIRECTORY) : publicDesktop);
    const std::wstring lib = normalize_root(libraryRoot.empty() ? library_dir() : libraryRoot);
    if (userRoot.empty() && publicRoot.empty()) return;

    bool changed = false;
    if (!honor_keep && !cfg.keep_on_desktop.empty()) {
        // The user explicitly asked to collect the desktop: ignored files are
        // eligible again.
        cfg.keep_on_desktop.clear();
        changed = true;
    }

    // Shortcuts nobody recognises are not collected: give back the ones that an
    // older version already swallowed into "其他文件" (and keep them out of the
    // next sweep as well). Only on an explicit collect, never on auto-startup.
    if (!honor_keep) {
        int released = release_unrecognized_shortcuts(cfg, userRoot, publicRoot);
        if (released > 0) {
            result.released = released;
            changed = true;
        }
    }

    // Phase 1: move desktop paths that already exist in the frames.
    std::map<std::wstring, std::vector<DeskItem*>> byPath;
    for (auto& g : cfg.groups) {
        for (auto& it : g.items) {
            if (it.path.empty()) continue;
            std::wstring p = normalize_path(desk::utf8_to_wide(it.path));
            if (!p.empty()) byPath[lower_wide(p)].push_back(&it);
        }
    }

    for (auto& kv : byPath) {
        DeskItem* first = kv.second.empty() ? nullptr : kv.second.front();
        if (!first) continue;
        std::wstring src = normalize_path(desk::utf8_to_wide(first->path));
        int kind = desktop_source_kind(src, userRoot, publicRoot);
        if (!kind) continue;
        DWORD attr = GetFileAttributesW(src.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) continue;
        bool isDir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
        std::wstring destDir = lib + (kind == 2 ? L"\\Public" : L"\\User");
        SHCreateDirectoryExW(nullptr, destDir.c_str(), nullptr);
        std::wstring dest = unique_destination(destDir + L"\\" + path_name(src), isDir);
        if (dest.empty() || !move_path(src, dest)) {
            ++result.failed;
            result.failedPaths.push_back(src);
            continue;
        }
        for (DeskItem* it : kv.second) {
            if (it->origin.empty()) it->origin = desk::wide_to_utf8(src);
            it->path = desk::wide_to_utf8(dest);
        }
        keep_remove(cfg, src);
        ++result.moved;
        changed = true;
    }

    // Phase 2: any desktop entries that were never seen before become new
    // frame items as well, so "all desktop items are in the app" stays true.
    std::vector<std::wstring> entries;
    if (!userRoot.empty()) {
        auto v = desk::enum_desktop_files_in(userRoot);
        entries.insert(entries.end(), v.begin(), v.end());
    }
    if (!publicRoot.empty()) {
        auto v = desk::enum_desktop_files_in(publicRoot);
        entries.insert(entries.end(), v.begin(), v.end());
    }
    std::sort(entries.begin(), entries.end(), [](const std::wstring& a, const std::wstring& b) {
        std::wstring da = lower_wide(desk::display_name(a));
        std::wstring db = lower_wide(desk::display_name(b));
        return da != db ? da < db : lower_wide(a) < lower_wide(b);
    });

    std::set<std::wstring> known;
    for (const auto& g : cfg.groups)
        for (const auto& it : g.items) {
            if (it.path.empty()) continue;
            std::wstring p = normalize_path(desk::utf8_to_wide(it.path));
            if (!p.empty()) known.insert(lower_wide(p));
        }

    for (const auto& entry : entries) {
        std::wstring src = normalize_path(entry);
        std::wstring key = lower_wide(src);
        if (known.count(key)) continue;
        if (honor_keep && keep_has(cfg, src)) continue;
        // Unrecognised shortcuts stay on the desktop; only files the rules
        // actually understand are worth collecting.
        if (is_unrecognized_shortcut(src, cfg)) continue;
        int kind = desktop_source_kind(src, userRoot, publicRoot);
        if (!kind) continue;
        DWORD attr = GetFileAttributesW(src.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) continue;
        bool isDir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
        std::wstring destDir = lib + (kind == 2 ? L"\\Public" : L"\\User");
        SHCreateDirectoryExW(nullptr, destDir.c_str(), nullptr);
        std::wstring dest = unique_destination(destDir + L"\\" + path_name(src), isDir);
        bool moved = !dest.empty() && move_path(src, dest);
        DeskItem di;
        if (moved) {
            di.path = desk::wide_to_utf8(dest);
            di.origin = desk::wide_to_utf8(src);
            known.insert(lower_wide(dest));
        } else {
            di.path = desk::wide_to_utf8(src);
            ++result.failed;
            result.failedPaths.push_back(src);
        }
        known.insert(key);
        if (moved) keep_remove(cfg, src);
        int g = classify_path(desk::utf8_to_wide(di.path), cfg);
        if (g < 0 || g >= (int)cfg.groups.size()) g = fallback_group_index(cfg);
        if (g < 0 || g >= (int)cfg.groups.size()) g = 0;
        if (cfg.groups.empty()) continue;
        cfg.groups[g].items.push_back(std::move(di));
        ++result.added;
        if (moved) ++result.moved;
        changed = true;
    }

    if (changed) {
        save_config(cfg);
        if (!userRoot.empty()) SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, userRoot.c_str(), nullptr);
        if (!publicRoot.empty()) SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, publicRoot.c_str(), nullptr);
    }
}

void restore_library_items(AppConfig& cfg, DesktopRestoreResult& result,
                           const std::wstring& userDesktop,
                           const std::wstring& publicDesktop,
                           const std::wstring& libraryRoot) {
    (void)libraryRoot;
    result = DesktopRestoreResult{};
    const std::wstring userRoot = normalize_root(userDesktop.empty() ? special_folder(CSIDL_DESKTOP) : userDesktop);
    const std::wstring publicRoot = normalize_root(publicDesktop.empty() ? special_folder(CSIDL_COMMON_DESKTOPDIRECTORY) : publicDesktop);
    bool changed = false;

    for (auto& g : cfg.groups) {
        for (size_t i = 0; i < g.items.size();) {
            DeskItem& it = g.items[i];
            if (it.origin.empty()) { ++i; continue; }
            std::wstring src = normalize_path(desk::utf8_to_wide(it.path));
            if (src.empty() || GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES) {
                ++result.failed;
                result.failedPaths.push_back(src);
                ++i;
                continue;
            }
            DWORD attr = GetFileAttributesW(src.c_str());
            bool isDir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
            std::wstring target = normalize_path(desk::utf8_to_wide(it.origin));
            std::wstring parent = path_parent(target);
            if (target.empty() || parent.empty() ||
                GetFileAttributesW(parent.c_str()) == INVALID_FILE_ATTRIBUTES) {
                if (userRoot.empty()) {
                    ++result.failed;
                    result.failedPaths.push_back(src);
                    ++i;
                    continue;
                }
                target = userRoot + L"\\" + path_name(target.empty() ? src : target);
            }
            target = unique_destination(target, isDir);
            if (target.empty() || !move_path(src, target)) {
                ++result.failed;
                result.failedPaths.push_back(src);
                ++i;
                continue;
            }
            g.items.erase(g.items.begin() + i);
            keep_add(cfg, target);
            ++result.restored;
            changed = true;
        }
    }

    if (changed) {
        // Keep the desktop visible: restored files are explicitly meant to be
        // on the desktop, and the app's own hide-icon option must not make them
        // look as if they disappeared.
        save_config(cfg);
        if (!userRoot.empty()) SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, userRoot.c_str(), nullptr);
        if (!publicRoot.empty()) SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, publicRoot.c_str(), nullptr);
    }
}

// ---------------------------------------------------------------------------
// Single-item move-in / move-out / rename operations used by the frame UI.
bool is_desktop_top_level_path(const std::wstring& path) {
    std::wstring p = normalize_path(path);
    if (p.empty()) return false;
    return desktop_source_kind(p, special_folder(CSIDL_DESKTOP),
                               special_folder(CSIDL_COMMON_DESKTOPDIRECTORY)) != 0;
}

bool move_desktop_path_to_library(AppConfig& cfg, const std::wstring& source,
                                  std::wstring& outPath, std::wstring& outOrigin) {
    outPath.clear();
    outOrigin.clear();
    std::wstring src = normalize_path(source);
    if (src.empty()) return false;
    const std::wstring userRoot = special_folder(CSIDL_DESKTOP);
    const std::wstring publicRoot = special_folder(CSIDL_COMMON_DESKTOPDIRECTORY);
    int kind = desktop_source_kind(src, userRoot, publicRoot);
    if (!kind) return false;
    DWORD attr = GetFileAttributesW(src.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) return false;
    bool isDir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    std::wstring lib = normalize_root(library_dir());
    std::wstring destDir = lib + (kind == 2 ? L"\\Public" : L"\\User");
    SHCreateDirectoryExW(nullptr, destDir.c_str(), nullptr);
    std::wstring dest = unique_destination(destDir + L"\\" + path_name(src), isDir);
    if (dest.empty() || !move_path(src, dest)) return false;
    outPath = dest;
    outOrigin = src;
    keep_remove(cfg, src);
    SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, path_parent(src).c_str(), nullptr);
    return true;
}

bool move_item_to_desktop(AppConfig& cfg, DeskItem& item,
                          std::wstring& outPath, std::wstring& error) {
    outPath.clear();
    error.clear();
    if (item.origin.empty()) {
        error = L"这个项目没有可还原的原桌面位置";
        return false;
    }
    std::wstring src = normalize_path(desk::utf8_to_wide(item.path));
    if (src.empty() || GetFileAttributesW(src.c_str()) == INVALID_FILE_ATTRIBUTES) {
        error = L"文件不存在，可能已经被移动或删除";
        return false;
    }
    DWORD attr = GetFileAttributesW(src.c_str());
    bool isDir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    std::wstring target = normalize_path(desk::utf8_to_wide(item.origin));
    std::wstring parent = path_parent(target);
    if (target.empty() || parent.empty() ||
        GetFileAttributesW(parent.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::wstring userRoot = special_folder(CSIDL_DESKTOP);
        if (userRoot.empty()) {
            error = L"找不到桌面文件夹";
            return false;
        }
        target = userRoot + L"\\" + path_name(target.empty() ? src : target);
    }
    if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) {
        // The old name may have been reused. Never overwrite it.
        target = unique_destination(target, isDir);
        if (target.empty()) {
            error = L"无法生成不冲突的文件名";
            return false;
        }
    }
    if (!move_path(src, target)) {
        error = L"移回桌面失败（错误 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }
    item.path = desk::wide_to_utf8(target);
    item.origin.clear();
    keep_add(cfg, target);
    keep_remove(cfg, src);
    outPath = target;
    SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, path_parent(target).c_str(), nullptr);
    return true;
}

static bool valid_file_name(const std::wstring& name, std::wstring& error) {
    if (name.empty()) { error = L"名称不能为空"; return false; }
    if (name == L"." || name == L"..") { error = L"名称无效"; return false; }
    if (name.front() == L' ' || name.back() == L' ' || name.back() == L'.') {
        error = L"名称不能以空格开头，也不能以空格或点结尾";
        return false;
    }
    for (wchar_t c : name) {
        if (c < 32 || wcschr(L"<>:\"/\\|?*", c)) {
            error = L"名称包含 Windows 不允许的字符";
            return false;
        }
    }
    return true;
}

bool rename_item(AppConfig& cfg, DeskItem& item, const std::wstring& newLabel,
                 std::wstring& error) {
    error.clear();
    std::wstring oldPath = normalize_path(desk::utf8_to_wide(item.path));
    if (oldPath.empty() || GetFileAttributesW(oldPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        error = L"文件不存在，无法重命名";
        return false;
    }
    DWORD attr = GetFileAttributesW(oldPath.c_str());
    bool isDir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    std::wstring label = newLabel;
    if (!isDir) {
        std::wstring ext = path_extension(oldPath);
        if (!ext.empty()) {
            bool hideExt = ext == L"lnk" || ext == L"url" || ext == L"exe" ||
                           ext == L"bat" || ext == L"cmd";
            if (hideExt) {
                std::wstring suffix = L"." + ext;
                std::wstring lowLabel = lower_wide(label);
                bool hasExt = lowLabel.size() >= suffix.size() &&
                    lowLabel.compare(lowLabel.size() - suffix.size(), suffix.size(), suffix) == 0;
                if (!hasExt) label += suffix;
            }
        }
    }
    if (!valid_file_name(label, error)) return false;
    std::wstring parent = path_parent(oldPath);
    std::wstring target = parent + L"\\" + label;
    if (lower_wide(target) == lower_wide(oldPath)) {
        if (target == oldPath) return true;
        // Case-only rename needs a temporary name on Windows.
        std::wstring tmp = unique_destination(parent + L"\\" + label + L".__xiaou_tmp", isDir);
        if (tmp.empty() || !move_path(oldPath, tmp)) {
            error = L"重命名失败（错误 " + std::to_wstring(GetLastError()) + L"）";
            return false;
        }
        if (!move_path(tmp, target)) {
            DWORD e = GetLastError();
            move_path(tmp, oldPath);
            error = L"重命名失败（错误 " + std::to_wstring(e) + L"）";
            return false;
        }
    } else {
        if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) {
            error = L"同名文件已存在";
            return false;
        }
        if (!move_path(oldPath, target)) {
            error = L"重命名失败（错误 " + std::to_wstring(GetLastError()) + L"）";
            return false;
        }
    }

    bool wasKept = keep_has(cfg, oldPath);
    keep_remove(cfg, oldPath);
    if (wasKept) keep_add(cfg, target);
    item.path = desk::wide_to_utf8(target);
    if (!item.origin.empty()) {
        std::wstring op = normalize_path(desk::utf8_to_wide(item.origin));
        std::wstring opParent = path_parent(op);
        if (!opParent.empty())
            item.origin = desk::wide_to_utf8(opParent + L"\\" + path_name(target));
    }
    SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, parent.c_str(), nullptr);
    return true;
}

// ---------------------------------------------------------------------------
// Optional OpenAI-compatible classifier. Only called for items that no local
// rule matched; any network/parse failure falls back silently to the fallback
// group.
std::vector<std::string> ai_classify(const std::vector<std::wstring>& names,
                                     const std::vector<std::string>& groupNames,
                                     const AiSettings& ai) {
    std::vector<std::string> out(names.size());
    if (!ai.enabled || ai.api_key.empty() || ai.endpoint.empty() ||
        names.empty() || groupNames.empty()) return out;

    std::wstring url = desk::utf8_to_wide(ai.endpoint);
    URL_COMPONENTSW uc{}; uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{}, path[1024]{};
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return out;
    BOOL https = uc.nScheme == INTERNET_SCHEME_HTTPS;
    INTERNET_PORT port = uc.nPort ? uc.nPort : (https ? 443 : 80);

    std::string groups = "[";
    for (size_t i = 0; i < groupNames.size(); ++i) {
        if (i) groups += ", ";
        groups += json_escape(groupNames[i]);
    }
    groups += "]";
    std::string items;
    for (size_t i = 0; i < names.size(); ++i)
        items += std::to_string(i + 1) + ". " + desk::wide_to_utf8(names[i]) + "\n";
    std::string sys = "You classify Windows desktop items. Reply ONLY with a JSON array of "
                      "group names, exactly one per item, in the same order. Allowed groups: " + groups;
    std::string body = "{\"model\": " + json_escape(ai.model) + ", \"temperature\": 0, "
                       "\"messages\": [{\"role\": \"system\", \"content\": " + json_escape(sys) +
                       "}, {\"role\": \"user\", \"content\": " + json_escape(items) + "}]}";

    HINTERNET s = WinHttpOpen(L"XiaoUDesk/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return out;
    WinHttpSetTimeouts(s, ai.timeout_ms, ai.timeout_ms, ai.timeout_ms, ai.timeout_ms);
    HINTERNET c = WinHttpConnect(s, host, port, 0);
    std::wstring reqPath = path[0] ? path : L"/";
    HINTERNET r = c ? WinHttpOpenRequest(c, L"POST", reqPath.c_str(), nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                        https ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (r) {
        std::wstring auth = L"Authorization: Bearer " + desk::utf8_to_wide(ai.api_key);
        WinHttpAddRequestHeaders(r, auth.c_str(), (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD);
        WinHttpAddRequestHeaders(r, L"Content-Type: application/json", (DWORD)-1L,
                                WINHTTP_ADDREQ_FLAG_ADD);
        BOOL sent = WinHttpSendRequest(r, WINHTTP_NO_REQUEST_DATA, 0,
                                       (LPVOID)body.data(), (DWORD)body.size(),
                                       (DWORD)body.size(), 0);
        if (sent && WinHttpReceiveResponse(r, nullptr)) {
            std::string resp;
            DWORD avail = 0, got = 0;
            while (WinHttpQueryDataAvailable(r, &avail) && avail > 0 && resp.size() < 512 * 1024) {
                std::string chunk(avail, '\0');
                if (!WinHttpReadData(r, chunk.data(), avail, &got) || got == 0) break;
                resp.append(chunk.data(), got);
                avail = 0;
            }
            try {
                Json root = JsonParser(resp).parse();
                std::string content = root.at("choices").arr.at(0)
                                          .at("message").at("content").as_string();
                size_t a = content.find('[');
                size_t b = content.rfind(']');
                if (a != std::string::npos && b != std::string::npos && b > a) {
                    Json arr = JsonParser(content.substr(a, b - a + 1)).parse();
                    for (size_t i = 0; i < names.size() && i < arr.arr.size(); ++i) {
                        std::string guess = arr.arr[i].as_string();
                        for (const auto& gn : groupNames)
                            if (gn == guess || guess.find(gn) != std::string::npos) {
                                out[i] = gn; break;
                            }
                    }
                }
            } catch (...) {}
        }
        WinHttpCloseHandle(r);
    }
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return out;
}

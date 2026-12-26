#include "config.hpp"
#include "desktop.hpp"
#include <fstream>
#include <algorithm>
#include <shlobj.h>
#include <sstream>
#include <cctype>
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

AppConfig default_config() {
    AppConfig c;
    auto add = [&](const char* name, std::vector<std::string> kw) {
        DeskGroup g;
        g.name = name;
        g.keywords = std::move(kw);
        c.groups.push_back(std::move(g));
    };
    add("游戏", {
        "steam", "steamapps", "rungameid", "epic games", "epicgames", "battle.net",
        "battlenet", "暴雪", "战网", "origin", "uplay", "ubisoft connect", "育碧",
        "gog galaxy", "wegame", "腾讯游戏", "网易游戏", "米哈游", "hoyoverse",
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
        "xbox", "playstation", "nintendo" });
    add("聊天社交", {
        "微信", "wechat", "企业微信", "wework", "qq", "tim", "钉钉", "dingtalk",
        "飞书", "feishu", "lark", "腾讯会议", "wemeet", "zoom", "microsoft teams",
        "slack", "discord", "telegram", "skype", "whatsapp", "line", "messenger",
        "微博", "weibo", "小红书", "知乎", "zhihu", "贴吧", "陌陌", "探探",
        "soul", "qq邮箱", "网易邮箱", "foxmail", "outlook", "邮件", "thunderbird",
        "聊天", "社交", "通讯", "会议", "im" });
    add("办公文档", {
        "wps", "金山办公", "kingsoft", "office", "word", "excel", "powerpoint",
        "onenote", "腾讯文档", "docs.qq", "石墨文档", "飞书文档", "notion",
        "obsidian", "语雀", "印象笔记", "evernote", "有道云笔记", "xmind",
        "幕布", "mindmaster", "mindmap", "脑图", "思维导图", "pdf", "acrobat",
        "福昕", "foxit", "万兴pdf", "pdf阅读", "扫描", "ocr", "白描", "百度文库",
        "坚果云", "亿方云", "文档", "表格", "演示", "ppt", "记账", "财务",
        "发票", "合同", "简历", "办公" });
    add("设计创作", {
        "photoshop", "illustrator", "premiere", "after effects", "audition",
        "lightroom", "indesign", "adobe", "autocad", "autodesk", "3ds max",
        "3dmax", "maya", "blender", "cinema 4d", "c4d", "zbrush", "sketchup",
        "rhino", "solidworks", "fusion 360", "revit", "figma", "sketch",
        "axure", "墨刀", "即时设计", "mastergo", "蓝湖", "剪映", "capcut",
        "必剪", "达芬奇", "davinci", "blackmagic", "万兴喵影", "filmora",
        "会声会影", "coreldraw", "corel", "canva", "可画", "稿定设计",
        "创客贴", "美图秀秀", "krita", "inkscape", "procreate", "creality",
        "设计", "建模", "渲染", "剪辑", "绘图", "手绘", "画板", "矢量", "建模" });
    add("开发工具", {
        "visual studio", "vscode", "vs code", "pycharm", "intellij", "webstorm",
        "jetbrains", "android studio", "xcode", "python", "git", "github",
        "gitlab", "sourcetree", "docker", "kubernetes", "node", "npm", "yarn",
        "postman", "apifox", "fiddler", "charles", "wireshark", "terminal",
        "powershell", "cmder", "windows terminal", "sublime", "atom", "vim",
        "neovim", "eclipse", "qt creator", "arduino", "unity", "unreal",
        "虚幻", "hbuilder", "微信开发者工具", "开发者", "navicat", "dbeaver",
        "datagrip", "mongodb", "redis", "mysql", "数据库", "xshell", "putty",
        "winscp", "finalshell", "宝塔", "jenkins", "编译", "sdk", "开发",
        "api", "debug", "localhost" });
    add("影音娱乐", {
        "bilibili", "哔哩哔哩", "b站", "爱奇艺", "iqiyi", "腾讯视频", "优酷",
        "youku", "芒果tv", "mgtv", "搜狐视频", "抖音", "douyin", "快手",
        "斗鱼", "虎牙", "直播", "网易云音乐", "qq音乐", "酷狗", "酷我",
        "汽水音乐", "spotify", "apple music", "喜马拉雅", "蜻蜓fm", "播客",
        "podcast", "猫耳", "番茄小说", "起点", "小说", "漫画", "potplayer",
        "vlc", "mpv", "kmplayer", "完美解码", "播放器", "视频", "音乐",
        "影视", "网盘", "百度网盘", "阿里云盘", "夸克", "123云盘", "迅雷",
        "thunder", "qbittorrent", "netflix", "youtube", "obs studio" });
    add("系统工具", {
        "bandizip", "7-zip", "winrar", "360", "火绒", "huorong", "电脑管家",
        "杀毒", "卫士", "defender", "ccleaner", "dism++", "diskgenius",
        "鲁大师", "cpu-z", "gpu-z", "hwmonitor", "everything", "listary",
        "utools", "powertoys", "驱动", "driver", "清理", "优化", "卸载",
        "注册表", "压缩", "解压缩", "输入法", "搜狗", "微软拼音",
        "百度输入法", "teamviewer", "todesk", "向日葵", "anydesk",
        "vmware", "virtualbox", "沙盒", "系统", "工具", "备份" });
    add("常用软件", {});   // fallback group
    c.frames.clear();
    c.settings.hide_native_icons = true;
    c.initialized = true;
    return c;
}

static int group_index_by_name(const AppConfig& cfg, const std::wstring& name) {
    std::string n = desk::wide_to_utf8(name);
    for (size_t i = 0; i < cfg.groups.size(); ++i)
        if (cfg.groups[i].name == n) return (int)i;
    return -1;
}

int classify_group(const std::wstring& displayName, const std::wstring& evidence,
                   const AppConfig& cfg) {
    std::wstring low = lower_wide(evidence.empty() ? displayName : evidence);
    int fallback = -1;
    for (size_t gi = 0; gi < cfg.groups.size(); ++gi)
        if (cfg.groups[gi].keywords.empty() && fallback < 0) fallback = (int)gi;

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
        if (g >= 0) return g;
    }

    // Longest keyword wins, so "visual studio" beats "studio" and
    // "microsoft teams" does not get mistaken for a generic tool.
    int best = -1; size_t bestLen = 0;
    for (size_t gi = 0; gi < cfg.groups.size(); ++gi) {
        for (const auto& kw : cfg.groups[gi].keywords) {
            if (kw.empty()) continue;
            std::wstring k = lower_wide(desk::utf8_to_wide(kw));
            if (k.size() < bestLen) continue;
            if (low.find(k) == std::wstring::npos) continue;
            if (k.size() <= bestLen) continue;
            bestLen = k.size(); best = (int)gi;
        }
    }
    if (best >= 0) return best;
    return fallback >= 0 ? fallback : (cfg.groups.empty() ? -1 : 0);
}

// Older config files only had 5 groups. Append new built-in groups and
// refresh built-in keyword lists, keeping all user items and tab indices.
static void migrate_groups(AppConfig& cfg) {
    AppConfig def = default_config();
    for (const auto& dg : def.groups) {
        bool found = false;
        for (auto& g : cfg.groups) {
            if (g.name == dg.name) {
                found = true;
                if (!dg.keywords.empty()) g.keywords = dg.keywords;
                break;
            }
        }
        if (!found) cfg.groups.push_back(dg);
    }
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
        cfg.settings.frame_scale = std::clamp(st.at("frame_scale").as_int(100), 70, 130);
        cfg.settings.desktop_only = st.at("desktop_only").as_bool(true);
        cfg.settings.snap_enabled = st.at("snap_enabled").as_bool(true);
        cfg.settings.animations = st.at("animations").as_bool(true);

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
    if (cfg.initialized) migrate_groups(cfg);
    return cfg;
}

void save_config(const AppConfig& cfg) {
    std::ostringstream ss;
    ss << "{\n  \"initialized\": " << (cfg.initialized ? "true" : "false") << ",\n";
    ss << "  \"settings\": {\"hide_native_icons\": "
       << (cfg.settings.hide_native_icons ? "true" : "false")
       << ", \"auto_start\": " << (cfg.settings.auto_start ? "true" : "false")
       << ", \"icon_size\": " << cfg.settings.icon_size
       << ", \"frame_scale\": " << cfg.settings.frame_scale
       << ", \"desktop_only\": " << (cfg.settings.desktop_only ? "true" : "false")
       << ", \"snap_enabled\": " << (cfg.settings.snap_enabled ? "true" : "false")
       << ", \"animations\": " << (cfg.settings.animations ? "true" : "false") << "},\n";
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

// ---------------------------------------------------------------------------
// Optional OpenAI-compatible classifier. Only called for items that no local
// rule matched; any network/parse failure falls back silently to "常用软件".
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
    std::string sys = "You classify Windows desktop shortcuts. Reply ONLY with a JSON array of "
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

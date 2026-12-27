# XiaoU Desk 技术交接说明

- 交付版本：**v1.3.3**
- 交付日期：2026-12-27
- 源码仓库：<https://github.com/XiaoUL/XiaoU-Desk>
- 最新 Release：<https://github.com/XiaoUL/XiaoU-Desk/releases/tag/v1.3.3>
- 许可证：MIT
- 技术栈：C++17 / Win32 API / GDI+ / 原生 Win32 安装器

> 这是一份给接手开发、测试和发布人员的交接文档。当前用户的数据不在 Git 仓库里，详见「本机数据」和「重要提醒」。

---

## 0. 最快的三种交付方式

### A. 只把软件交给使用者
直接发安装包：

`C:\Users\Administrator\WorkBuddy\2026-12-26-16-46-22\DesktopButler-Native\XiaoUDesk-Setup.exe`

或发 GitHub Release 链接：

<https://github.com/XiaoUL/XiaoU-Desk/releases/tag/v1.3.3>

### B. 交给技术人员源码
```bash
git clone https://github.com/XiaoUL/XiaoU-Desk.git
cd XiaoU-Desk
```

### C. 一次性拿走全部（源码 + 安装包 + 说明）
使用本次生成的交接压缩包：

- `C:\Users\Administrator\WorkBuddy\2026-12-26-16-46-22\XiaoU-Desk-Handover-v1.3.3.zip`
- F 盘副本：`F:\XiaoU-Desk-Handover-v1.3.3.zip`

压缩包里包含源码、构建脚本、GitHub Actions 配置、安装器、便携版 exe 和本说明；**不包含**当前用户个人配置、API Key、Library 里的真实文件，也没有 `.git` 历史。

---

## 1. 本机的东西都在哪

以下路径仅适用于当前这台机器。

| 内容 | 路径 |
| --- | --- |
| 本地源码工程 | `C:\Users\Administrator\WorkBuddy\2026-12-26-16-46-22\DesktopButler-Native` |
| F 盘镜像 | `F:\桌面整理` |
| 安装版程序 | `%LOCALAPPDATA%\XiaoU Desk\XiaoUDesk.exe` |
| 安装版卸载器 | `%LOCALAPPDATA%\XiaoU Desk\uninstall.exe` |
| 便携版 exe | 工程根目录 `XiaoUDesk.exe` |
| 安装包 | 工程根目录 `XiaoUDesk-Setup.exe` |
| 用户配置 | `%APPDATA%\DesktopButler-Native\config-v3.json` |
| 用户配置备份 | `%APPDATA%\DesktopButler-Native\config-v3.backup-v1.3.3.json` 等 |
| 真实收纳库 | `%LOCALAPPDATA%\DesktopButler-Native\Library\User` 和 `Library\Public` |
| 当前交接包 | `C:\Users\Administrator\WorkBuddy\2026-12-26-16-46-22\XiaoU-Desk-Handover-v1.3.3.zip`（F 盘副本：`F:\XiaoU-Desk-Handover-v1.3.3.zip`） |

当前机器状态：

- 安装版 **v1.3.3** 正在运行。
- 当前配置：**214 个真实项目**，一个收纳框，六个标签。
- 收纳库里共有 214 个文件/文件夹：User 174 个、Public 40 个。
- 当前真实桌面为空，Windows 原生桌面图标处于隐藏状态。
- 当前用户配置和收纳库是**真实用户数据**，交接源码时不要删，也不要覆盖。

`F:\桌面整理` 是工程目录的镜像，不包含 `.git`。以后用 `robocopy /MIR` 同步时，额外放进 F 盘该目录的文件会被清掉。

---

## 2. 功能清单（v1.3.3）

- 桌面整理框：独立分层窗口、逐像素 Alpha、亚克力玻璃、圆角、阴影。
- **真实移动**：桌面上的快捷方式、程序、文件夹、文档、图片等会实际移动到 `Library\User` / `Library\Public`，不是只隐藏。
- 默认六个分类：聊天、游戏、文件夹、文档、图片、其他文件；可自定义、导入/导出 JSON 规则。
- 默认一个多标签框（最多显示六个标签）；可拆框、合并、拖拽排序、调整列数/行数。
- 多选、框选、Ctrl/Shift 选择、原生 Shell 右键菜单、F2 重命名。
- 移出到桌面会保留 origin，并写入 `keep_on_desktop`，启动自动收纳不会再抓回来。
- 图片文件显示 Windows Shell 缩略图预览；失败回退普通图标。
- 桌面空白右键「XiaoU Desk」子菜单：打开、设置、收纳、打开收纳库、全部移出。
- 收纳框空白右键「在框内新建」：新建文件夹、新建文本文档。
- 框内拖拽插入/让位动画；真实桌面双击空白同时切换收纳框和桌面图标。
- 双击桌面图标/框内图标只打开，不误触纯净模式。
- 单实例；显式命令 `/settings`、`/collect`、`/library`、`/restore` 会复用已运行实例。

---

## 3. 用户操作手册

### 3.1 安装 / 升级 / 卸载

- 安装：双击 `XiaoUDesk-Setup.exe`。
  - 安装到 `%LOCALAPPDATA%\XiaoU Desk`，当前用户即可安装，不需要管理员权限。
  - 是否创建桌面快捷方式由安装界面勾选；升级时该项会禁用/不重复创建。
- 升级：直接运行新版本安装包。
  - 安装器读取已装版本；升级保留配置和 Library。
- 卸载：设置 → 应用 → XiaoU Desk，或运行 `%LOCALAPPDATA%\XiaoU Desk\uninstall.exe`。
  - 卸载会清理程序文件和桌面右键菜单，**保留配置和 Library**。
- 便携测试：
  - 在 `XiaoUDesk.exe` 同目录放一个 `portable.txt`；
  - 配置写到 `data\config-v3.json`，Library 写到 `data\Library`；
  - 做兼容/回归测试优先用便携模式，避免碰当前用户的 214 个真实项目。

### 3.2 日常操作

| 操作 | 作用 |
| --- | --- |
| 启动软件 | 显示收纳框；默认会自动把桌面项目收进收纳库 |
| 双击框内图标 / 桌面图标 | 只打开文件/程序/文件夹，不会切换纯净模式 |
| 双击真正空白的桌面 / `Ctrl+Shift+D` | 同时隐藏或显示收纳框和 Windows 原生桌面图标 |
| 右键框内空白 | 打开框菜单；含「移入图标」「在框内新建」「自动排列」等 |
| 右键框内空白 → 在框内新建 → 文件夹/文本文档 | 在收纳库当前分类新建项目，并立即弹出改名框 |
| 右键框内空白 → 在框内新建（注意） | 上方 Windows 自带的「新建(W)」仍会新建到真实桌面，不是收纳框 |
| 框内拖图标 | 拖到已有图标上会插入并让其他图标滑动让位；拖到空位直接滑入 |
| 框内拖到桌面空白 | 整批移出到真实桌面，按落点摆放，并写入保留列表 |
| 右键框内图标 | Windows 原生菜单 + 重命名/分配/移出/复制路径 |
| 右键桌面空白 | Windows 原生桌面菜单 + XiaoU Desk 子菜单 |
| 托盘图标 | 设置、桌面项目、切换框、新建框、纯净模式、退出 |
| 设置中心 | 外观、分类规则、常规、赞助支持、关于、创作者 |

### 3.3 新建文件夹/其他

1. 在收纳框内空白处右键。
2. 选 **在框内新建**。
3. 选 **文件夹** 或 **文本文档**。
4. 输入名称，回车。
5. 之后按 `F2` 可以再改名。

新建项：

- 真实创建在 `%LOCALAPPDATA%\DesktopButler-Native\Library\User`；
- 增加 `origin` 指向同名桌面路径，以后拖出可回到桌面；
- 进入当前标签页的分类，而不是自动重新分类；
- 优先放在右键点击的空格；格子被占用则找下一个空位；
- 文本文档创建后可通过 F2 改成 `.md`、`.json`、`.bat` 等扩展名。

### 3.4 收纳框和桌面图标的关系

- 设置「桌面无文件时隐藏系统图标」默认开启。
- 进入纯净模式（双击空白桌面/热键）会隐藏收纳框和桌面的原生图标；退出纯净模式时会强制恢复两者，即使上面这个设置是开启的。
- 收纳库文件被移出到桌面后，桌面图标会自动重新显示。
- 被移出的文件如果进入 `keep_on_desktop`，启动时自动收纳不会重新收走；托盘菜单「桌面项目 → 收纳桌面项目到软件」或显式 `/collect` 会清空保留列表并重新收纳。

---

## 4. 源码结构

| 文件 | 主要职责 |
| --- | --- |
| `src/main.cpp` | 主窗口、收纳框窗口、拖拽/选择、菜单、托盘、纯模式、桌面右键命令、框内新建、插入动画 |
| `src/desktop.cpp` | Shell 图标/缩略图、桌面右键菜单、桌面图标显隐、桌面图标定位、桌面右键注册表、开机自启、Shell 原生菜单 |
| `src/desktop.hpp` | 桌面层接口 |
| `src/config.cpp` | 配置读写、默认分类、分类规则、Library 移动、移出/还原、重命名、单实例相关数据 |
| `src/config.hpp` | 配置/分组/收纳项结构 |
| `src/ui.cpp` / `src/ui.hpp` | 收纳框绘制、GDI+、亚克力、标签、动画、Tile 偏移 |
| `src/settings.cpp` | 设置中心全部页面与规则编辑 |
| `src/xui.cpp` / `src/xui.hpp` | 自绘按钮/控件/滚动条等 |
| `src/json.hpp` | 轻量 JSON 实现 |
| `src/app.rc` / `src/resource.h` | 主程序资源、图标、VERSIONINFO |
| `installer/setup.cpp` | 安装器/卸载器 |
| `installer/setup.rc` | 把 `XiaoUDesk.exe`、ico 作为 RCDATA 嵌入安装器 |
| `installer/build_setup.bat` | 一键构建 app + installer |
| `.github/workflows/build.yml` | GitHub Actions：编译、artifact、推送 tag 时自动 Release |
| `build.bat` | 只构建主程序（app） |
| `rules/xiao-u-desk-rules.example.json` | 分类规则示例 |
| `assets/` | Logo、ICO、SVG |
| `CHANGELOG.md` | 全部版本记录，Release 正文也来自这里 |
| `PUBLISH.md` | GitHub 发布/CI/版本号同步说明 |
| `README.md` | 面向用户的产品说明 |
| `HANDOVER.md` | 本文件 |

几条重要实现位置：

- 桌面右键菜单注册：`desktop.cpp` 的 `register_desktop_context_menu()`。
- 桌面右键命令解析/单实例 IPC：`main.cpp` 的 `parse_launch_action()`、`WM_EXTERNAL_ACTION`。
- 图片缩略图：`desktop.cpp` 的 `is_preview_image()`、`image_thumbnail_icon()`。
- 双击空白切换：`main.cpp` 的 `toggle_pure_mode()`、`frames_at()`、`WM_CHECK_DBL`。
- 框内新建：`main.cpp` 的 `create_new_in_frame()`。
- 框内插入/让位：`main.cpp` 的 `reorder_within_frame()`，UI 偏移在 `ui.cpp`/`ui.hpp` 的 `Tile::offsetX/Y`。
- Library 真实移动：`config.cpp` 的 `move_desktop_items_to_library()`、`move_desktop_path_to_library()`。
- 重命名：`config.cpp` 的 `rename_item()`。

---

## 5. 配置与 Library 数据

### 5.1 配置文件

`%APPDATA%\DesktopButler-Native\config-v3.json`

主要字段：

- `groups`：分类；每项有 `name`、`keywords`、`extensions`、`folders`、`items`。
- `items`：`path`（Library 中真实路径）、`origin`（原桌面路径）、`col`、`row`。
- `frames`：收纳框位置、列数、行数、主题、透明度、标签列表、当前标签。
- `settings`：
  - `hide_native_icons`
  - `auto_start`
  - `icon_size`
  - `frame_scale`
  - `desktop_only`
  - `snap_enabled`
  - `animations`
  - `auto_ingest_desktop`
- `keep_on_desktop`：用户移出到桌面后不再自动收回的路径列表。
- `initialized` / `rules_version`：初始化和规则迁移标记。
- `ai`：可选 AI 分类接口地址/模型/API Key（默认关闭；API Key 明文保存在配置中，不要提交到仓库）。

### 5.2 真实文件

- 用户桌面文件被移动到 `%LOCALAPPDATA%\DesktopButler-Native\Library\User`。
- 公共桌面文件被移动到 `%LOCALAPPDATA%\DesktopButler-Native\Library\Public`。
- `origin` 记录原桌面路径；移出时优先回到 origin。
- 文件夹会连同内容整体移动。
- **不要手动删除/改名 Library 里的文件**，否则配置里的 `path` 会失效。

### 5.3 修改配置前

必须先退出 XiaoU Desk；运行中改配置可能被程序下次保存覆盖。

备份示例（PowerShell）：

```powershell
$cfg = "$env:APPDATA\DesktopButler-Native"
Copy-Item "$cfg\config-v3.json" "$cfg\config-v3.backup-$(Get-Date -Format yyyyMMdd-HHmmss).json"
```

当前机器上已有的备份包括：

- `config-v3.backup-v1.3.3.json`
- `config-v3.backup-v1.3.2.json`
- `config-v3.backup-v1.3.1.json`
- `config-v3.backup-v1.3.0.json`
- `config-v3.backup-v1.2.9.json`
- `config-v3.backup-v1.2.8.json`
- `config-v3.backup-before-v1.3.0.json`
- `config-v3.backup-before-v1.2.8.json`

要备份 Library，直接整体复制 `%LOCALAPPDATA%\DesktopButler-Native\Library`。

---

## 6. 注册表与系统集成

| 位置 | 用途 |
| --- | --- |
| `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\DesktopButler` | 开机自启（设置里的开关） |
| `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\XiaoU Desk` | 控制面板卸载信息 |
| `HKCU\Software\Classes\DesktopBackground\Shell\XiaoUDesk` | 桌面空白右键菜单与子菜单；程序启动时刷新 exe 路径 |
| `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced\HideIcons` | 原生桌面图标显隐；写入前会先通过 Explorer 的 `0x7402` 命令切换 |

- 桌面右键菜单的 5 个命令：`/show`、`/settings`、`/collect`、`/library`、`/restore`。
- 卸载器会删除 `DesktopBackground\Shell\XiaoUDesk` 整棵注册表树。
- 单实例互斥量：`Local\XiaoUDeskSingleInstance`。
- 普通第二次启动仍弹出“已经有一个 XiaoU Desk 在运行了”；只有显式动作参数会静默发给已运行实例。

---

## 7. 构建方法

### 7.1 环境

- Windows 10/11。
- MSYS2 MinGW64：`g++`、`windres`。
- 例：

```powershell
winget install MSYS2.MSYS2
C:\msys64\usr\bin\bash.exe -lc "pacman -S --noconfirm mingw-w64-x86_64-gcc"
```

### 7.2 快捷构建

- 只构建主程序：

```bat
build.bat
```

- 构建主程序 + 安装器：

```bat
installer\build_setup.bat
```

安装器会把刚编译出的 `XiaoUDesk.exe` 和 ico 作为 RCDATA 嵌入自身。**修改主程序后必须重新运行 `installer\build_setup.bat`**，否则新安装器里还是旧的 payload。

### 7.3 手动命令

```bat
set PATH=C:\msys64\mingw64\bin;%PATH%
cd /d <工程目录>

windres -i src\app.rc -o src\app_res.o --include-dir=src -O coff
g++ -std=c++17 -O2 -municode -mwindows -static -o XiaoUDesk.exe ^
  src\main.cpp src\desktop.cpp src\config.cpp src\ui.cpp src\settings.cpp src\xui.cpp src\app_res.o ^
  -lgdiplus -lcomctl32 -lshell32 -lole32 -lcomdlg32 -luuid -lwinhttp

windres -i installer\setup.rc -o installer\setup_res.o --include-dir=installer --include-dir=src -O coff
g++ -std=c++17 -O2 -municode -mwindows -static -o XiaoUDesk-Setup.exe ^
  installer\setup.cpp src\xui.cpp installer\setup_res.o ^
  -lgdiplus -lcomctl32 -lshell32 -lole32 -luuid -lshlwapi -lversion
```

- 静态链接；目标机器不需要 MinGW 运行库。
- 构建时不要开两个构建进程同时写同一个 `XiaoUDesk.exe`。
- 发布前至少检查：`build.bat` 和 `installer\build_setup.bat` 都能成功。

### 7.4 改了功能后要检查的版本位置

| 位置 | 内容 |
| --- | --- |
| `src/resource.h` | `APP_VERSION` / `APP_VERSION_C` |
| `installer/setup.cpp` | `APP_VER` 常量、版本横幅文字 |
| `installer/setup.manifest` | assembly 版本 |
| `src/settings.cpp` | 设置中心版本号（两处） |
| `README.md` | 顶部版本 |
| `CHANGELOG.md` | 新版本条目 |

如果换了 GitHub 仓库地址，还要全局搜索并更新：

```bash
git grep -n "XiaoUL/XiaoU-Desk"
```

主要出现在 `installer/setup.cpp`、`README.md`、`PUBLISH.md`、`CONTRIBUTING.md`。

---

## 8. 上传 / 发布

### 8.1 上传源码到现有 GitHub 仓库

仓库：<https://github.com/XiaoUL/XiaoU-Desk>（当前为公开仓库）。

技术人员需要写权限时，由仓库所有者 `XiaoUL` 在 Settings → Collaborators 添加；没有权限的话可以先 fork，再提 Pull Request。

常见流程：

```bash
git clone https://github.com/XiaoUL/XiaoU-Desk.git
cd XiaoU-Desk
git checkout -b feature/your-change
# 修改、编译、测试
git add .
git commit -m "Describe the change"
git push origin feature/your-change
```

之后在 GitHub 提 PR。直接推送 main 也可以，但建议用分支。

### 8.2 发布一个新版本（自动 Release）

1. 更新版本号和 `CHANGELOG.md`（见 7.4）。
2. 本地构建、安装、测试。
3. 提交并打 tag：

```bash
git add .
git commit -m "Release v1.3.4"
git tag -a v1.3.4 -m "XiaoU Desk v1.3.4"
git push origin main v1.3.4
```

4. `.github/workflows/build.yml` 会：
   - 用 MSYS2 MinGW64 编译 app 和安装器；
   - 上传 artifact；
   - 因为 tag 以 `v` 开头，自动创建 Release，附件为 `XiaoUDesk-Setup.exe` 和 `XiaoUDesk.exe`；
   - Release 正文读取 `CHANGELOG.md`。

不需要额外 Secrets；Actions 使用仓库自带 `GITHUB_TOKEN`。

手动创建 Release 的备用命令：

```bash
gh release create v1.3.4 XiaoUDesk-Setup.exe XiaoUDesk.exe \
  --title "XiaoU Desk v1.3.4" --notes-file CHANGELOG.md
```

### 8.3 只上传安装包给内部/使用者

直接给对方：

- 本地：`...\DesktopButler-Native\XiaoUDesk-Setup.exe`
- Release 附件：`https://github.com/XiaoUL/XiaoU-Desk/releases/tag/v1.3.3`

如果内网有文件服务器，上传 `XiaoUDesk-Setup.exe` 即可；使用者不需要源码。源码仓库和 Release 也可以作为公开下载地址。

### 8.4 把源码迁移到公司自己的 Git 平台

```bash
git clone --mirror https://github.com/XiaoUL/XiaoU-Desk.git
git push --mirror <你公司的仓库地址>
```

或者普通 clone 后改 remote 再 push。迁移后记得替换所有 `XiaoUL/XiaoU-Desk` 链接和安装器的 `HelpLink` / `URLInfoAbout`，否则“关于/帮助”和文档链接仍指向旧仓库。

### 8.5 不要上传的东西

- 当前用户的 `%APPDATA%\DesktopButler-Native\config-v3.json`。
- `%LOCALAPPDATA%\DesktopButler-Native\Library` 里的真实文件。
- `config-v3.backup-*.json`（可能包含用户名、桌面路径、可选 AI Key）。
- `config.json` / `config-v2.backup.json` 等旧个人数据。
- API Key。
- 任何临时 test 目录（`uitest*`、`portable.txt` 测试数据）。

仓库 `.gitignore` 已排除构建出的 exe / `*.o`；源码仓库不应提交二进制。交接压缩包为了“拿来就能跑”额外包含了 exe，这是交接包与 Git 仓库的区别。

---

## 9. 测试清单

建议技术人员用**便携模式**做一次：

1. 放 `portable.txt`，启动 `XiaoUDesk.exe`，确认第一次默认只有一个收纳框，六个分类标签可见。
2. 在框内空白右键 → 在框内新建 → 文件夹；输入名称，确认：
   - 文件真实出现在 `data\Library\User`；
   - 配置多一项，`origin` 有桌面路径；
   - 收纳框立即出现新文件夹。
3. 再新建文本文档；F2 改名为 `test.md` 等，确认库内文件名同步变化。
4. 框内拖一个图标到已有图标上：
   - 松手后图标插入到目标格，其他图标有滑动让位动画；
   - 配置中的 `col/row` 与界面一致。
5. 拖一个图标到空位：图标滑入空位，其他图标不动。
6. 多选拖动：整批插入/移动。
7. 双击桌面图标：只打开，收纳框不隐藏。
8. 双击真正空白桌面：框和 Windows 原生桌面图标一起隐藏；再双击一起恢复（包括框内内容重绘）。
9. 空白处右键：出现 XiaoU Desk 子菜单；点“打开设置”能复用已运行实例；普通再启动一个 exe 仍弹单实例提示。
10. 图片分类：打开“图片”标签，确认 jpg/png 等显示缩略图，缺失缩略图时回退文件图标。
11. 移出一个文件到桌面：真实出现在桌面；重启不自动抓回；`keep_on_desktop` 有记录。
12. 卸载（可选）：程序和桌面右键菜单移除，配置与 Library 保留。

**测试时不要使用当前用户的真实 `%APPDATA%` 和 Library**；用 `portable.txt` 让程序走 `data` 目录。当前用户有 214 个真实项目，误操作会破坏实际文件。

---

## 10. 已知限制 / 注意点

- 安装包和 exe **没有代码签名**，Windows SmartScreen 可能提示“未知发布者”；要正式分发建议购买代码签名证书，用 `signtool` 签 `XiaoUDesk.exe` 和 `XiaoUDesk-Setup.exe`。
- 桌面右键菜单是静态注册表 verbs，不是现代 COM shell extension。Windows 11 部分版本可能显示在“显示更多选项”里；当前测试机直接显示。
- 图片缩略图依赖 Windows Shell 的缩略图处理器；PSD/WebP/RAW 等图片如果系统没装对应 thumbnail provider，会自动回退文件图标。
- 自动收纳不是文件系统监控：只在启动、手动收纳/移入、拖入等时机执行；不是实时 watcher。
- 移出/移入操作是真实文件移动，不是复制/链接；操作前需要确保没有程序占用文件，占用时会提示失败。
- 当前实现没有自动更新、没有崩溃日志/遥测。
- AI 分类是可选项，默认关闭；启用后 API Key 明文保存在本地配置，不要提交或外传。
- 单实例提示只针对普通启动；带 `/settings`、`/collect`、`/library`、`/restore` 参数会复用已运行实例。
- 收纳框按设计位于桌面图标层之上、其他应用窗口之下，不会置顶覆盖普通应用窗口。
- 配置里的分类和 `col/row` 是程序状态，手工改配置时要先退出程序；改完最好备份。
- 若把当前用户配置和 Library 迁走，必须保持 `path` 仍指向 Library 真实路径；不要只拷 config。
- 升级/卸载保留 Library；卸载会删除桌面右键菜单和程序目录。

---

## 11. 交接清单

- [x] 源码工程：`C:\Users\Administrator\WorkBuddy\2026-12-26-16-46-22\DesktopButler-Native`
- [x] F 盘镜像：`F:\桌面整理`
- [x] GitHub 仓库：<https://github.com/XiaoUL/XiaoU-Desk>
- [x] 最新 Release：v1.3.3，含两个 exe 附件
- [x] 本地安装包：`XiaoUDesk-Setup.exe`
- [x] 交接压缩包：`XiaoU-Desk-Handover-v1.3.3.zip`
- [x] 本文档：`HANDOVER.md`
- [ ] GitHub 写权限：需要仓库所有者给技术人员加 Collaborator，或让技术人员 fork/PR
- [ ] 代码签名证书（可选，正式对外分发建议）
- [ ] 用户数据备份/迁移：当前 214 项真实文件在 `%LOCALAPPDATA%\DesktopButler-Native\Library`，不要随源码打包误删

### 版本记录

当前版本：**v1.3.3**，对应 tag `v1.3.3`，提交 `f23e869`。

主要历史里程碑：

- v1.2.7：桌面项目真实移入收纳库
- v1.2.8：真实移出、保留列表、F2 重命名
- v1.2.9：拖出桌面按落点摆放
- v1.3.0：默认一个框、桌面右键菜单、图片缩略图
- v1.3.1：双击图标不再误切纯净模式
- v1.3.2：双击空白桌面同时切换框和原生桌面图标，并重绘分层框
- v1.3.3：框内新建文件夹/文本文档、插入让位动画

<div align="center">
  <img src="assets/logo.svg" width="120" alt="XiaoU Desk logo" />
  <h1>XiaoU Desk · 小U桌面</h1>
  <p>把桌面图标收进一块亚克力玻璃框里 · 原生 Win32 桌面收纳框</p>
  <p>
    <img src="https://img.shields.io/badge/platform-Windows%2010%2F11-0078D6?logo=windows" alt="platform" />
    <img src="https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus" alt="c++17" />
    <img src="https://img.shields.io/badge/license-MIT-green" alt="license" />
    <img src="https://img.shields.io/badge/runtime-none-blue" alt="no runtime" />
  </p>
  <p><b>XiaoU Studio</b> · v1.2.6</p>
</div>

---

C++17 + Win32 API 原生实现，**不依赖 Python / .NET / Qt、不写 `%TEMP%` 解压目录、不打包第三方运行时**，编译出来就是一个约 3.6 MB 的 `XiaoUDesk.exe`，只链接 Windows 系统 DLL。

核心思路：每个收纳框都是一个**真正独立的顶层分层窗口**（`WS_POPUP` + `UpdateLayeredWindow` 逐像素 alpha，GDI+ 绘制亚克力玻璃）。图标由 `SHGetImageList` 取高清图标画在窗口内部，文字两行省略排版；框内格点记录的是快捷方式 / 文件的**真实路径**，不移动、不删除原文件。

默认把桌面上的可见快捷方式、程序、文件夹、文档、图片和其他文件收纳到 **聊天 / 游戏 / 文件夹 / 文档 / 图片 / 其他文件** 六类中；默认开启“只显示软件”，隐藏 Windows 原生桌面图标，只保留软件内的图标。分类规则可以导出为 JSON 文件分享，其他人导入后即可套用。

## 下载与安装

两种方式，任选其一：

| 方式 | 说明 |
| --- | --- |
| **安装包（推荐）** | 下载 `XiaoUDesk-Setup.exe` 双击运行：可选安装目录、桌面/开始菜单快捷方式、开机自启；会在"设置 → 应用 → 已安装的应用"（或控制面板"卸载程序"）中登记，附完整卸载器。安装包会检测已安装版本：检测到低版本显示“升级”，同版本显示“已经安装”，升级前会提示关闭正在运行的程序 |
| **绿色单文件** | 下载 `XiaoUDesk.exe` 直接双击即可，无需安装、无管理员权限；在 exe 同目录放一个 `portable.txt`，配置就写到同目录 `data\` |

卸载：开始菜单 / 控制面板里选 "XiaoU Desk" 卸载，或运行安装目录下的 `uninstall.exe`。**桌面布局配置会保留**（`%APPDATA%\DesktopButler-Native\`），如需彻底清除可手动删除该文件夹。

## 主要功能

### 视觉
- Win11 风格亚克力玻璃：柔和渐变、顶部高光、双层细描边、圆角与投影；图标区与文字区分离，不再重叠
- 6 套预设配色（云母白 / 深空黑 / 极光蓝 / 暮光紫 / 薄荷青 / 砂金）+ **自定义取色**
- 每个框独立设置主题、透明度（50%–100%）、图标大小、列数 / 行数；也可一键"应用到所有框"
- **整体大小**可在 70%–130% 之间等比缩放所有框（格子、标题栏、图标与字号同步变化）；**仅桌面层级**让框永远待在桌面这一层，不遮挡任何应用窗口
- **图标多时框内滚动**：拖边缘或角只改可见列数 / 行数，图标超出可见区的行用**滚轮**在框内翻页，窗口不会被自动撑高；右侧有细滚动指示条。四边、四角和右下角手柄都可缩放，保持对边锚定并按当前显示器工作区限制范围
- **原生桌面手感**：图标右键是完整的 Explorer 原生菜单（打开、以管理员身份运行、属性、发送到、7-Zip / Bandizip / 火绒等系统扩展）；多选后右键同样生成针对整个选择的原生菜单。空白处右键以桌面背景 Shell 菜单开头（新建、新建文件夹、显示设置、个性化），下接软件自身设置。框恒处于桌面图标层之上、其它应用之下，右键、拖入文件 / 文件夹 / 快捷方式、拖动边角都不会被 explorer 抢走
- 悬停、拖拽、拖入高亮、折叠、缩放手柄均有平滑反馈
- **拖拽动画**：幽灵图弹出（缩放 + 淡入 + 弹性跟随）、图标落位（放大淡入 + 扩散高亮）、框边缘一圈涟漪脉冲，统一由 16ms 动画时钟驱动
- **界面过渡动画**：折叠 / 展开时框体高度、内容裁切、箭头旋转与下方整列跟随同步缓动；设置中心的标题、页面正文与子控件整页横向滑入，导航 hover 渐显；常规页“界面与拖拽动画”可一键关闭全部效果

### 分类规则与分享
- **默认六类**：聊天（微信、钉钉、QQ 等）、游戏、文件夹、文档、图片、其他文件。快捷方式 / 程序按名称和快捷方式目标关键词判断；文件夹按目录判断；文档和图片按扩展名判断；其余项目进入“其他文件”
- **桌面项目全部收纳**：可见的快捷方式、程序、文件夹、所有类型文件都会出现在收纳框中；默认开启“只显示软件（隐藏桌面图标）”，原生桌面图标隐藏，只保留软件里的图标。**不移动、不删除原文件**
- **规则文件**：设置中心 → 分类规则页有“导出规则 / 导入规则 / 恢复默认”。导出的 JSON 包含 `keywords`、`extensions`、`folders` 字段，可以手动修改某组承接的扩展名或文件夹，再分享给其他人；导入会替换当前分组并自动重新分类所有项目
- 规则文件格式示例：

```json
{
  "format": "xiao-u-desk-rules",
  "version": 1,
  "rules": [
    { "name": "聊天", "keywords": ["微信", "wechat", "qq", "钉钉"] },
    { "name": "游戏", "keywords": ["steam", "原神", "我的世界"] },
    { "name": "文件夹", "folders": true },
    { "name": "文档", "keywords": ["wps"], "extensions": ["docx", "pdf", "txt"] },
    { "name": "图片", "keywords": ["photoshop"], "extensions": ["jpg", "png", "psd"] },
    { "name": "其他文件", "keywords": [] }
  ]
}
```

仓库内附带默认示例：[rules/xiao-u-desk-rules.example.json](rules/xiao-u-desk-rules.example.json)。

### 多个窗口与叠加
- **单实例**：同一时间只运行一个 XiaoU Desk；再次启动会提示“已经有一个 XiaoU Desk 在运行了”并退出，不会出现第二组收纳框
- 首次启动按**分类规则**把桌面图标分成若干组，生成多个独立收纳框（按屏幕尺寸自动排布）
- 右键"新建收纳框"随时增加窗口；标题栏用系统标准 `HTCAPTION` 拖动（最稳）
- **把一个框拖到另一个框上面 → 自动合并成多标签框**：顶部出现标签栏，点击切换分类；标签右键可把分类拆成独立框或移到另一个框
- **对称地"拖出来"**：也可以像浏览器标签一样**直接拖标签**——拖到桌面空白处就拆成独立框，拖到另一个框上就并入那个框；标签右键还有"拆成独立框 / 移到另一个框"
- 框重叠时把图标拖进去，会弹出 **"选择要分配到的框 / 分类"** 菜单
- **边缘自动吸附**：拖动框时靠近其它框的边缘（18px 内）会被磁吸对齐，另一轴接近时还会角对齐；吸附瞬间显示一条带光晕的蓝色引导线，松手淡出并伴随一次脉冲。带**迟滞**（吸上后拖出 26px 才脱离）与**按住 `Alt` 拖动临时禁用吸附**的逃生键，随时能把框拖走、不会粘住。与"压上去合并"互不干扰——贴合边缘不重叠，重叠超过 35% 才合并
- **上下折叠联动**：上下紧贴的吸附框会像一列抽屉。收起上方框时，下方框带着缓动动画同步上移补位；再展开时随之下移，让整列保持紧贴、不留空隙也不重叠

### 还原 Windows 原生操作
- **框选多选**：在框内空白处按住左键拖出选框，实时选中与选框相交的图标；`Ctrl` + 单击增减、`Shift` + 单击连续范围、`Ctrl+A` 全选当前可见图标、`Esc` 取消。拖动任一已选图标会整批移动，右键已选图标会生成真正的多选 Shell 上下文菜单
- **右键菜单直接合并 Explorer 自己的 Shell 上下文菜单**（`IContextMenu3` + `HandleMenuMsg2` 转发），所以"打开 / 以管理员身份运行 / 属性 / 发送到 / 7-Zip / Bandizip / 火绒…"全是系统原生项、带原生图标；下面再接"分配 / 从收纳框移出 / 复制路径 / 设置…"
- 框内图标可拖拽换位，可**跨框拖拽**分配，多选时整批移动；拖动时显示半透明幽灵图
- 支持从资源管理器**把文件拖进框**、右键菜单"添加图标…"、双击启动；图标右键的"打开文件所在的位置"优先用 `SHOpenFolderAndSelectItems` 定位并选中，系统拒绝时回退为打开所在文件夹
- 双击桌面空白或 `Ctrl+Shift+D` 进入纯净壁纸模式（隐藏所有框与原生图标，不重启 Explorer、不影响动态壁纸）

### 设置中心
标题栏 ⚙ 或右键"颜色与分类规则…"打开。左侧分栏导航 + 右侧卡片式页面，全部由 GDI+ 自绘（深色渐变导航、圆角卡片、徽章图标、owner-draw 按钮与 hover 反馈），六个栏目：

| 栏目 | 内容 |
| --- | --- |
| **外观** | 目标框选择 + "外观应用到所有框"；配色主题、自定义取色、不透明度滑杆、图标大小、列数 / 行数、**整体大小**（70%–130%） |
| **分类规则** | 分组列表（新建 / 删除 / 改名）、**分类关键词**（逗号分隔）、**导出规则 / 导入规则 / 恢复默认**（JSON 可分享，含扩展名与文件夹规则）、"按规则重新分类所有图标" |
| **常规** | **只显示软件（隐藏桌面图标）**、**仅桌面层级（不遮挡其它应用）**、开机自动启动、框靠近时自动吸附、界面与拖拽动画、打开配置目录、查看使用说明、可选 AI 分类接口 |
| **赞助支持** | 点亮 Star / 分享给朋友 / 反馈与建议三张卡片；复制分享文案、查看项目说明（项目免费开源，无打赏通道） |
| **关于** | 版本号、技术栈、许可、配置路径与程序说明 |
| **创作者** | 项目协作由来、分工卡片、打开源码目录 |

切换栏目时标题、正文和子控件整体横向滑入，编辑中的分组字段自动提交；"应用"即时生效，"确定"保存并关闭。

## 操作速查

| 操作 | 效果 |
| --- | --- |
| 拖标题栏 | 移动框；边缘靠近其它框自动吸附对齐（蓝色引导线）；吸上后直接继续拖即可脱离，或按住 `Alt` 拖动全程不吸附；压到另一个框上可合并为多标签框 |
| 点标签栏 | 单击切换分类；标签右键可拆成独立框或移到另一个框 |
| 拖标签 | 拖出框外 = 拆成独立框；拖到另一个框上 = 并入该框 |
| 右键标签 | 拆成独立框 / 移到另一个框 / 分类与规则设置 |
| 拖边 / 角 / 右下角手柄 | 改列数 / 行数（图标自动重排，保持对边锚定） |
| 标题栏折叠按钮 | 收起 / 展开（带缓动动画）；上下紧贴的框整列跟随，不留空白 |
| 设置 → 分类规则 → 导出 / 导入 | 导出 JSON 规则文件分享给其他人；导入会替换分组并重新分类 |
| 框内空白处拖拽 | 拉出选框，框选与选框相交的图标 |
| `Ctrl` / `Shift` + 单击图标 | 增减选择 / 连续范围选择 |
| `Ctrl+A` / `Esc` | 全选当前可见图标 / 取消选择 |
| 拖图标（含多选） | 框内换位 / 整批跨框分配 / 落到框重叠区时选择目标框 |
| 双击图标 | 启动程序 |
| 右键图标 | Windows 原生菜单（多选时为整个选择）+ 分配 / 移出 / 复制路径 |
| 右键框空白 | 桌面背景 Shell 菜单 + 添加 / 自动排列 / 主题 / 透明度 / 新建框 / 纯净模式 |
| 托盘图标 | 设置、切换框、新建框、纯净模式、退出 |
| 双击桌面空白 / `Ctrl+Shift+D` | 纯净壁纸模式 |

## 构建

需要 MinGW-w64 GCC（[MSYS2](https://www.msys2.org/)）：

```bash
pacman -S --noconfirm mingw-w64-x86_64-gcc
```

```bat
build.bat                      :: 只编译 XiaoUDesk.exe
installer\build_setup.bat      :: 编译主程序 + XiaoUDesk-Setup.exe 安装包
```

或手动（从项目根目录）：

```bash
windres -i src/app.rc -o src/app_res.o --include-dir=src -O coff
g++ -std=c++17 -O2 -municode -mwindows -static -o XiaoUDesk.exe \
  src/main.cpp src/desktop.cpp src/config.cpp src/ui.cpp src/settings.cpp src/xui.cpp src/app_res.o \
  -lgdiplus -lcomctl32 -lshell32 -lole32 -lcomdlg32 -luuid -lwinhttp

windres -i installer/setup.rc -o installer/setup_res.o --include-dir=installer --include-dir=src -O coff
g++ -std=c++17 -O2 -municode -mwindows -static -o XiaoUDesk-Setup.exe \
  installer/setup.cpp installer/setup_res.o \
  -lgdiplus -lcomctl32 -lshell32 -lole32 -luuid -lshlwapi -lversion
```

`.github/workflows/build.yml` 在 GitHub Actions 上用 `msys2/setup-msys2` 自动编译主程序与安装包并上传 artifact；推送 `v*` 标签时自动创建 Release 并附上两个 exe。详见 [PUBLISH.md](PUBLISH.md)。

## 源码结构

| 文件 | 职责 |
| --- | --- |
| `src/main.cpp` | 窗口逻辑：多框、叠加合并、拖拽、16ms 动画时钟、`WM_MOVING` 边缘吸附与引导线、桌面层级 Z 序维护、菜单、托盘、纯净模式 |
| `src/ui.cpp/.hpp` | GDI+ 亚克力绘制、可缩放几何（70%–130%）、标签栏、图标瓦片、拖拽幽灵弹出/落入、涟漪脉冲、吸附引导线 |
| `src/desktop.cpp/.hpp` | 桌面文件枚举、Shell 图标缓存、原生 Shell 上下文菜单、开机自启 |
| `src/config.cpp/.hpp` | 数据模型、JSON 持久化、默认分类规则、按文件类型/文件夹分类、规则文件导入导出 |
| `src/settings.cpp/.hpp` | 分栏设置中心：GDI+ 自绘导航与卡片、六栏目分页、外观 / 分类 / 常规配置、赞助 / 关于 / 创作者页 |
| `src/json.hpp` | 轻量 JSON 解析 |
| `src/app.rc` / `src/resource.h` | 图标与 VERSIONINFO 资源 |
| `installer/setup.cpp` / `setup.rc` / `setup.manifest` | 原生安装向导与卸载器（windres 内嵌 exe + ico） |
| `assets/` | logo（PNG / 多尺寸 ICO / SVG） |
| `rules/` | 可分享的分类规则示例 JSON |

## 说明

- 配置位于 `%APPDATA%\DesktopButler-Native\config-v3.json`（目录名沿用早期版本以保证旧配置兼容）；在 exe 同目录放 `portable.txt` 则改用同目录 `data\`。
- 收纳框只**记录路径**，不会移动或删除桌面上的原文件；"移出分组"只移除展示；“只显示软件”只隐藏桌面图标。
- “只显示软件（隐藏桌面图标）”通过 Explorer 自身的 `0x7402` 命令 + `HideIcons` 注册表值实现，不重启 Explorer，Wallpaper Engine 等动态壁纸不受影响。
- 无广告、无捆绑、无网络请求、无数据上传。

## 参与贡献

欢迎 Issue / PR，见 [CONTRIBUTING.md](CONTRIBUTING.md) 与 [CHANGELOG.md](CHANGELOG.md)。

MIT License © 2026 XiaoU Studio.

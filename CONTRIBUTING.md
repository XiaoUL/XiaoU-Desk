# 贡献指南 · XiaoU Desk

感谢你愿意为 XiaoU Desk 出一份力。这是一个纯 C++ / Win32 的小项目，没有复杂的依赖，改动门槛很低。

## 反馈问题

在 [Issues](https://github.com/XiaoUL/XiaoU-Desk/issues) 提交，尽量附上：

- Windows 版本、屏幕分辨率 / 缩放比例
- 是否使用 Wallpaper Engine 等动态壁纸、是否开着"隐藏桌面原生图标"
- 复现步骤、截图，以及 `%APPDATA%\DesktopButler-Native\config-v3.json`（可脱敏）
- 程序版本（设置中心 → 关于）

## 开发环境

- Windows 10/11
- [MSYS2](https://www.msys2.org/) + `mingw-w64-x86_64-gcc`（`pacman -S mingw-w64-x86_64-gcc`）
- 任意编辑器；`build.bat` 一键编译，`installer\build_setup.bat` 连安装包一起编

编译命令与 GitHub Actions 完全一致，详见 [PUBLISH.md](PUBLISH.md#3-自动编译github-actions)。提交前请确认：

```bat
build.bat
installer\build_setup.bat
```

都能 0 错误通过。

## 代码约定

- C++17，Win32 API / GDI+，源文件 UTF-8（宽字符串用 `L""`）
- 尽量不引入第三方库；`src/json.hpp` 是项目内自带的轻量解析器
- 窗口绘制集中在 `src/ui.cpp`，窗口逻辑集中在 `src/main.cpp`，设置界面在 `src/settings.cpp`
- 新增资源（图标等）用 `windres` + `.rc`，不要运行时从外部文件读
- 提交信息用简洁的英文或中文一句话，例如 `fix: snap hysteresis pulls frame away`

## 提交 PR

1. Fork 并基于 `main` 建分支
2. 改动尽量聚焦一个主题，附上说明与必要的截图
3. 若改了行为，同步更新 `README.md` 与 `CHANGELOG.md`
4. 发起 PR，描述"问题 / 方案 / 验证方式"

## 行为准则

友好、就事论事。项目免费开源（MIT），无广告、无捆绑、无数据上传，任何改动都不应破坏这一点。

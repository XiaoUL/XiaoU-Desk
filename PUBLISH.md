# 发布到 GitHub · XiaoU Desk

这份文档说明如何把 `XiaoU Desk` 的完整源码发布到 GitHub、如何用 Actions 自动编译、以及如何发一个带安装包的 Release。

> 本仓库地址为 `https://github.com/XiaoUL/XiaoU-Desk`（账号 `XiaoUL`、仓库名 `XiaoU-Desk`）。
> 安装程序里的 `HelpLink` / `URLInfoAbout` 写在 `installer/setup.cpp` 中，迁移仓库时需同步修改。

---

## 1. 发布前检查清单

- [ ] `git` 与 `gh`（GitHub CLI，可选）已安装，且已登录 GitHub 账号
- [ ] 已确认 `LICENSE`、`README.md`、`CHANGELOG.md`、`CONTRIBUTING.md` 中的署名、版本号、仓库地址正确
- [ ] 本地能编译通过：`build.bat` 与 `installer\build_setup.bat`
- [ ] `.gitignore` 已排除 `XiaoUDesk.exe`、`XiaoUDesk-Setup.exe`、`*.o` —— **源码仓库不放二进制**

目录里应当提交的内容：

```
.github/workflows/build.yml      GitHub Actions 自动编译 / Release
.github/ISSUE_TEMPLATE/          Issue 模板
assets/                         logo（PNG / ICO / SVG）
installer/                      安装包源码与构建脚本
src/                            主程序全部源码
.gitignore  build.bat  CHANGELOG.md  CONTRIBUTING.md
LICENSE  PUBLISH.md  README.md
```

## 2. 创建仓库并首次推送

在 GitHub 网页上新建空仓库（**不要**勾选 "Add a README" / "Add .gitignore" / license，避免冲突），名为 `XiaoU-Desk`，然后：

```bash
cd F:\桌面整理            # 或你本地的工程目录
git init
git add .
git status                 # 确认没有 exe / *.o 被加入
git commit -m "Initial release: XiaoU Desk v1.0.0"
git branch -M main
git remote add origin https://github.com/XiaoUL/XiaoU-Desk.git
git push -u origin main
```

用 GitHub CLI 的话可以一步建仓并推送（需先 `gh auth login`）：

```bash
gh repo create XiaoUL/XiaoU-Desk --public --source=. --remote=origin --push
```

> 仓库建议填写：描述 `原生 Win32 桌面收纳框 · XiaoU Studio`、Topics `windows / win32 / desktop / cpp17 / organizer`、License `MIT`、勾选 Issues 与 Discussions。

## 3. 自动编译（GitHub Actions）

`push` 到 main / master、PR、或手动 `workflow_dispatch` 都会触发 `.github/workflows/build.yml`：

1. `msys2/setup-msys2` 装 MinGW-w64 GCC 与 binutils
2. `windres` 编译 `src/app.rc`（图标 + VERSIONINFO）
3. 编译 `XiaoUDesk.exe`
4. `windres` 编译 `installer/setup.rc`（把刚编译的 exe 与 ico 作为 RCDATA 嵌入）
5. 编译 `XiaoUDesk-Setup.exe`
6. 上传两个 exe 为 artifact `XiaoU-Desk-Windows`

在仓库 **Actions** 页可查看日志并下载 artifact。注意安装包资源是在 CI 里现编译现嵌入的，所以不需要把 exe 提交进仓库。

## 4. 发一个 Release

推送 `v*` 标签即自动创建 Release 并附上 `XiaoUDesk-Setup.exe` 与 `XiaoUDesk.exe`：

```bash
# 1) 更新 CHANGELOG.md 与 src/resource.h 里的 APP_VERSION / APP_VERSION_C，
#    以及 installer/setup.cpp 里的 APP_VER 常量
git add .
git commit -m "Release v1.0.0"
git tag -a v1.0.0 -m "XiaoU Desk v1.0.0"
git push origin main --tags
```

`softprops/action-gh-release` 会用 `CHANGELOG.md` 作为 Release 正文并自动生成 release notes。等 Actions 跑完，Release 页面就有两个可下载文件。

也可以完全手动发 Release：

```bash
gh release create v1.0.0 XiaoUDesk-Setup.exe XiaoUDesk.exe \
  --title "XiaoU Desk v1.0.0" --notes-file CHANGELOG.md
```

## 5. 版本号要同步的地方

| 位置 | 内容 |
| --- | --- |
| `src/resource.h` | `APP_VERSION` / `APP_VERSION_C`（exe 的 VERSIONINFO） |
| `installer/setup.cpp` | `APP_VER` 常量（卸载注册表 DisplayVersion、界面显示） |
| `installer/setup.rc` | 引用 `APP_VERSION`（安装包 VERSIONINFO） |
| `src/settings.cpp` | 设置中心"关于 / 导航"里的 `v1.0.0` 文本 |
| `CHANGELOG.md` | 新增对应版本条目 |
| `README.md` | 顶部 `v1.0.0` |

## 6. 更新仓库地址

安装包与 README 的徽章/链接里写了 `https://github.com/XiaoUL/XiaoU-Desk`，迁移仓库时全局替换：

```bash
git grep -n "XiaoUL/XiaoU-Desk"
```

主要出现在 `installer/setup.cpp`（HelpLink / URLInfoAbout）、`PUBLISH.md`、`CONTRIBUTING.md`。

## 7. 常见注意点

- **不要提交 exe**：`.gitignore` 已排除；若已误提交，用 `git rm --cached XiaoUDesk.exe` 移除跟踪。
- **静态链接**：编译带 `-static`，产物只依赖系统 DLL，用户机器无需装 MSYS2 或运行库。
- **无需管理员权限**：安装到 `%LOCALAPPDATA%\XiaoU Desk`、卸载信息写在 `HKCU`，普通用户即可安装/卸载。
- **配置兼容**：配置目录仍叫 `%APPDATA%\DesktopButler-Native`（沿用早期版本名），升级不会丢失用户桌面布局；开机自启注册表值名同样沿用 `DesktopButler`。
- **CI 与本地一致**：Actions 里的编译命令与 `installer/build_setup.bat` 一致，本地能编过，CI 就能编过。

# zero wallpaper

每天一张，高清原图。用纯 C++ 编写的 Windows 10 / 11 轻量壁纸工具。

![zero wallpaper](assets/app_icon_256.png)

- Gitee：<https://gitee.com/zeroapp/zero-wallpaper>
- GitHub：<https://github.com/doubao30/zero-wallpaper>

## 界面预览

![zero wallpaper 主界面](docs/screenshots/main.png)

*主界面截图来自 v1.0.0；v1.1.0 在底部新增了“GitHub 仓库”入口，并默认开启“自动化”三项（每天自动更换壁纸、开机自动启动、显示托盘图标）。*

### 更新提示

![zero wallpaper 更新提示](docs/screenshots/update.png)

*更新提示界面示意，实际弹窗中显示对应版本的更新内容。*

## 功能

- **壁纸来源选择**
  - 必应每日壁纸：微软必应每日一图，3840×2160（4K UHD）原图
  - Windows 聚焦：读取 Windows 系统自带的 4K 聚焦图库和本地聚焦缓存，离线可用
  - NASA 每日天文图：NASA 公开接口，原始分辨率原图不压缩
- **每天自动更换壁纸**：跨天或开机后自动换一张；电脑当天没开机，开机后自动补换
- **开机自启**：登录 Windows 后自动后台运行
- **托盘图标显示可开关**：显示时关闭窗口会驻留托盘；隐藏后程序仍在后台运行，可从开始菜单或桌面快捷方式再次打开
- **默认设置**：全新安装以及从旧版本升级后首次启动，默认开启“自动化”三项：每天自动更换壁纸、开机自动启动、显示托盘图标，之后可手动关闭
- **原图不压缩**：只下载源站原始文件，不缩放、不转码、不二次压缩，原样保存到 `%LOCALAPPDATA%\zero wallpaper\wallpapers`；同时写入 `JPEGImportQuality=100`，尽量让 Windows 以最高质量显示壁纸
- **画质保障**：必应和 Windows 聚焦要求 3840×2160（4K）；NASA 每日原图至少 2560×1440，原图是什么分辨率就保存什么分辨率，不缩放不压缩
- **自动更新**：启动时以及运行期间每天自动检查 Gitee 与 GitHub 两个仓库的最新 Release，选择版本号更高的一个；有新版时弹窗展示更新内容，点击后优先从 Gitee 下载安装包，Gitee 下载失败时自动回退 GitHub，校验后静默覆盖安装并重启，原有设置会保留
- **深色 / 浅色主题**：界面跟随系统主题，Windows 11 风格，单一蓝色强调色
- **轻量**：C++17 + Win32 + GDI+ + WinHTTP，无 Electron、无 .NET、无浏览器内核，单个 exe 约 1.4 MB

## 下载与安装

当前版本：v1.1.0（Windows 10 / 11 64 位安装版）

- Gitee 下载：<https://gitee.com/zeroapp/zero-wallpaper/releases/download/v1.1.0/ZeroWallpaper_v1.1.0_Setup.exe>
- GitHub 下载：<https://github.com/doubao30/zero-wallpaper/releases/download/v1.1.0/ZeroWallpaper_v1.1.0_Setup.exe>
- 源码包（Gitee）：<https://gitee.com/zeroapp/zero-wallpaper/releases/download/v1.1.0/ZeroWallpaper_v1.1.0_Source.zip>
- 源码包（GitHub）：<https://github.com/doubao30/zero-wallpaper/releases/download/v1.1.0/ZeroWallpaper_v1.1.0_Source.zip>

运行 `ZeroWallpaper_v1.1.0_Setup.exe`，按向导安装即可。安装程序会创建桌面快捷方式和开始菜单快捷方式，只提供安装版，不提供便携版。

## 使用说明

1. 首次启动会默认使用“必应每日壁纸”，自动下载当天的 4K 原图并更换桌面。
2. 在“壁纸来源”中选择想用的来源；点击“立即更换壁纸”可以马上换一张。
3. 在“自动化”中打开或关闭：每天自动更换壁纸、开机自动启动、显示托盘图标。
4. 点击右上角“检查更新”可以手动检查；程序启动时和运行期间每天都会自动检查 Gitee 与 GitHub 最新版本。
5. 桌面窗口右上角关闭按钮只是隐藏到后台；要彻底退出，请点击右下角“退出程序”或托盘菜单里的“退出”。
6. 下载的原图保存在 `%LOCALAPPDATA%\zero wallpaper\wallpapers`，主界面左下角的“打开原图文件夹”可以直达。

## 自动更新

- 更新源：Gitee 仓库 `zeroapp/zero-wallpaper` 与 GitHub 仓库 `doubao30/zero-wallpaper` 的最新 Release
- Gitee 接口：`https://gitee.com/api/v5/repos/zeroapp/zero-wallpaper/releases/latest`
- GitHub 接口：`https://api.github.com/repos/doubao30/zero-wallpaper/releases/latest`
- 启动时后台自动检查一次，运行期间跨天后再自动检查一次；每次同时检查 Gitee 和 GitHub，取版本号更高的一个；发现新版本后弹窗显示版本号与更新内容
- 点击“立即更新”后优先从 Gitee Release 下载 `*_Setup.exe`；Gitee 下载失败时自动回退到 GitHub 同名 Release 的同一安装包
- 下载完成后校验文件大小、SHA-256（清单提供时）和安装包内嵌版本号，随后调用安装器 `/S /UPDATE=1 /PID=当前进程` 静默覆盖安装并自动重启
- 安装器会按 PID 结束旧版本进程，并先把旧程序改名备份再写入新版本，避免旧进程占用导致覆盖失败
- Gitee 和 GitHub 接口都被限流时会依次尝试两个仓库根目录的 `latest.json` 兜底
- 更新安装包保存在系统临时目录，不会改动用户设置和已下载的壁纸原图

## 从源码构建

环境：Windows 10/11 x64，MinGW-w64（GCC 支持 C++17），或者使用 `scripts/build_windows.sh` 在 Linux 下通过 Wine 调用 w64devkit 交叉编译。

源码结构：

- `src/`：全部 C++ 源码
  - `main.cpp`：程序入口、单实例
  - `app.cpp`：主窗口、托盘、设置与壁纸更换流程
  - `sources.cpp`：必应 / Windows 聚焦 / NASA 数据获取
  - `wallpaper.cpp`：原图校验、保存与设置壁纸
  - `updater.cpp`：Gitee / GitHub 双源版本检查与安装包下载校验
  - `update_dialog.cpp`：更新提示窗口
  - `http.cpp`、`json.h`、`settings.cpp`、`util.cpp`、`ui_common.cpp`
- `assets/`：应用图标、安装器侧栏图、资源文件
- `packaging/installer.nsi`：NSIS 安装脚本
- `scripts/`：构建、图标生成、打包脚本

在 MSYS2 / MinGW-w64 终端中可直接编译：

```bash
g++ -std=c++17 -O2 -DUNICODE -D_UNICODE -municode -mwindows -static -static-libgcc -static-libstdc++ \
  -Isrc src/*.cpp build/app.res -o "dist/zero wallpaper.exe" \
  -lwinhttp -lshlwapi -lgdiplus -lole32 -loleaut32 -luuid -lshell32 -luser32 -lgdi32 -ladvapi32 -lcomctl32 -ldwmapi -lbcrypt -lversion -lwinpthread
```

`build/app.res` 由 `windres -I src -i assets/app.rc -O coff -o build/app.res` 生成。

生成图标资源：

```bash
python3 scripts/make_assets.py
```

生成安装包（Windows 上安装 NSIS 3.x）：

```bat
makensis packaging\installer.nsi
```

## 说明

- 壁纸图片来自必应、Windows 聚焦和 NASA 等公开来源，版权归原作者或原机构所有，仅用于个人桌面壁纸。
- Windows 聚焦从系统本地图库读取；必应接口为公开但非正式文档化的接口，如果上游调整可能导致对应来源暂时不可用；可切换其他来源。
- 本项目与 Microsoft、NASA 没有关联。

## 许可

MIT License，详见 [LICENSE](LICENSE)。

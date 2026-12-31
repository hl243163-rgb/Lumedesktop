# Lume Desktop 1.8.4

> 把 Windows 桌面收拾成自己喜欢的样子：壁纸、组件、任务栏、Dock、启动台、灵动岛、音乐，全在一个客户端里。

[![Release](https://img.shields.io/github/v/release/hl243163-rgb/Lumedesktop?label=release)](https://github.com/hl243163-rgb/Lumedesktop/releases/latest)
[![License](https://img.shields.io/badge/license-AGPL--3.0-blue)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-lightgrey)](#)

![Lume 桌面概览](showcase/lume-desktop-overview.jpg)

<sub>日历 / 天气 / 性能监控 / 时钟 / 启动台 / Dock，壁纸为动态森林</sub>

---

## 这是什么

Lume 是一个 Windows 桌面美化客户端：原生 Win32 + WebView2 界面，自带一套桌面小组件、任务栏接管、Dock 与启动台，以及一个内置音乐播放器。它不替换资源管理器，而是在桌面上叠一层自己的窗口，随时可以退出还原。

当前版本 **1.8.4**（Windows 10/11 x64）。

## 功能

### 桌面组件

| 组件 | 说明 |
|---|---|
| 时钟 | 数字时钟，可换字体与配色 |
| 日历 | 月历 + 农历，支持翻月 |
| 黄历（Almanac） | 农历日期、宜忌 |
| 天气 | 实时天气与逐小时预报，支持自动定位与手动选择/搜索全球任意城市 |
| 性能监控 | CPU / 内存 / GPU 占用与网速，环形与条形两种样式 |
| 音频频谱 | 跟随系统声音的实时频谱 |
| 今日待办 | 今天要做的事，支持勾选 |
| 番茄钟 / 倒计时 | 专注计时与倒计时 |
| 纪念日（Moments） | 倒数日与纪念日提醒 |

组件都可以单独开关、拖动位置、调整大小与透明材质。

### 壁纸

- 静态图片壁纸，按屏幕比例裁切
- 动态壁纸（视频 / WebM，走 `wallpaper-runtime` 里的 mpv）
- 在线壁纸库，可下载后设为壁纸
- 多显示器分别设置

### 任务栏美化

- **任务栏透明**：把系统任务栏背景换成透明/毛玻璃（由内置任务栏内核注入 XAML 实现）
- **自动隐藏**：支持「完全隐藏」——任务栏平时收起，鼠标碰到屏幕最底边才出现
- **掉线保护**：内核反复掉线时自动退回原生任务栏并持久化关闭，不会把任务栏卡成点不动
- 启动项（Win 键面板）与控制中心入口

### Dock 与启动台

- 贴屏幕底边或左右边缘，居中/靠左/靠右
- 鼠标悬停时的放大涟漪动画、运行指示点
- 固定应用、拖动排序、拖入文件固定、拖到回收站移除
- 启动台（Launchpad）：全屏应用网格，支持分页与集合

### 灵动岛与控制中心

- 顶部灵动岛：通知、音乐、计时器等状态胶囊
- 控制中心：音量、亮度、媒体、快捷开关

### 音乐

- 内置播放器：本地音乐库、播放列表、封面与歌词
- 桌面歌词与桌面音乐控件
- 在线音乐运行时（`music-runtime`，需额外下载）

### 系统集成

- 桌面图标收纳（把桌面图标收进盒子）
- 最小化动画（窗口最小化时飞向 Dock 图标）
- Liquid Glass 材质（D3D11 玻璃模糊）
- 高 DPI 适配、多显示器、窗口层级跟随（全屏游戏时自动避让）
- 开机自启、托盘常驻、自动更新检查

## 更新记录

### 1.8.4

- **恢复天气城市选择与任意城市搜索（#9）**：天气设置页新增「城市与地区」下拉（41 个常用城市）及「搜索任意城市」（内置离线匹配 + Open-Meteo / Nominatim 地理编码），支持任意国内外城市并安全持久化；修复手动刷新把已选城市重置回 `auto` 的问题；优化自动定位（首次运行多 IP 源分歧不再双双丢弃、直连不可达时回退系统代理并保持国家/时区校验、支持回退 Windows 默认位置）。
- **界面缩放上限放宽至 150%（#7）**：通用设置中的「缩放比例」由 `50%–75%` 放宽至 `50%–150%`，高缩放下窗口尺寸与位置自动约束在显示器工作区内，不溢出屏幕边缘；修复 DPI 变更与全屏切换时参考基准被压缩的问题，并在 2560×1600 等高分屏上同步支持全屏缩放。
- **修复灵动岛音乐组件不显示 PotPlayer 等本地播放器（#4）**：系统媒体会话（SMTC）改为枚举全部 `GetSessions()` 并优先选择正在播放的会话，保留手动暂停后的粘性焦点，同步控制目标并增加 `TryTogglePlayPauseAsync` 兜底；修复无 AUMID（「未知应用」）播放器被桌面音乐组件过滤的问题，自动排除 Lume 自身会话。
- **修复任务栏透明 `0x80070005` 拒绝访问与 `ProgramLog.dll` 崩溃（#2）**：暂存 `taskbar-runtime` 时自动清除下载压缩包继承的 `Zone.Identifier`（Mark of the Web）并为 `ExplorerTAP.dll` 及目录授予 `ALL APPLICATION PACKAGES` (`S-1-15-2-1`) 读取与执行 ACL；启动前主动检测 Lume 管理员提权与普通权限 `explorer.exe` 冲突，避免触发 `ProgramLog.dll` `0xc0000409` 快速失败崩溃；修复 30 秒看门狗误关透明导致 `pendingRecovery` 卡死的缺陷，并在任务栏设置页增加「重试接入」按钮与排查指引。
- **修复动态壁纸 `MPV_IPC_TIMEOUT` 与便携包缺失解密插件（#6）**：将冷启动 `loadfile`/`Ready` 阶段 IPC 超时从 1.2 秒放宽至 8 秒（总启动上限 20 秒），并将等待循环改为 `MsgWaitForMultipleObjects` 泵送全部线程消息，消除 `--wid` 跨进程同步消息卡顿；修复恢复重试退避计时偏移；CMake 与便携包默认随包打包 `wallpaper-runtime\lume-mpv-stream.dll`。
- **修复在线音乐 `music-runtime.json` 缺失报错与便携包支持（#5）**：区分「缺少/无效清单 (`runtime-descriptor-missing`)」与真实网络错误，自检同步检查清单文件；下载器支持从本 Fork Release 下载并校验 SHA-256 的 `LumeMusicRuntime-*.zip`，便携包自带完整 `music-runtime.json`。
- **修复官方壁纸断网恢复后卡黑卡（#8）**：官方目录离线失败后允许再次进入或网络恢复（`online` 事件）自动重试，离线缓存态与失败态均显示「重试」按钮，点击重试同时重新加载全部失败缩略图与首页轮播图，无需重启 Lume。

### 1.8.3

- **修复任务栏运行时销毁竞态与异常退出恢复**：`TaskbarRuntime::Restore()` 现与 `Shutdown()` 统一串行并等待工作线程退出，消除 UAF 风险；`RestoreVisibility` 在 HWND 失效或 Explorer 重启后主动触发 `RepairOrphans()`；卸载钩子同步兜底还原遗留的透明隐藏任务栏。
- **持久化保护用户原有系统自动隐藏设置**：完全隐藏模式关闭系统自动隐藏前先写入恢复日志并检查返回值，退出或关闭隐藏时准确还原；临时悬停唤出不再每次重写磁盘 `taskbar-state.json`，且 60ms 边缘采样与完整 `Tick()` 解耦。
- **全面强化完全隐藏边缘唤醒与 Dock 协同**：按实际任务栏窗口（含副屏 `Shell_SecondaryTrayWnd`）矩形、停靠边与 DPI 计算触发区，兼容开始菜单/托盘弹窗，全屏游戏自动抑制；修复 Dock `TaskbarRevealed` 位掩码与多屏检测，悬停底部 Dock 时不再误唤任务栏引发抖动。
- **消除 Dock 激活卡鼠标钩子与补齐 UWP 应用支持**：`BringForward()` 改为非阻塞 `PostMessageW(SC_RESTORE)` + `ShowWindowAsync`，避免阻塞 `WH_MOUSE_LL`；进程父链快照改为按需拍摄并校验进程创建时间防 PID 复用，同时解析 `ApplicationFrameHost.exe` 子进程让 UWP/商店应用正常显示在 Dock。
- **更新器安全加固**：更新源切换至本 Fork 仓库（拒绝上游域名静默覆盖），安装启动前强制 `WinVerifyTrust` Authenticode 签名校验并规范化 `/DIR="..."` 末尾反斜杠。
- **启动器与下载稳定性修复**：修复非 MSVC 构建丢 CLI 参数、仅消费前置 `--dry-run`/`--check`/`-n`（不拦截 `--` 及主程序参数）、日志改为 UTF-8 且自动轮转；修复壁纸断点续传末尾字节 416 Range 越界与天气重复 `User-Agent` 头。
- **版本统一与 AGPL-3.0 合规**：统一全仓版本号至 `1.8.3`，关于页展示 AGPL-3.0 协议与本 Fork 源码地址，安装包与打包脚本补齐根目录 `LICENSE`、`THIRD-PARTY.md` 与 `SOURCE-REVISION.txt`。

### 1.8.2

- **修好「鼠标压到底边叫不出任务栏」**：完全隐藏时，边缘唤醒的轮询原本和透明内核共用一个 worker，内核一报错（最常见是与 TranslucentTB 冲突，`error=conflict`）就进入退避，六次之后 `MsgWaitForMultipleObjectsEx` 以 `INFINITE` 睡死，任务栏再也唤不出来。现在这条链路独立按 60ms 采样光标，内核失败照常唤出。
- **看门狗不再把隐藏一起关掉**：以前三次掉线或 30 秒起不来会把「透明 + 自动隐藏 + 启用」全关，任务栏从"隐藏"变成"既看不见也唤不出"。现在只关透明，完全隐藏与边缘唤醒保留。
- **冲突立即降级为「只隐藏不透明」**：检测到 `error=conflict`（TranslucentTB 等）直接关掉透明内核，不再等 30 秒看门狗。
- **恢复不再「假成功」**：`RestoreVisibility` 以前在窗口身份 tuple 对不上时直接当 `Gone` 并删掉隐藏记录，任务栏被永久留在 `alpha=0`；现在只要窗口还是任务栏窗口就照常还原。
- 触底触发线 5px → 8px，压到底边更容易叫出来。

实测（本机，TranslucentTB 2026.2 同时运行）：光标压底边 **70ms 唤出**，移开 **50ms 收回**。

### 1.8.1

- **修复透明/自动隐藏自己关闭**：Explorer 重建任务栏、切全屏、切换桌面时，这一拍可能枚举不到任务栏窗口（日志 `error=8`，即 `Discover`）。旧看门狗把它当成内核掉线，5 分钟内凑够 3 次就永久关闭透明与自动隐藏。现在只对真正的内核退出/重启计数，瞬时状态不计。

### 1.8.0

- **任务栏透明与自动隐藏可以同时使用**
  之前两个功能一起开时，鼠标移到底边任务栏不弹出：透明由内核注入 XAML 实现，自动隐藏由 Windows 管理，两者在同一个任务栏窗口上抢状态。现在隐藏改由外壳接管——任务栏窗口保留（分层透明 + alpha 0），不再 `SW_HIDE`，内核不会因为窗口消失而掉线；光标进入屏幕最底 5px 唤出，离开即收起。
- **Dock 与任务栏互不遮挡**
  任务栏隐藏时 Dock 贴屏幕底边；任务栏真正显示出来时（原生模式或被唤出），Dock 自动让到工作区底边避让，避免点击落到任务栏上。
- **修复 Steam 等程序点 Dock 图标打不开**
  还原最小化窗口改走 `WM_SYSCOMMAND/SC_RESTORE` 并等待重试——被最小化钩子寄存到屏幕外（-32000）的窗口对外部 `ShowWindow(SW_RESTORE)` 没有反应。另外 `steamwebhelper.exe` 这类界面子进程按父进程链归到 `steam.exe`，Dock 能正确识别运行状态。
- **任务栏掉线保护**
  5 分钟内连续 3 次掉线、或内核 30 秒未就绪，自动退回原生任务栏并持久化，日志分类 `taskbar-flap`。

<details>
<summary>更早版本</summary>

- **1.1.7**：修复任务栏点击无响应；新增掉线看门狗与 `taskbar-flap` 日志。

</details>

## 下载与安装

1. 到 [Releases](https://github.com/hl243163-rgb/Lumedesktop/releases/latest) 下载 `Lume-1.8.4-win-x64.zip`
2. 解压到任意目录（路径带空格也可以）
3. 运行 `Lume\LumeLauncher.exe`（它只做一件事：把启动转交给同目录的 `LumeShell.exe`，等价于直接运行 `LumeShell.exe`）

配置与日志**不在程序目录**，而在 `%LOCALAPPDATA%\Lume\`，详见「[数据与卸载](#数据与卸载)」。

校验值见 Release 里的 `SHA256SUMS.txt`。

> 便携包已内置 `wallpaper-runtime\lume-mpv-stream.dll` 与 `music-runtime.json`（首次使用在线音乐时可自动从本仓库 Release 下载并校验 `LumeMusicRuntime-*.zip`）。如需动态视频壁纸，只需把 Windows x64 版 `mpv.exe` 放入解压目录下的 `wallpaper-runtime\` 即可。

## 使用要点

**任务栏透明 + 自动隐藏**

Lume 设置 → 任务栏美化：

- 任务栏透明化：开
- 自动隐藏任务栏：开
- 隐藏行为：选「完全隐藏」（这是外壳接管的隐藏方式，也是透明与隐藏能共存的关键）

之后鼠标碰任务栏所在屏幕边缘约 8px（按 DPI 缩放）会把任务栏叫出来，移开自动收起；打开开始菜单或托盘弹窗时保持可见，全屏游戏时自动抑制。

**Dock 贴底**

Dock 设置 → 位置：贴底、居中。任务栏隐藏时 Dock 就在屏幕最下方；任务栏被唤出时 Dock 会自动上移一格避让，两边都能点。

**想让某个最小化的窗口回来**

点 Dock 上对应的图标；被最小化动画寄存到屏幕外的窗口会通过 `SC_RESTORE` 正常还原。

## 构建

Windows 10/11 x64，VS 2022 生成工具（MSVC 14.44）+ Windows SDK 10.0.26100 + CMake + Ninja：

```bat
chcp 65001
cd native-rebuild
cmake --preset windows-release
cmake --build --preset windows-release
```

产物在 `build-artifacts/native-rebuild/release/`。首次配置时 CMake 会从 nuget.org 下载固定版本的 WebView2 SDK（1.0.2903.40，带 SHA-256 校验），离线环境的手动放置方法见 [BUILDING.md](BUILDING.md)。

## 目录结构

| 路径 | 内容 |
|---|---|
| `native-rebuild/` | 客户端源码（`apps/shell` 外壳、`platform/windows` 平台层、`core` 业务逻辑、`ui` 界面资源） |
| `native-rebuild/core/taskbar` | 任务栏状态、隐藏/透明控制 |
| `native-rebuild/platform/windows/dock` | Dock、启动台、最小化动画目标 |
| `native-rebuild/platform/windows/taskbar` | 任务栏内核通信、光效与隐藏实现 |
| `showcase/` | 演示素材（概览图、动效 GIF） |
| `BUILDING.md` | 构建与测试说明 |
| `THIRD-PARTY.md` | 第三方组件清单 |
| `SOURCE-REVISION.txt` | 本仓库版本与上游对应关系 |

## 数据与卸载

- 配置与日志：`%LOCALAPPDATA%\Lume\`（`taskbar-state.json`、`dock-preferences.json`、`Diagnostics\lume.log`；启动器的 `Diagnostics\lume-launcher.log` 记录它把启动转交给了哪个进程）
- 便携包：直接删除解压目录；安装版用自带卸载程序
- 退出前建议在设置里把「任务栏透明」「自动隐藏」关掉，避免残留隐藏状态

## 常见问题

**任务栏点了没反应？**
先看 `%LOCALAPPDATA%\Lume\Diagnostics\lume.log` 里有没有 `taskbar-flap: fallback=hide-only`（保留隐藏、关闭透明）或 `taskbar-flap: fallback=native`（退回原生任务栏）——那是掉线保护触发了自动降级，任务栏已恢复可点击。想重新开启：设置里重新打开任务栏美化。

**透明开了但任务栏不出现/不收起？**
隐藏行为要选「完全隐藏」；选「自动隐藏」会交给 Windows 管理，和透明内核会抢状态。

**点 Dock 图标没反应？**
1.8.0 已修复 Steam 这类界面跑在子进程里的程序；如果还有别的程序这样，看日志里是否出现 `activate name=... result=launch`，可以把程序名反馈上来。

**双击 LumeLauncher.exe 没反应？**

正常情况下它把启动交给同目录的 `LumeShell.exe` 后自己就退出了，所以任务管理器里看不到它——这是预期行为，不是启动失败。如果窗口没起来：

1. 直接双击同一目录的 `LumeShell.exe`；
2. 看 `%LOCALAPPDATA%\Lume\Diagnostics\lume-launcher.log`：成功会有一行 `forwarded: ...`，失败会写明 `missing ...`（包不完整）或 `CreateProcess error=...`；
3. 只想确认启动器能否找到主程序，在命令行跑 `LumeLauncher.exe --dry-run`，退出码 0 就是找到了。

**全屏游戏里 Dock 会挡画面吗？**
不会。全屏窗口激活时 Dock 与组件会自动避让。

**更新检查提示有新版本？**
更新检查固定指向本 Fork 仓库（`hl243163-rgb/Lumedesktop`），静默安装前强制核验 SHA-256 与 Authenticode 数字签名（未签名安装包将被拒绝静默执行）；如需关闭提醒，可在设置里关掉「更新提醒」。

## 许可

[AGPL-3.0](LICENSE)。本项目基于 [HloongDev/Lumedesktop](https://github.com/HloongDev/Lumedesktop)（AGPL-3.0）继续开发，界面与内核的第三方组件见 [THIRD-PARTY.md](THIRD-PARTY.md)。
# Lume Desktop 1.8.0

Windows 桌面美化客户端：静态/动态壁纸、桌面组件、任务栏美化、Dock、启动台、灵动岛、音乐播放与歌词。

当前版本 **1.8.0**，Windows 10/11 x64。

## 更新

### 1.8.0

- **任务栏透明与自动隐藏可以同时使用**：隐藏改由外壳接管，任务栏窗口保留（分层透明 + alpha 0），不再 `SW_HIDE`，透明内核不会掉线；光标进入屏幕最底 5px 唤出，离开即收起。
- **Dock 与任务栏互不遮挡**：任务栏隐藏时 Dock 贴屏幕底边，任务栏显示时 Dock 让到工作区底边避让，避免点击落到任务栏上。
- **修复 Steam 等程序点 Dock 图标打不开**：还原窗口改走 `WM_SYSCOMMAND/SC_RESTORE` 并等待重试（被最小化钩子寄存到 -32000 的窗口对外部 `ShowWindow` 无反应）；`steamwebhelper.exe` 这类界面进程按父进程链归到 `steam.exe`，Dock 能正确识别运行状态。
- **任务栏掉线保护**：5 分钟内连续 3 次掉线、或核心 30 秒未就绪，自动退回原生任务栏并持久化关闭，日志分类 `taskbar-flap`。
- 版本号同步到 1.8.0。

### 1.1.7

- 修复任务栏点击无响应（掉线看门狗 + `taskbar-flap` 日志）。

## 下载

- `Lume-1.8.0-win-x64.zip`（Windows x64 便携包，约 35 MB）
- 校验值见 Release 中的 `SHA256SUMS.txt`

便携包不含 `wallpaper-runtime`（mpv）与在线音乐运行时；需要动态壁纸/在线音乐时，从已安装的 Lume 目录复制对应文件夹。

## 构建

Windows 10/11 x64，VS 2022 Build Tools（MSVC 14.44）+ Windows SDK 10.0.26100 + CMake + Ninja。

```bat
cd native-rebuild
cmake --preset windows-release
cmake --build --preset windows-release
```

产物在 `build-artifacts/native-rebuild/release/`。详见 [BUILDING.md](BUILDING.md)。

## 目录

| 入口 | 内容 |
|---|---|
| `native-rebuild/` | 客户端源码、资源、测试与构建脚本 |
| `showcase/` | 演示素材 |
| `BUILDING.md` | 构建与测试说明 |
| `SOURCE-REVISION.txt` | 本仓库版本与提交信息 |

## 许可

AGPL-3.0（见 [LICENSE](LICENSE)）。基于 Lume 开源项目（AGPL-3.0）继续开发。

# Lume Desktop 1.1.7

Windows 桌面美化客户端：静态/动态壁纸、桌面组件、任务栏美化、Dock、启动台、灵动岛、音乐播放与歌词。

当前版本 **1.1.7**，Windows 10/11 x64。

## 更新

### 1.1.7

- **修复任务栏点击无响应**：任务栏按钮点击后窗口不出来、只能靠 Win+Tab 找回的问题。
  - 任务栏核心新增掉线看门狗：5 分钟内连续 3 次掉线，或核心 30 秒未就绪，自动退回系统原生任务栏并持久化关闭，点击立即恢复。
  - 新增诊断日志分类 `taskbar-flap`（`count=` 与 `fallback=native`）。
- 版本号同步到 1.1.7。

## 下载

- `Lume-1.1.7-win-x64.zip`（Windows x64 便携包，约 35 MB）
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

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Lume 启动器：把一次启动转发给同目录的主程序 LumeShell.exe。
//
// 分工刻意拆开：
//   - QuoteArgument / ComposeCommandLine / BuildForwardPlan 是纯函数，只拼路径和查
//     存在性，不创建进程，便于单元测试在无副作用的前提下去验证转发行为；
//   - LaunchShell 才真正调用 CreateProcessW；
//   - Run 组合两者并按退出码约定回报结果。
//
// 主程序的单实例激活由 LumeShell 自己负责（互斥体 Local\LumeNativeShell1021 +
// TrayOpenMessage），启动器不重复实现，直接拉起即可。
namespace lume::launcher {

// 启动器退出码约定：0 成功，2 找不到主程序，3 创建进程失败。
inline constexpr int kExitOk = 0;
inline constexpr int kExitShellMissing = 2;
inline constexpr int kExitSpawnFailed = 3;

enum class PlanStatus {
    Ready,               // 主程序存在，可以转发
    LauncherPathUnknown, // 拿不到启动器自身所在目录
    ShellMissing         // 同目录没有 LumeShell.exe
};

struct ForwardPlan {
    PlanStatus status = PlanStatus::LauncherPathUnknown;
    std::wstring executable;       // LumeShell.exe 的绝对路径
    std::wstring workingDirectory; // 主程序的工作目录
    std::wstring commandLine;      // 含 argv[0] 的完整命令行
};

// 启动器日志单文件大小上限（字节）；超过后轮转至 .1。
inline constexpr std::uint64_t kMaxLauncherLogBytes = 256u * 1024u;

// 启动器自己的开关（--dry-run / --check / -n），仅在首个非启动器参数或 "--" 之前有效。
bool IsLauncherOwnFlag(std::wstring_view value) noexcept;

// 去掉启动器自己的前置开关（以及可选的前置 "--" 分隔符），其余原样透传给主程序。
std::vector<std::wstring> ForwardableArguments(const std::vector<std::wstring>& arguments);

// 按 MSVC CRT 的解析口径给单个参数加引号；不需要引号时原样返回。
std::wstring QuoteArgument(std::wstring_view value);

// 把可执行文件路径与参数拼成命令行，argv[0] 同样加引号。
std::wstring ComposeCommandLine(std::wstring_view executable,
                                const std::vector<std::wstring>& arguments);

// 由启动器所在目录与参数生成转发计划；目录显式传入，便于测试与排障。
ForwardPlan BuildForwardPlan(std::wstring_view launcherDirectory,
                             const std::vector<std::wstring>& arguments);

// 追加一行 UTF-8 启动器日志到指定路径，超出上限时轮转至 <path>.1。
bool AppendLauncherLogToPath(std::wstring_view path, std::wstring_view line,
                             std::uint64_t maxBytes = kMaxLauncherLogBytes);

// 追加一行 UTF-8 启动器日志到 %LOCALAPPDATA%\Lume\Diagnostics\lume-launcher.log。
// 测试构建（LUME_NATIVE_TESTING）下不触碰真实的 %LOCALAPPDATA%；日志写不出来只返回 false。
bool AppendLauncherLog(std::wstring_view line);

// 真正拉起主程序。返回 0 表示已交给主程序，否则是 CreateProcessW 的 Win32 错误码。
int LaunchShell(const ForwardPlan& plan);

// 启动器主流程：校验计划、处理 --dry-run、转发。
// 测试构建（LUME_NATIVE_TESTING）下不创建进程，也不弹窗，只按计划状态回报退出码。
int Run(std::wstring_view launcherDirectory, const std::vector<std::wstring>& arguments);

}  // namespace lume::launcher

int RunLauncher(int argc, wchar_t** argv);

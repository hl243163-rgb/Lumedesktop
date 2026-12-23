#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "apps/launcher/lume_launcher.h"

int RunLauncher(int argc, wchar_t** argv);
int RunShell(int argc, wchar_t** argv);
int RunMusicHost(int argc, wchar_t** argv);

namespace {

int failures = 0;

// 不用 assert：Release 构建会定义 NDEBUG，断言被编译掉后变量就变成"未使用"，
// 而本项目开了 /W4 /WX，那样反而编译不过。这里始终求值并统计失败数。
void Check(bool condition, const char* description) {
    if (condition) return;
    ++failures;
    std::fprintf(stderr, "FAILED: %s\n", description);
}

const std::vector<std::wstring> kNoArguments;

}  // namespace

int main() {
    wchar_t* argv[] = {nullptr};
    (void)argv;

    // 各入口在测试构建下都不启动真实界面。
    Check(RunLauncher(0, argv) == 0, "RunLauncher 测试构建返回 0");
    Check(RunShell(0, argv) == 0, "RunShell 测试构建返回 0");
    Check(RunMusicHost(0, argv) == 0, "RunMusicHost 测试构建返回 0");

    using lume::launcher::AppendLauncherLogToPath;
    using lume::launcher::BuildForwardPlan;
    using lume::launcher::ComposeCommandLine;
    using lume::launcher::ForwardableArguments;
    using lume::launcher::kExitOk;
    using lume::launcher::kExitShellMissing;
    using lume::launcher::PlanStatus;
    using lume::launcher::QuoteArgument;
    using lume::launcher::Run;

    // 启动器的职责是把启动转发给同目录的 LumeShell.exe，
    // 因此验收标准是"参数原样传给主程序"，而不是"RunLauncher 返回 0"。
    Check(QuoteArgument(L"plain") == L"plain", "普通参数不加引号");
    Check(QuoteArgument(L"") == L"\"\"", "空参数要包一层引号");
    Check(QuoteArgument(L"--tray-only") == L"--tray-only", "开关参数原样透传");
    Check(QuoteArgument(L"a b") == L"\"a b\"", "含空格必须加引号");
    Check(QuoteArgument(L"C:\\Program File\\System\\Lume") == L"\"C:\\Program File\\System\\Lume\"",
        "含空格的安装路径要加引号");
    Check(QuoteArgument(L"a\"b") == L"\"a\\\"b\"", "参数内的引号按 CRT 规则转义");
    Check(QuoteArgument(L"a\\b") == L"a\\b", "无反斜杠歧义时不加引号");
    Check(QuoteArgument(L"a b\\") == L"\"a b\\\\\"", "结尾反斜杠要成对转义");

    Check(ComposeCommandLine(L"LumeShell.exe", kNoArguments) == L"LumeShell.exe",
        "无参数时命令行只有程序名");

    const std::vector<std::wstring> login = {L"--login-callback", L"lume://login/?a=1&b=2"};
    Check(ComposeCommandLine(L"C:\\Lume\\LumeShell.exe", login) ==
            L"C:\\Lume\\LumeShell.exe --login-callback lume://login/?a=1&b=2",
        "协议回调参数原样拼接");

    const std::vector<std::wstring> spaced = {L"--path", L"C:\\有 空格\\目录"};
    Check(ComposeCommandLine(L"C:\\Lume\\LumeShell.exe", spaced) ==
            L"C:\\Lume\\LumeShell.exe --path \"C:\\有 空格\\目录\"",
        "含中文与空格的参数正确加引号");

    // 计划解析只拼路径、查存在性，不产生启动副作用。
    const auto missingShell = BuildForwardPlan(L"Z:\\lume-does-not-exist", kNoArguments);
    Check(missingShell.status == PlanStatus::ShellMissing, "缺少主程序时状态为 ShellMissing");
    Check(!missingShell.executable.empty(), "即使缺少也要给出目标路径供排障");
    Check(missingShell.executable.find(L"LumeShell.exe") != std::wstring::npos,
        "目标固定为 LumeShell.exe");

    const auto unresolved = BuildForwardPlan(L"", kNoArguments);
    Check(unresolved.status == PlanStatus::LauncherPathUnknown, "目录未知时状态正确");

    // 启动器自己的前置开关不能漏给主程序，但在 "--" 或主程序参数之后必须原样保留。
    const std::vector<std::wstring> dryRunArguments = {L"--dry-run"};
    const auto dryRunPlan = BuildForwardPlan(L"Z:\\lume-does-not-exist", dryRunArguments);
    Check(dryRunPlan.commandLine.find(L"--dry-run") == std::wstring::npos,
        "--dry-run 作为前置开关由启动器消费，不转发给主程序");

    const std::vector<std::wstring> afterSeparator = {L"--", L"--dry-run", L"-n"};
    Check(ForwardableArguments(afterSeparator) == std::vector<std::wstring>{L"--dry-run", L"-n"},
        "-- 之后的 --dry-run 与 -n 必须原样透传给主程序");

    const std::vector<std::wstring> insideShellArgs = {L"--login-callback", L"-n", L"--check"};
    Check(ForwardableArguments(insideShellArgs) == insideShellArgs,
        "主程序参数之后的 -n / --check 不得被启动器拦截");

    const std::vector<std::wstring> leadingAndForwarded = {L"--check", L"--tray-only", L"-n"};
    Check(ForwardableArguments(leadingAndForwarded) == std::vector<std::wstring>{L"--tray-only", L"-n"},
        "仅消费前置启动器开关，保留主程序自带参数");

    // 找不到主程序时要返回可诊断的非零退出码，而不是静默的 0。
    Check(Run(L"Z:\\lume-does-not-exist", kNoArguments) == kExitShellMissing,
        "缺少 LumeShell.exe 时返回非 0");
    Check(Run(L"", kNoArguments) == kExitShellMissing, "目录未知时返回非 0");

    // 测试构建下 Run() 面对存在的 LumeShell.exe 也不应拉起真实进程，并校验 UTF-8 日志与轮转。
    {
        namespace fs = std::filesystem;
        const auto tempDir = fs::temp_directory_path() / L"lume-launcher-smoke-test";
        std::error_code ec;
        fs::remove_all(tempDir, ec);
        fs::create_directories(tempDir, ec);
        {
            std::ofstream dummyShell(tempDir / L"LumeShell.exe", std::ios::binary);
            dummyShell << "fixture";
        }
        const auto readyPlan = BuildForwardPlan(tempDir.wstring(), {L"--tray-only"});
        Check(readyPlan.status == PlanStatus::Ready, "存在 LumeShell.exe 时计划状态为 Ready");
        Check(Run(tempDir.wstring(), {L"--tray-only"}) == kExitOk,
            "测试构建下 Run() 对 Ready 计划直接返回成功且不拉起进程");

        const auto logPath = tempDir / L"launcher.log";
        Check(AppendLauncherLogToPath(logPath.wstring(), L"中文日志 ok", 128),
            "写入第一条 UTF-8 启动器日志");
        {
            std::ifstream in(logPath, std::ios::binary);
            const std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
            Check(bytes.find('\0') == std::string::npos, "日志为 UTF-8 而非 UTF-16LE");
            Check(bytes.find("ok\r\n") != std::string::npos, "UTF-8 日志包含预期正文");
        }
        Check(AppendLauncherLogToPath(logPath.wstring(), std::wstring(140, L'x'), 128),
            "超限写入触发日志轮转");
        Check(fs::exists(fs::path(logPath.wstring() + L".1")), "旧日志轮转到 .1 备份文件");
        fs::remove_all(tempDir, ec);
    }

    if (failures != 0) std::fprintf(stderr, "smoke: %d 项失败\n", failures);
    return failures == 0 ? 0 : 1;
}

#include <cassert>
#include <cstdio>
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
    assert(RunLauncher(0, argv) == 0);
    assert(RunShell(0, argv) == 0);
    assert(RunMusicHost(0, argv) == 0);

    using lume::launcher::BuildForwardPlan;
    using lume::launcher::ComposeCommandLine;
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

    // 启动器自己的开关不能漏给主程序。
    const std::vector<std::wstring> dryRunArguments = {L"--dry-run"};
    const auto dryRunPlan = BuildForwardPlan(L"Z:\\lume-does-not-exist", dryRunArguments);
    Check(dryRunPlan.commandLine.find(L"--dry-run") == std::wstring::npos,
        "--dry-run 由启动器消费，不转发给主程序");

    // 找不到主程序时要返回可诊断的非零退出码，而不是静默的 0。
    Check(Run(L"Z:\\lume-does-not-exist", kNoArguments) == kExitShellMissing,
        "缺少 LumeShell.exe 时返回非 0");
    Check(Run(L"", kNoArguments) == kExitShellMissing, "目录未知时返回非 0");

    if (failures != 0) std::fprintf(stderr, "smoke: %d 项失败\n", failures);
    return failures == 0 ? 0 : 1;
}

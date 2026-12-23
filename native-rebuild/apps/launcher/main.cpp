#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "lume_launcher.h"

namespace lume::launcher {
namespace {

constexpr wchar_t kShellFileName[] = L"LumeShell.exe";
constexpr wchar_t kLauncherLogName[] = L"lume-launcher.log";
constexpr std::size_t kMaxModulePath = 32768;

std::wstring ModuleFilePath() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length =
            GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < static_cast<DWORD>(buffer.size())) {
            buffer.resize(length);
            return buffer;
        }
        if (buffer.size() >= kMaxModulePath) return {};
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring ParentDirectory(std::wstring_view path) {
    const auto slash = path.find_last_of(L"\\/");
    if (slash == std::wstring_view::npos) return {};
    return std::wstring(path.substr(0, slash));
}

bool FileExists(std::wstring_view path) {
    if (path.empty()) return false;
    const std::wstring buffer(path);
    const DWORD attributes = GetFileAttributesW(buffer.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring JoinPath(std::wstring_view directory, std::wstring_view name) {
    if (directory.empty()) return std::wstring(name);
    std::wstring joined(directory);
    if (joined.back() != L'\\' && joined.back() != L'/') joined.push_back(L'\\');
    joined.append(name);
    return joined;
}

std::wstring PadTwo(unsigned value) {
    const std::wstring text = std::to_wstring(value);
    return text.size() < 2 ? L"0" + text : text;
}

std::wstring LocalTimeStamp() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    return std::to_wstring(now.wYear) + L"-" + PadTwo(now.wMonth) + L"-" + PadTwo(now.wDay) +
        L" " + PadTwo(now.wHour) + L":" + PadTwo(now.wMinute) + L":" + PadTwo(now.wSecond) + L" ";
}

#if !defined(LUME_NATIVE_TESTING)
std::wstring LauncherLogPath() {
    PWSTR known = nullptr;
    std::wstring root;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &known)) &&
        known != nullptr) {
        root = known;
    }
    CoTaskMemFree(known);
    if (root.empty()) return {};
    root += L"\\Lume";
    CreateDirectoryW(root.c_str(), nullptr);
    root += L"\\Diagnostics";
    CreateDirectoryW(root.c_str(), nullptr);
    return root + L"\\" + kLauncherLogName;
}
#endif

std::string WideToUtf8(std::wstring_view wide) {
    if (wide.empty()) return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
        nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) return {};
    std::string utf8(static_cast<std::size_t>(bytes), '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
            utf8.data(), bytes, nullptr, nullptr) != bytes) {
        return {};
    }
    return utf8;
}

struct ParsedArguments {
    bool dryRun = false;
    std::vector<std::wstring> forwarded;
};

ParsedArguments ParseArguments(const std::vector<std::wstring>& arguments) {
    ParsedArguments parsed;
    parsed.forwarded.reserve(arguments.size());
    bool acceptOwnFlags = true;
    for (const auto& argument : arguments) {
        if (acceptOwnFlags) {
            if (argument == L"--") {
                acceptOwnFlags = false;
                continue;
            }
            if (IsLauncherOwnFlag(argument)) {
                parsed.dryRun = true;
                continue;
            }
            // 一旦遇到主程序参数，停止拦截后续所有参数（防止吞掉主程序的 -n / --dry-run）。
            acceptOwnFlags = false;
        }
        parsed.forwarded.push_back(argument);
    }
    return parsed;
}

// 失败时给用户一句能看懂的话；测试构建不弹窗，免得卡住自动验证。
void ReportFailure(std::wstring_view message) {
#if defined(LUME_NATIVE_TESTING)
    (void)message;
#else
    const std::wstring text(message);
    MessageBoxW(nullptr, text.c_str(), L"Lume", MB_ICONERROR | MB_OK);
#endif
}

}  // namespace

bool IsLauncherOwnFlag(std::wstring_view value) noexcept {
    return value == L"--dry-run" || value == L"--check" || value == L"-n";
}

std::vector<std::wstring> ForwardableArguments(const std::vector<std::wstring>& arguments) {
    return ParseArguments(arguments).forwarded;
}

std::wstring QuoteArgument(std::wstring_view value) {
    bool needsQuotes = value.empty();
    if (!needsQuotes) {
        for (const auto ch : value) {
            if (ch == L' ' || ch == L'\t' || ch == L'"') {
                needsQuotes = true;
                break;
            }
        }
    }
    if (!needsQuotes) return std::wstring(value);

    std::wstring quoted;
    quoted.reserve(value.size() + 8);
    quoted.push_back(L'"');
    std::size_t backslashes = 0;
    for (const auto ch : value) {
        if (ch == L'\\') {
            ++backslashes;
            continue;
        }
        if (ch == L'"') {
            // 引号前的反斜杠要成对翻倍，再加一个转义引号本身。
            quoted.append(backslashes * 2 + 1, L'\\');
            quoted.push_back(L'"');
        } else {
            quoted.append(backslashes, L'\\');
            quoted.push_back(ch);
        }
        backslashes = 0;
    }
    // 收尾引号前的反斜杠同样要成对，否则会把引号本身转义掉。
    quoted.append(backslashes * 2, L'\\');
    quoted.push_back(L'"');
    return quoted;
}

std::wstring ComposeCommandLine(std::wstring_view executable,
                                const std::vector<std::wstring>& arguments) {
    std::wstring commandLine = QuoteArgument(executable);
    for (const auto& argument : arguments) {
        commandLine.push_back(L' ');
        commandLine.append(QuoteArgument(argument));
    }
    return commandLine;
}

ForwardPlan BuildForwardPlan(std::wstring_view launcherDirectory,
                             const std::vector<std::wstring>& arguments) {
    ForwardPlan plan;
    if (launcherDirectory.empty()) {
        plan.status = PlanStatus::LauncherPathUnknown;
        return plan;
    }

    plan.workingDirectory = std::wstring(launcherDirectory);
    plan.executable = JoinPath(launcherDirectory, kShellFileName);
    plan.commandLine = ComposeCommandLine(plan.executable, ForwardableArguments(arguments));
    plan.status = FileExists(plan.executable) ? PlanStatus::Ready : PlanStatus::ShellMissing;
    return plan;
}

bool AppendLauncherLogToPath(std::wstring_view pathView, std::wstring_view line,
                             std::uint64_t maxBytes) {
    if (pathView.empty()) return false;
    const std::wstring path(pathView);

    std::wstring entry = LocalTimeStamp();
    entry.append(line);
    entry.append(L"\r\n");
    const std::string utf8 = WideToUtf8(entry);
    if (utf8.empty()) return false;

    if (maxBytes > 0) {
        WIN32_FILE_ATTRIBUTE_DATA attrs{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attrs) != FALSE) {
            const std::uint64_t existing =
                (static_cast<std::uint64_t>(attrs.nFileSizeHigh) << 32) | attrs.nFileSizeLow;
            if (existing + utf8.size() > maxBytes) {
                const std::wstring rotated = path + L".1";
                MoveFileExW(path.c_str(), rotated.c_str(), MOVEFILE_REPLACE_EXISTING);
            }
        }
    }

    const HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER zero{};
    SetFilePointerEx(file, zero, nullptr, FILE_END);
    const DWORD bytes = static_cast<DWORD>(utf8.size());
    DWORD written = 0;
    const bool ok =
        WriteFile(file, utf8.data(), bytes, &written, nullptr) != FALSE && written == bytes;
    if (ok) FlushFileBuffers(file);
    CloseHandle(file);
    return ok;
}

bool AppendLauncherLog(std::wstring_view line) {
#if defined(LUME_NATIVE_TESTING)
    (void)line;
    return true;
#else
    return AppendLauncherLogToPath(LauncherLogPath(), line, kMaxLauncherLogBytes);
#endif
}

int LaunchShell(const ForwardPlan& plan) {
    if (plan.status != PlanStatus::Ready) return static_cast<int>(ERROR_FILE_NOT_FOUND);

    // CreateProcessW 可能就地改写命令行缓冲区，必须传可写内存。
    std::wstring commandLine = plan.commandLine;
    STARTUPINFOW startup{};
    startup.cb = static_cast<DWORD>(sizeof(startup));
    PROCESS_INFORMATION process{};

    const BOOL created = CreateProcessW(plan.executable.c_str(), commandLine.data(),
        nullptr, nullptr, FALSE, 0, nullptr,
        plan.workingDirectory.empty() ? nullptr : plan.workingDirectory.c_str(),
        &startup, &process);
    if (!created) return static_cast<int>(GetLastError());

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return kExitOk;
}

int Run(std::wstring_view launcherDirectory, const std::vector<std::wstring>& arguments) {
    const ParsedArguments parsed = ParseArguments(arguments);
    const ForwardPlan plan = BuildForwardPlan(launcherDirectory, arguments);

    if (plan.status == PlanStatus::LauncherPathUnknown) {
        AppendLauncherLog(L"failed: launcher directory unresolved");
        ReportFailure(L"无法确定 Lume 的安装目录，启动已取消。请直接运行同目录的 LumeShell.exe。");
        return kExitShellMissing;
    }

    if (plan.status != PlanStatus::Ready) {
        AppendLauncherLog(L"failed: missing " + plan.executable);
        ReportFailure(L"同目录下找不到 LumeShell.exe。\n\n请确认 Lume 已完整解压后再运行，"
                      L"或直接运行解压目录里的 LumeShell.exe。");
        return kExitShellMissing;
    }

    if (parsed.dryRun) {
        // 只报告解析结果：给安装校验和排障用，不产生第二个进程。
        AppendLauncherLog(L"dry-run ok: " + plan.executable);
        const std::wstring debug = L"lume-launcher target=" + plan.executable + L"\n";
        OutputDebugStringW(debug.c_str());
        return kExitOk;
    }

#if defined(LUME_NATIVE_TESTING)
    // 测试构建下不拉起真实 LumeShell.exe，按计划状态返回即可。
    return kExitOk;
#else
    const int error = LaunchShell(plan);
    if (error != 0) {
        AppendLauncherLog(L"failed: CreateProcess error=" + std::to_wstring(error));
        ReportFailure(L"无法启动 LumeShell.exe（错误码 " + std::to_wstring(error) +
                      L"）。\n\n详细记录见 %LOCALAPPDATA%\\Lume\\Diagnostics\\lume-launcher.log");
        return kExitSpawnFailed;
    }

    AppendLauncherLog(L"forwarded: " + plan.commandLine);
    return kExitOk;
#endif
}

}  // namespace lume::launcher

int RunLauncher(int argc, wchar_t** argv) {
    std::vector<std::wstring> arguments;
    if (argv != nullptr) {
        for (int index = 1; index < argc; ++index) {
            if (argv[index] == nullptr) continue;
            arguments.emplace_back(argv[index]);
        }
    }

    const std::wstring directory =
        lume::launcher::ParentDirectory(lume::launcher::ModuleFilePath());

#if defined(LUME_NATIVE_TESTING)
    // 测试构建不拉起真实界面；转发契约由纯函数断言覆盖。
    (void)arguments;
    (void)directory;
    return lume::launcher::kExitOk;
#else
    return lume::launcher::Run(directory, arguments);
#endif
}

#ifndef LUME_NATIVE_TESTING
#if defined(_MSC_VER)
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return RunLauncher(__argc, __wargv);
}
#else
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const int code = RunLauncher(argv ? argc : 0, argv);
    if (argv) LocalFree(argv);
    return code;
}
#endif
#endif

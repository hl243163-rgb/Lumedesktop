#include "platform/windows/taskbar/taskbar_runtime.h"
#include "platform/windows/taskbar/taskbar_port.h"
#include "platform/windows/taskbar/taskbar_watch.h"
#include "platform/windows/lume_window_ids.h"
#include "platform/windows/local_settings_file_store.h"
#include "platform/windows/diagnostics/runtime_log.h"
#include <shellapi.h>
#include <algorithm>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>

namespace lume::platform::windows {
namespace {
constexpr ULONGLONG ClassicMaintainMs = 100;
// 全隐藏模式下边缘唤醒的采样节拍。这条链路不依赖透明内核，
// 内核失败/退避时也必须继续跑，否则任务栏会永久唤不出来。
constexpr DWORD EdgePollMs = 60;

bool IsShellUiProcess(DWORD pid) {
    if (!pid) return false;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    wchar_t path[32768]{};
    DWORD size = 32768;
    const bool ok = QueryFullProcessImageNameW(process, 0, path, &size) != FALSE;
    CloseHandle(process);
    if (!ok) return false;
    const auto name = std::filesystem::path(path).filename().wstring();
    return _wcsicmp(name.c_str(), L"explorer.exe") == 0 ||
        _wcsicmp(name.c_str(), L"StartMenuExperienceHost.exe") == 0 ||
        _wcsicmp(name.c_str(), L"ShellExperienceHost.exe") == 0 ||
        _wcsicmp(name.c_str(), L"SearchHost.exe") == 0 ||
        _wcsicmp(name.c_str(), L"SearchApp.exe") == 0;
}

bool TrayInteractionActive() {
    if (const HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr)) {
        const DWORD trayThread = GetWindowThreadProcessId(tray, nullptr);
        GUITHREADINFO gui{};
        gui.cbSize = sizeof(gui);
        if (trayThread && GetGUIThreadInfo(trayThread, &gui) &&
            (gui.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE)) != 0) {
            return true;
        }
    }
    const auto foreground = GetForegroundWindow();
    wchar_t name[96]{};
    if (!foreground || !GetClassNameW(foreground, name, 96)) return false;
    if (wcscmp(name, L"Shell_TrayWnd") == 0 ||
        wcscmp(name, L"Shell_SecondaryTrayWnd") == 0 ||
        wcscmp(name, L"NotifyIconOverflowWindow") == 0 ||
        wcscmp(name, L"TopLevelWindowForOverflowXamlIsland") == 0 ||
        wcscmp(name, L"XamlExplorerHostIslandWindow") == 0 ||
        wcscmp(name, L"LauncherTipWnd") == 0) {
        return true;
    }
    if (wcscmp(name, L"Windows.UI.Core.CoreWindow") == 0 || wcscmp(name, L"#32768") == 0) {
        DWORD pid = 0;
        GetWindowThreadProcessId(foreground, &pid);
        return IsShellUiProcess(pid);
    }
    return false;
}

bool FullscreenAppActive() {
    QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
    if (FAILED(SHQueryUserNotificationState(&state))) return false;
    return state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN;
}

bool CursorOverOwnDock(POINT point) {
    struct Search {
        DWORD selfPid;
        POINT pt;
        bool hit = false;
    } search{GetCurrentProcessId(), point, false};
    EnumWindows([](HWND hwnd, LPARAM data) -> BOOL {
        auto& s = *reinterpret_cast<Search*>(data);
        if (!IsWindowVisible(hwnd)) return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid != s.selfPid) return TRUE;
        wchar_t name[64]{};
        if (!GetClassNameW(hwnd, name, 64)) return TRUE;
        if (wcscmp(name, window_ids::DockIconsClass) != 0 &&
            wcscmp(name, window_ids::DockBarClass) != 0) return TRUE;
        RECT rect{};
        if (GetWindowRect(hwnd, &rect) && PtInRect(&rect, s.pt)) {
            s.hit = true;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&search));
    return search.hit;
}

// 光标相对任务栏的两个位置：是否踩到任务栏所在边缘触发线，是否停在任务栏区域里。
// 按实际任务栏窗口（Shell_TrayWnd / Shell_SecondaryTrayWnd）矩形、停靠边与 DPI 计算，
// 同时避免上下双屏跨屏误触，并在全屏游戏或光标操作底部 Dock 时抑制边缘唤醒。
struct CursorZone { bool edge = false; bool overBar = false; };
CursorZone CursorZoneNearTaskbar(bool suppressDockEdge) {
    CursorZone zone;
    POINT point{};
    if (!GetCursorPos(&point)) return zone;
    const HMONITOR monitor = MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info) || !PtInRect(&info.rcMonitor, point)) return zone;
    const RECT area = info.rcMonitor;

    struct Search {
        HMONITOR monitor;
        RECT area;
        POINT point;
        bool matchedBar = false;
        CursorZone zone{};
    } search{monitor, area, point, false, {}};

    EnumWindows([](HWND hwnd, LPARAM data) -> BOOL {
        auto& s = *reinterpret_cast<Search*>(data);
        wchar_t name[64]{};
        if (!GetClassNameW(hwnd, name, 64) ||
            (wcscmp(name, L"Shell_TrayWnd") != 0 && wcscmp(name, L"Shell_SecondaryTrayWnd") != 0)) {
            return TRUE;
        }
        if (MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) != s.monitor) return TRUE;
        RECT bar{};
        if (!GetWindowRect(hwnd, &bar) || bar.right <= bar.left || bar.bottom <= bar.top) return TRUE;
        s.matchedBar = true;
        const UINT dpi = GetDpiForWindow(hwnd) ? GetDpiForWindow(hwnd) : 96u;
        const int trigger = (std::max)(6, MulDiv(8, static_cast<int>(dpi), 96));
        const int margin = (std::max)(8, MulDiv(12, static_cast<int>(dpi), 96));
        const bool horizontal = (bar.right - bar.left) >= (bar.bottom - bar.top);
        RECT triggerRect{};
        RECT barZone{};
        if (horizontal) {
            const LONG distTop = std::abs(bar.top - s.area.top);
            const LONG distBottom = std::abs(s.area.bottom - bar.bottom);
            if (distTop < distBottom) {
                triggerRect = {s.area.left, s.area.top, s.area.right, (std::min)(s.area.bottom, s.area.top + trigger)};
                barZone = {bar.left, s.area.top, bar.right, (std::min)(s.area.bottom, (std::max)(bar.bottom, s.area.top + trigger) + margin)};
            } else {
                triggerRect = {s.area.left, (std::max)(s.area.top, s.area.bottom - trigger), s.area.right, s.area.bottom};
                barZone = {bar.left, (std::max)(s.area.top, (std::min)(bar.top, s.area.bottom - trigger) - margin), bar.right, s.area.bottom};
            }
        } else {
            const LONG distLeft = std::abs(bar.left - s.area.left);
            const LONG distRight = std::abs(s.area.right - bar.right);
            if (distLeft < distRight) {
                triggerRect = {s.area.left, s.area.top, (std::min)(s.area.right, s.area.left + trigger), s.area.bottom};
                barZone = {s.area.left, bar.top, (std::min)(s.area.right, (std::max)(bar.right, s.area.left + trigger) + margin), bar.bottom};
            } else {
                triggerRect = {(std::max)(s.area.left, s.area.right - trigger), s.area.top, s.area.right, s.area.bottom};
                barZone = {(std::max)(s.area.left, (std::min)(bar.left, s.area.right - trigger) - margin), bar.top, s.area.right, bar.bottom};
            }
        }
        if (PtInRect(&triggerRect, s.point)) s.zone.edge = true;
        if (PtInRect(&barZone, s.point)) s.zone.overBar = true;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&search));

    if (!search.matchedBar) return zone;
    zone = search.zone;
    if (zone.edge && (FullscreenAppActive() || (suppressDockEdge && CursorOverOwnDock(point)))) {
        zone.edge = false;
    }
    return zone;
}
bool Equal(const taskbar::Status& a, const taskbar::Status& b) {
    return a.preferences == b.preferences && a.mode == b.mode && a.error == b.error &&
        a.running == b.running && a.pendingRecovery == b.pendingRecovery && a.taskbars == b.taskbars &&
        a.active == b.active && a.hideApplied == b.hideApplied &&
        a.effectiveAutoHide == b.effectiveAutoHide && a.fullyHidden == b.fullyHidden &&
        a.autoHideDemand == b.autoHideDemand;
}
bool Equal(const taskbar::TransparencyStatus& a, const taskbar::TransparencyStatus& b) {
    return a.effectStatus == b.effectStatus && a.taskbarType == b.taskbarType && a.stage == b.stage && a.hresult == b.hresult &&
        a.registeredTaskbars == b.registeredTaskbars && a.backgrounds == b.backgrounds &&
        a.appliedTaskbars == b.appliedTaskbars;
}
}
struct TaskbarRuntime::Impl {
    Impl(TaskbarPaths paths, Notify changed, settings::IFileStore* files, PortFactory factory)
        : notify(std::move(changed)), store(files ? *files : localFiles),
          port(factory ? factory(paths, cancel) : paths.allowSystemEffects ? std::make_unique<WindowsTaskbarPort>(paths, cancel) : nullptr),
          controller(port ? std::make_unique<taskbar::Controller>(store, paths.stateFile, *port) : nullptr) {
        if (controller) { status.state = controller->Snapshot(); status.loaded = controller->Loaded(); }
        else { status.state.error = paths.allowSystemEffects ? taskbar::Error::Unsupported : taskbar::Error::SystemEffectsDisabled; status.loaded = taskbar::LoadState::Failed; }
    }
    ~Impl() { Shutdown(); }
    void Publish(bool exiting = false, std::optional<taskbar::Error> error = {}) {
        Notify callback;
        const auto nextState = controller->Snapshot();
        taskbar::TransparencyStatus transparency;
        if (nextState.preferences.enabled && nextState.preferences.transparentTaskbar) {
            if (nextState.mode == taskbar::Mode::Classic) {
                transparency.effectStatus = nextState.running && nextState.error == taskbar::Error::None ? "applied" : "pending";
                transparency.stage = "classic-accent";
                transparency.taskbarType = "classic";
                transparency.registeredTaskbars = static_cast<std::uint32_t>(nextState.taskbars);
                transparency.backgrounds = transparency.registeredTaskbars;
                transparency.appliedTaskbars = transparency.effectStatus == "applied" ? transparency.registeredTaskbars : 0;
            } else {
                transparency = port->Transparency();
                if (transparency.effectStatus == "inactive") transparency.effectStatus = "initializing";
            }
            if (nextState.error != taskbar::Error::None && !nextState.running && transparency.effectStatus != "applied")
                transparency.effectStatus = "failed";
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            auto next = controller->Snapshot(); if (error) next.error = *error;
            const bool applying = pending.has_value();
            if (!Equal(status.state, next) || !Equal(status.transparency, transparency) || status.applying != applying || exiting) {
                status.state = next; status.loaded = controller->Loaded();
                if (!Equal(status.transparency, transparency)) {
                    diag::Log("taskbar-effect", "status=" + transparency.effectStatus + " stage=" + transparency.stage +
                        " type=" + transparency.taskbarType +
                        " hr=" + std::to_string(transparency.hresult) +
                        " registered=" + std::to_string(transparency.registeredTaskbars) +
                        " backgrounds=" + std::to_string(transparency.backgrounds) +
                        " applied=" + std::to_string(transparency.appliedTaskbars));
                }
                status.transparency = std::move(transparency);
                status.applying = applying; ++status.revision; callback = notify;
            }
            if (exiting) status.worker = false;
        }
        if (callback) callback();
    }
    bool Start(std::optional<taskbar::Preferences> next, std::optional<bool> demand = {},
               unsigned revealMs = 0, bool repairOrphans = false) {
        std::lock_guard<std::mutex> operation(operationMutex);
        std::thread finished;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (stopped || !controller || status.loaded == taskbar::LoadState::Failed) return false;
            if (revealMs) revealUntil = GetTickCount64() + std::min(revealMs, 30000u);
            if (status.worker) {
                if (next) { pending = *next; accepted = *next; }
                if (demand) pendingDemand = *demand;
                cancel = true; status.applying = true;
                SetEvent(requestEvent); return true;
            }
            if (worker.joinable()) finished = std::move(worker);
        }
        if (finished.joinable()) finished.join();
        // operationMutex is held, stopped is false, and no worker runs here,
        // so this thread exclusively owns controller.
        if (repairOrphans && controller) controller->RepairOrphans();
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (stopped || !controller) return false;
            if (next) pending = *next;
            if (demand) demandValue = *demand; // No worker runs, so the mutex owns it.
            if (!next && !demandValue && !revealUntil && !status.state.preferences.enabled && !status.state.pendingRecovery) return true;
            requestEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!requestEvent) { status.state.error = taskbar::Error::Watch; return false; }
            cancel = false; status.worker = true; status.applying = true;
            try { worker = std::thread([this] { Run(); }); }
            catch (...) {
                CloseHandle(requestEvent); requestEvent = nullptr;
                status.worker = false; status.applying = false; status.state.error = taskbar::Error::Watch;
                return false;
            }
            if (next) accepted = *next;
        }
        return true;
    }
    void CloseEvent() {
        std::lock_guard<std::mutex> lock(mutex);
        if (requestEvent) { CloseHandle(requestEvent); requestEvent = nullptr; }
    }
    void Run() {
        TaskbarWatch watch;
        bool watching = false;
        unsigned failures = 0;
        ULONGLONG due = 0;
        bool settle = false;
        bool edgeReveal = false;
        bool edgeLatched = false;
        bool edgeMode = false;
        const auto sampleEdge = [&](bool modeActive) {
            if (!modeActive) {
                edgeReveal = false;
                edgeLatched = false;
                return;
            }
            const auto zone = CursorZoneNearTaskbar(!edgeLatched);
            // 一旦叫出来，在光标仍停留在任务栏区域或开始菜单/托盘弹窗激活时保持可见。
            edgeReveal = edgeLatched ? (zone.overBar || TrayInteractionActive()) : zone.edge;
            edgeLatched = edgeReveal;
        };
        for (;;) {
            // 全隐藏 + 自动隐藏：由光标位置决定是否显示任务栏
            {
                const auto edgePrefs = controller->Snapshot().preferences;
                edgeMode = edgePrefs.enabled && edgePrefs.autoHideTaskbar &&
                    edgePrefs.hideBehavior == taskbar::HideBehavior::FullyHidden;
                sampleEdge(edgeMode);
            }
            std::optional<taskbar::Preferences> request;
            bool stop = false, demand = false, reveal = false;
            {
                std::lock_guard<std::mutex> lock(mutex);
                stop = stopped; request = pending; pending.reset();
                if (pendingDemand) { demandValue = *pendingDemand; pendingDemand.reset(); }
                demand = demandValue;
                if (revealUntil && GetTickCount64() >= revealUntil) {
                    revealUntil = TrayInteractionActive() ? GetTickCount64() + 1000 : 0;
                }
                reveal = revealUntil != 0 || edgeReveal;
                ResetEvent(requestEvent);
                if (!stop) cancel = false;
            }
            if (stop) {
                const bool restored = controller->Shutdown(request);
                watch.Stop(); CloseEvent(); Publish(true);
                std::unique_ptr<taskbar::Controller> deadController;
                std::unique_ptr<taskbar::ITaskbarPort> deadPort;
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    deadController = std::move(controller);
                    deadPort = std::move(port);
                    shutdownOk = restored; status.applying = false;
                }
                // Destroy on the worker thread that acquired any OS ownership handles.
                deadController.reset();
                deadPort.reset();
                return;
            }
            if (controller->AutoHideDemand() != demand) {
                controller->SetAutoHideDemand(demand);
                failures = 0; settle = false;
            }
            const bool revealChanged = controller->TrayReveal() != reveal;
            controller->SetTrayReveal(reveal);
            const auto before = controller->Snapshot();
            const bool reloaded = before.error == taskbar::Error::CoreRestartRequired && port->CoreReloadResolved();
            if (reloaded) port->ResetCoreFailure();
            if (request) {
                failures = 0; settle = false;
                flapWindowStart = 0; notRunningSince = 0; flapCount = 0;
            }
            const bool wantsActive = before.active || (request && request->enabled);
            bool watchFailed = false;
            if (!watching && (before.pendingRecovery || wantsActive)) {
                watching = watch.Start();
                watchFailed = !watching;
            }
            // Restoration must work even when hooks/window creation fail. Keep
            // this worker alive while recovery is pending so its mutex ownership
            // never moves to a different thread. Enabling requires a listener.
            const bool maintainOnly = !request && !reloaded &&
                (taskbar::RequiresExplicitRetry(before.error) || (revealChanged && failures > 0)) &&
                (before.active || before.pendingRecovery);
            const bool ok = watchFailed && wantsActive
                ? controller->Shutdown() : request ? controller->Apply(*request)
                : reloaded ? controller->Tick()
                : maintainOnly ? controller->MaintainHiding() : controller->Tick();
            if (!ok && controller->Snapshot().error == taskbar::Error::Cancelled) {
                // Superseded by a newer request: run it instead of reporting.
                std::lock_guard<std::mutex> lock(mutex);
                if (stopped || pending || pendingDemand) continue;
            }
            const std::optional<taskbar::Error> watchError = watchFailed && ok && wantsActive
                ? std::optional<taskbar::Error>{taskbar::Error::Watch} : std::nullopt;
            Publish(false, watchError);
            const auto state = controller->Snapshot();
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (stopped || pending || pendingDemand) continue;
                accepted.reset(); // Settled failures remain failures; exit only flushes unfinished requests.
                if ((!state.active || watchFailed) && !state.pendingRecovery) status.worker = false;
            }
            if ((!state.active || watchFailed) && !state.pendingRecovery) {
                watch.Stop(); CloseEvent(); Publish(true, watchError); return;
            }
            // 透明内核与其它任务栏工具（TranslucentTB 等）冲突时，如果用户开启了
            // 自动隐藏则立即降级为只隐藏不透明，否则退回原生任务栏。
            if (state.preferences.enabled && state.preferences.transparentTaskbar &&
                state.error == taskbar::Error::Conflict) {
                auto degraded = state.preferences;
                degraded.transparentTaskbar = false;
                if (!degraded.autoHideTaskbar) degraded.enabled = false;
                diag::Log("taskbar-flap", degraded.enabled ? "fallback=hide-only reason=conflict"
                                                           : "fallback=native reason=conflict");
                controller->Apply(degraded);
                flapWindowStart = 0; notRunningSince = 0; flapCount = 0;
                settle = false;
                lastCoreRunning = controller->Snapshot().running;
                continue;
            }
            // 任务栏核心看门狗。LumeTaskbarCore 接管任务栏期间，一旦它在重连窗口里
            // 半启动，任务栏按钮的点击就送不到目标窗口（只能 Win+Tab 恢复）。
            // 连续 3 次掉线（5 分钟内）或 30 秒未就绪：若同时开了自动隐藏则降级为
            // 只隐藏不透明；若原本就没有透明或未开自动隐藏，则退回原生任务栏避免死循环。
            if (state.preferences.enabled && !taskbar::RequiresExplicitRetry(state.error)) {
                const auto nowTick = GetTickCount64();
                const bool transient = state.error == taskbar::Error::Discover ||
                                       state.error == taskbar::Error::ReadVisibility;
                if (lastCoreRunning && !state.running && !transient) {
                    if (!flapWindowStart || nowTick - flapWindowStart > 300000) {
                        flapWindowStart = nowTick; flapCount = 0;
                    }
                    ++flapCount;
                    diag::Log("taskbar-flap", "count=" + std::to_string(flapCount) +
                        " error=" + std::to_string(static_cast<int>(state.error)) +
                        " pending=" + std::to_string(state.pendingRecovery ? 1 : 0));
                }
                if (state.running) notRunningSince = 0;
                else if (!notRunningSince) notRunningSince = nowTick;
                const bool stuck = notRunningSince && nowTick - notRunningSince > 30000;
                if (flapCount >= 3 || stuck) {
                    auto fallback = state.preferences;
                    const bool keepHideOnly = fallback.transparentTaskbar && fallback.autoHideTaskbar;
                    fallback.transparentTaskbar = false;
                    if (!keepHideOnly) fallback.enabled = false;
                    diag::Log("taskbar-flap", std::string(keepHideOnly ? "fallback=hide-only" : "fallback=native") +
                        " flaps=" + std::to_string(flapCount) +
                        " stuck=" + std::to_string(stuck ? 1 : 0));
                    controller->Apply(fallback);
                    flapWindowStart = 0; notRunningSince = 0; flapCount = 0;
                    settle = false;
                    lastCoreRunning = controller->Snapshot().running;
                    continue;
                }
            } else {
                flapWindowStart = 0; notRunningSince = 0; flapCount = 0;
            }
            lastCoreRunning = state.running;
            edgeMode = state.preferences.enabled && state.preferences.autoHideTaskbar &&
                state.preferences.hideBehavior == taskbar::HideBehavior::FullyHidden;
            if (taskbar::RequiresExplicitRetry(state.error)) {
                // A transparency failure must not disable the independent hide
                // maintenance cadence, nor restart the known-failing core.
                due = state.active || state.pendingRecovery ? GetTickCount64() + 1000 : 0;
                settle = false;
            } else if (!ok) {
                // Six bounded retries, then only a new request or shell event can retry.
                ++failures;
                due = !taskbar::RequiresExplicitRetry(state.error) && failures <= 6
                    ? GetTickCount64() + (std::min)(30000ULL, 1000ULL << (failures - 1)) : 0;
                settle = false;
            } else {
                failures = 0;
                due = settle ? 0 : GetTickCount64() + 120;
                settle = true; // One delayed reapply covers Explorer's own redraw.
                // Win10 Explorer rewrites the taskbar accent without a reliable
                // event (TranslucentTB blocks it with an Explorer hook). Keep the
                // classic accent maintained, as the 1.0.1 helper did.
                if (state.running && state.mode == taskbar::Mode::Classic && state.preferences.enabled &&
                    state.preferences.transparentTaskbar)
                    due = GetTickCount64() + ClassicMaintainMs;
                // Periodic readback also covers an external change without a
                // shell event, without retrying terminal transparency failures.
                if (state.running || state.hideApplied) {
                    const auto checkAt = GetTickCount64() + 1000;
                    if (!due || due > checkAt) due = checkAt;
                }
            }
            bool repeat = false;
            if (reveal && !edgeMode) {
                const auto checkAt = GetTickCount64() + 100;
                if (!due || due > checkAt) due = checkAt;
            }
            const bool lastEdgeReveal = edgeReveal;
            while (!repeat) {
                HANDLE handles[2]{requestEvent, nullptr}; DWORD count = 1;
                const auto signal = port->ExitSignal();
                if (state.running && signal) handles[count++] = reinterpret_cast<HANDLE>(signal);
                const auto now = GetTickCount64();
                ULONGLONG waitUntil = due;
                // 全隐藏模式下按 60ms 轻量采样光标，与 controller->Tick() 解耦：
                // 边缘状态未变时绝不触发完整 Tick，且内核退避/失败时依旧响应唤醒。
                if (edgeMode) {
                    const auto pollAt = now + EdgePollMs;
                    if (!waitUntil || waitUntil > pollAt) waitUntil = pollAt;
                }
                const DWORD wait = waitUntil ? static_cast<DWORD>(waitUntil > now ? waitUntil - now : 0) : INFINITE;
                const auto result = MsgWaitForMultipleObjectsEx(count, handles, wait, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                if (result == WAIT_OBJECT_0) { repeat = true; continue; }
                if (result == WAIT_TIMEOUT) {
                    const auto after = GetTickCount64();
                    if (due && after >= due) { repeat = true; continue; }
                    if (edgeMode) {
                        sampleEdge(true);
                        bool leaseExpired = false;
                        {
                            std::lock_guard<std::mutex> lock(mutex);
                            leaseExpired = revealUntil != 0 && after >= revealUntil;
                        }
                        if (edgeReveal != lastEdgeReveal || leaseExpired) {
                            repeat = true;
                            continue;
                        }
                    } else {
                        repeat = true;
                        continue;
                    }
                    continue;
                }
                if (count == 2 && result == WAIT_OBJECT_0 + 1) { repeat = true; settle = false; continue; }
                if (result == WAIT_OBJECT_0 + count) {
                    MSG message{};
                    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                        TranslateMessage(&message); DispatchMessageW(&message);
                    }
                    const auto change = watch.Consume();
                    // A failing core's error dialog and exit generate window
                    // events themselves. Those events must not restart its
                    // backoff or turn the bounded retries into a tight loop.
                    // Framework and access failures require an explicit request.
                    if (change != TaskbarWatch::Change::None &&
                        !taskbar::RequiresExplicitRetry(state.error) &&
                        (!failures || change == TaskbarWatch::Change::Environment)) {
                        if (change == TaskbarWatch::Change::Environment) failures = 0;
                        settle = false;
                        const auto after = GetTickCount64();
                        if (!due || due > after + 50) due = after + 50;
                    }
                } else {
                    Publish(false, taskbar::Error::Watch);
                    WaitForSingleObject(requestEvent, INFINITE); repeat = true;
                }
            }
        }
    }
    bool Shutdown() {
        std::lock_guard<std::mutex> operation(operationMutex);
        std::thread finishing;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (stopped && !worker.joinable()) return shutdownOk;
            stopped = true; pending = accepted; cancel = true;
            if (requestEvent) SetEvent(requestEvent);
            if (worker.joinable()) finishing = std::move(worker);
        }
        if (finishing.joinable()) finishing.join();
        std::lock_guard<std::mutex> lock(mutex);
        status.worker = false; status.applying = false;
        return shutdownOk;
    }
    TaskbarRuntimeStatus Snapshot() const { std::lock_guard<std::mutex> lock(mutex); return status; }
    LocalSettingsFileStore localFiles;
    Notify notify;
    taskbar::RecordStore store;
    std::atomic_bool cancel{false};
    std::unique_ptr<taskbar::ITaskbarPort> port;
    std::unique_ptr<taskbar::Controller> controller;
    mutable std::mutex mutex;
    std::mutex operationMutex;
    std::optional<taskbar::Preferences> pending;
    std::optional<taskbar::Preferences> accepted;
    std::optional<bool> pendingDemand;
    bool demandValue = false;
    ULONGLONG revealUntil = 0;
    std::thread worker;
    HANDLE requestEvent = nullptr;
    TaskbarRuntimeStatus status;
    bool stopped = false, shutdownOk = true;
    // 掉线看门狗：任务栏核心反复掉线时，半注入状态会让任务栏点击失效。
    // 连续 3 次掉线（5 分钟内）或 30 秒起不来，就退回系统原生任务栏并持久化关闭。
    ULONGLONG flapWindowStart = 0, notRunningSince = 0;
    unsigned flapCount = 0;
    bool lastCoreRunning = false;
};
TaskbarRuntime::TaskbarRuntime(TaskbarPaths p, Notify n, settings::IFileStore* f, PortFactory factory)
    : impl_(std::make_unique<Impl>(std::move(p), std::move(n), f, std::move(factory))) {}
TaskbarRuntime::~TaskbarRuntime() = default;
bool TaskbarRuntime::Apply(taskbar::Preferences p) { return impl_->Start(p); }
bool TaskbarRuntime::Restore() { return impl_->Start({}, {}, 0, true); }
bool TaskbarRuntime::RequireAutoHide(bool value) { return impl_->Start({}, value); }
bool TaskbarRuntime::RevealForTray(unsigned milliseconds) { return milliseconds && impl_->Start({}, {}, milliseconds); }
bool TaskbarRuntime::Shutdown() { return impl_->Shutdown(); }
TaskbarRuntimeStatus TaskbarRuntime::Snapshot() const { return impl_->Snapshot(); }
}  // namespace lume::platform::windows

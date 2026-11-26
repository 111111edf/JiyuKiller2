#include "pch.h"

#include "WindowFilter.h"
#include "apidefines.h"

#include <unordered_map>
#include <utility>
#include <vector>

namespace WindowFilter {
namespace {

// 窗口过程管理器：HWND → 原始窗口过程
// 临界区常驻（不删除）：即使卸载时个别窗口还原失败，过滤过程仍能正确转发，不会把窗口打坏。
CRITICAL_SECTION g_lock;
std::unordered_map<HWND, WNDPROC> g_windows;
bool g_installed = false;
SetWindowLongFunc g_realSetWindowLong = nullptr;

void EnsureLockInitialized() {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, [](PINIT_ONCE, PVOID, PVOID*) -> BOOL {
        InitializeCriticalSection(&g_lock);
        return TRUE;
    }, nullptr, nullptr);
}

// 直接改窗口过程：绕开本模块对 SetWindowLong 的 Hook，避免走到 OnSetWindowProc 形成回环
LONG_PTR SetWindowProcRaw(HWND hwnd, LONG_PTR newProc) {
    if (!g_realSetWindowLong) {
        g_realSetWindowLong = OriginalSetWindowLongW;
        if (!g_realSetWindowLong) {
            g_realSetWindowLong = reinterpret_cast<SetWindowLongFunc>(
                GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowLongW"));
        }
    }
    return g_realSetWindowLong ? g_realSetWindowLong(hwnd, GWLP_WNDPROC, newProc) : 0;
}

bool IsTopLevelWindow(HWND hwnd) {
    return hwnd && IsWindow(hwnd) && (GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD) == 0;
}

bool IsTracked(HWND hwnd) {
    EnsureLockInitialized();
    EnterCriticalSection(&g_lock);
    const bool tracked = g_windows.find(hwnd) != g_windows.end();
    LeaveCriticalSection(&g_lock);
    return tracked;
}

void Track(HWND hwnd, WNDPROC proc) {
    EnterCriticalSection(&g_lock);
    g_windows[hwnd] = proc;
    LeaveCriticalSection(&g_lock);
}

void Untrack(HWND hwnd) {
    EnterCriticalSection(&g_lock);
    g_windows.erase(hwnd);
    LeaveCriticalSection(&g_lock);
}

LRESULT CALLBACK FilterWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    WNDPROC original = nullptr;
    EnterCriticalSection(&g_lock);
    auto it = g_windows.find(hwnd);
    if (it != g_windows.end()) original = it->second;
    LeaveCriticalSection(&g_lock);

    if (!original) return DefWindowProcW(hwnd, message, wParam, lParam);

    if (message == WM_NCDESTROY) {          // 窗口销毁：清理登记，避免悬挂
        Untrack(hwnd);
        return CallWindowProcW(original, hwnd, message, wParam, lParam);
    }
    if (message == WM_DISPLAYCHANGE) return 0;   // 拦截：不交给原窗口过程
    return CallWindowProcW(original, hwnd, message, wParam, lParam);
}

bool AttachWindow(HWND hwnd) {
    if (!g_installed || !IsTopLevelWindow(hwnd)) return false;
    if (IsTracked(hwnd)) return true;

    // 先读旧过程再登记，最后替换：消息只可能在替换之后到达我们，此时表里已有旧过程
    SetLastError(0);
    const WNDPROC previous = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC));
    if (!previous || previous == &FilterWindowProc) return false;

    Track(hwnd, previous);
    const LONG_PTR replaced = SetWindowProcRaw(hwnd, reinterpret_cast<LONG_PTR>(&FilterWindowProc));
    if (!replaced) {
        Untrack(hwnd);
        return false;
    }
    if (reinterpret_cast<WNDPROC>(replaced) != previous) {
        // 并发被改过：以实际旧过程为准
        Track(hwnd, reinterpret_cast<WNDPROC>(replaced));
    }
    return true;
}

BOOL CALLBACK EnumTopLevelProc(HWND hwnd, LPARAM param) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == static_cast<DWORD>(param)) AttachWindow(hwnd);
    return TRUE;
}

} // namespace

bool Install() {
    EnsureLockInitialized();
    if (g_installed) return true;
    g_installed = true;
    EnumWindows(&EnumTopLevelProc, static_cast<LPARAM>(GetCurrentProcessId()));
    return true;
}

void Uninstall() {
    if (!g_installed) return;
    g_installed = false;

    std::vector<std::pair<HWND, WNDPROC>> snapshot;
    EnterCriticalSection(&g_lock);
    snapshot.reserve(g_windows.size());
    for (const auto& entry : g_windows) snapshot.push_back(entry);
    LeaveCriticalSection(&g_lock);

    for (const auto& [hwnd, original] : snapshot) {
        if (!IsWindow(hwnd)) {
            Untrack(hwnd);
            continue;
        }
        if (reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC)) != &FilterWindowProc) {
            Untrack(hwnd);                       // 已被外部换掉，视作已还原
            continue;
        }
        if (SetWindowProcRaw(hwnd, reinterpret_cast<LONG_PTR>(original))) {
            Untrack(hwnd);                       // 还原成功
        }
        // 还原失败则保留登记：过滤过程继续按原过程转发，窗口仍然可用
    }
}

void OnWindowCreated(HWND hwnd) {
    if (!g_installed || !hwnd) return;
    AttachWindow(hwnd);
}

bool OnSetWindowProc(HWND hwnd, LONG_PTR newProc) {
    if (!g_installed || !hwnd || !newProc) return false;
    EnterCriticalSection(&g_lock);
    auto it = g_windows.find(hwnd);
    if (it == g_windows.end()) {
        LeaveCriticalSection(&g_lock);
        return false;
    }
    // 记住目标过程，但仍保留过滤过程；对方设置的过程会在其它消息里被转发
    if (reinterpret_cast<WNDPROC>(newProc) != &FilterWindowProc) {
        it->second = reinterpret_cast<WNDPROC>(newProc);
    }
    LeaveCriticalSection(&g_lock);
    return true;
}

} // namespace WindowFilter

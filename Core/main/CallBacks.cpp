#include "Core/main/main.h"
#include "Base/win32/dwm_util.h"
using namespace nbase;

namespace {
// 快捷键“匹配中”的进度复位定时器 ID（隐藏键 / 显示键各一个）
constexpr UINT_PTR kHideKeyTimerId = 200;
constexpr UINT_PTR kShowKeyTimerId = 201;
// 匹配中允许的最长间隔（毫秒），超时后复位已匹配的按键进度
constexpr UINT kKeyMatchTimeoutMs = 2500;
} // namespace

VOID CALLBACK TimerEvent_Key(HWND hWnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime) {
    if (idEvent == kHideKeyTimerId) {
        Main::HidehKey.ResetCheckProgress();
    }
    else if (idEvent == kShowKeyTimerId) {
        Main::ShowhKey.ResetCheckProgress();
    }
    KillTimer(Main::hWnd, idEvent);
}
LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode < 0 || Main::IsModifinghKey) return CallNextHookEx(Main::hHook, nCode, wParam, lParam);
    // 只处理按键按下；其余事件（抬起、系统键等）必须交回 hook 链，
    // 否则其他进程装的低级键盘钩子收不到通知，可能表现为按键“卡住”。
    if (wParam != WM_KEYDOWN) return CallNextHookEx(Main::hHook, nCode, wParam, lParam);

    const DWORD vk = reinterpret_cast<KBDLLHOOKSTRUCT*>(lParam)->vkCode;
    // 匹配成功返回 true；匹配中延时清除进度，匹配失败立即清除进度
    auto CheckSequence = [&](CustomhKey& hKey, UINT_PTR idEvent) {
        switch (hKey.CheckKey(vk)) {
        case MatchResult::Complete: return true;
        case MatchResult::Continue:
            KillTimer(Main::hWnd, idEvent);
            SetTimer(Main::hWnd, idEvent, kKeyMatchTimeoutMs, TimerEvent_Key);
            return false;
        default: hKey.ResetCheckProgress(); return false;
        }
    };

    if (IsWindowVisible(Main::hWnd)) { // 可见时只匹配隐藏快捷键
        if (CheckSequence(Main::HidehKey, kHideKeyTimerId)) {
            win32::SetWindowDisplayAffinityEx(Main::hWnd, false);
            ShowWindow(Main::hWnd, SW_HIDE);
            Main::HidehKey.ResetCheckProgress();
        }
    }
    else { // 不可见时只匹配显示快捷键
        const bool bDiffer = Main::UseDifferenthKey;
        CustomhKey& showKey = bDiffer ? Main::ShowhKey : Main::HidehKey; // 未用独立快捷键时由同一组快捷键切换显示
        if (CheckSequence(showKey, bDiffer ? kShowKeyTimerId : kHideKeyTimerId)) {
            ShowWindow(Main::hWnd, SW_SHOW);
            showKey.ResetCheckProgress();
        }
    }
    // 本 hook 不吞按键，交回链上的下一个 hook
    return CallNextHookEx(Main::hHook, nCode, wParam, lParam);
}

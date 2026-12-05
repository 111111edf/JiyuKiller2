#include "Core/main/main.h"
#include "Base/win32/process_util.h"
#include "Base/win32/dwm_util.h"
#include "Base/win32/services_util.h"
#include "Base/win32/win_util.h"
#include "Core/main/ControleeCleanup.h"
#include "logger/LiteLog.hpp"
#include "libInjecter/RemoteMem/remotememoryIO.h"
#include <ShlObj.h>
using namespace nbase;
namespace Main {
bool StartBySystem(const wchar_t* ProcessName) {
    HANDLE hToken = NULL;
    if (ProcessName)  {
        auto ProcessIDs = win32::GetProcessIdByName(ProcessName);
        if (ProcessIDs.empty()) return false;
        HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, ProcessIDs[0]);
        if (!hProcess) return false;
        const BOOL opened = OpenProcessToken(hProcess, TOKEN_QUERY, &hToken);
        CloseHandle(hProcess);                  // 只借用进程句柄，取到令牌后立即归还
        if (!opened) return false;
    }
    else if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) return false;
    TOKEN_ELEVATION elev{ 0 };
    DWORD dwSize = sizeof(elev);
    BOOL bElevated = FALSE;
    if (GetTokenInformation(hToken, TokenElevation, &elev, dwSize, &dwSize)) bElevated = elev.TokenIsElevated;
    CloseHandle(hToken);
    if (!bElevated) return false;
    HANDLE hSystemToken = CreateSystemToken(MAXIMUM_ALLOWED);
    if (!hSystemToken) return false;
    std::wstring CommandLine = std::wstring(GetCommandLineW()) + L" --set-system";
    PROCESS_INFORMATION pi = { 0 };
    STARTUPINFO si{ sizeof(si) };
    si.lpDesktop = const_cast<LPWSTR>(L"winsta0\\default");
    BOOL bCreated = CreateProcessWithTokenW(hSystemToken, LOGON_NETCREDENTIALS_ONLY, NULL, const_cast<LPWSTR>(CommandLine.c_str()), NORMAL_PRIORITY_CLASS, NULL, NULL, &si, &pi);
    CloseHandle(hSystemToken);                  // 成功与否都要关闭
    if (!bCreated) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
bool SetOnFullScreenWindowShow(efswinshow val) {
    if (!TargetPID || !pShareProps) return false;
    OnFullScreenWindowShow = val;
    pShareProps->AllowWindowed = !(OnFullScreenWindowShow == 1);
    if (OnFullScreenWindowShow) val ? EscapeCtrlRunner.resume() : EscapeCtrlRunner.pause();
    return CustomRemoteCallRefush(REFLUSHALLOWWINDOW);
}
bool SetFilterCheckedProcessesMode(fcpsmode val) {
    if (!TargetPID || !pShareProps) return false;
    FilterCheckedProcesses = val;
    pShareProps->FilterCheckedProcesses = FilterCheckedProcesses;
    return true;
}
namespace {
// 控制端功能开关的单一映射表：FeatureType -> 共享内存字段 + 本地状态 + 日志名。
// SetFeatureofControler 与 ResumeSettings 共用这张表，新增功能只改这里一处，
// 避免“开关实现一份、恢复设置再抄一份清单”的重复。
struct FeatureBinding {
    FeatureType type;
    bool ShareMain::* share_field;
    bool* local_state;
    const char* name;
};
const FeatureBinding kFeatureBindings[] = {
    { FeatureType::DisableRemoteControl,    &ShareMain::DisableRemoteControl,          &DisableRemoteControl,    "阻止受控端软件控制本机" },
    { FeatureType::DisableBlockInput,       &ShareMain::DisableBlockInput,             &DisableBlockInput,       "阻止受控端软件锁定键鼠输入" },
    { FeatureType::DisableControlerTopmost, &ShareMain::DisableControlerWindowTopmost, &DisableControlerTopmost, "阻止受控端软件窗口总在最前" },
    { FeatureType::DisableRemoteShutdown,   &ShareMain::DisableRemoteShutdown,         &DisableRemoteShutdown,   "阻止受控端软件关机重启" },
    { FeatureType::DisableRemoteRun,        &ShareMain::DisableRemoteRun,              &DisableRemoteRun,        "阻止受控端软件远程执行命令" },
    { FeatureType::DisableCloseProgram,     &ShareMain::DisableCloseProgram,           &DisableCloseProgram,     "阻止受控端软件关闭自身窗口" },
};

const FeatureBinding* FindFeatureBinding(FeatureType type) {
    for (const auto& binding : kFeatureBindings)
        if (binding.type == type) return &binding;
    return nullptr;
}
} // namespace

template<typename T>
bool SetFeatureofControlerImpl(FeatureType type, T val) {
    // 先取映射再检查前置条件：CoreSetLastError 是带 goto 的宏，
    // 声明必须先完成初始化，不能出现在跳转之后。
    const FeatureBinding* binding = FindFeatureBinding(type);
    Lasterr = CORE_SUCCESS;
    if (!TargetPID) {
        LOG_ERROR("尚未选择控制端！");
        CoreSetLastError(CORE_CONTROLER_NOT_OPENED);
    }
    if (!pShareProps) {
        LOG_ERROR("共享内存未初始化！");
        CoreSetLastError(CORE_CONTROLER_NOT_INJECTED);
    }
    if (!binding) {
        LOG_ERROR("功能不存在");
        CoreSetLastError(CORE_CONTROLER_NOT_INJECTED);
    }
    pShareProps->*(binding->share_field) = val;
    *(binding->local_state) = val;
    LOG_INFO("%s：%s", binding->name, static_cast<bool>(val) ? "已启用" : "已关闭");
ErrLabel:
    __Success ? LOG_INFO("操作成功！") : (void)0;
    return __Success;
}
bool SetFeatureofControler(FeatureType type, bool val) {
    return SetFeatureofControlerImpl(type, val);
}
bool SetFeatureofControler(FeatureType type, DWORD val) {
    return SetFeatureofControlerImpl(type, val);
}
bool SetDontCapture(bool val) {
    if (!win32::SetWindowDisplayAffinityEx(hWnd, val)) return false;
    DontCapture = val;
    return true;
}
bool SetSelfAllowTop(bool val) {
    val ? AllowtopRunner.resume() : AllowtopRunner.pause();
    AllowTop = val;
    return true;
}
bool SetTargetPID(DWORD val) {
    if (val && TargetPID == val) return true;
    LOG_INFO("正在设置控制端进程ID（%lu）", val);
    bool ret = false;
    if (Injected) {
        EndInjectControler();
    }
	DWORD oldPID = TargetPID;
    if (!win32::IsProcessIDValid(val)) {
        if (val == 0) goto _LabelA;
        LOG_INFO("目标进程ID（%lu）无效，未执行任何操作", val);
        TargetPID = oldPID;
        return false;
    }
_LabelA:
    ret = true;
    TargetPID = val;
    if (TargetPID == 0) return ret;
    LOG_INFO("已设置控制端进程ID至 %lu ", val);
    ret = StartInjectControler();
    if (ret) ResumeSettings();
    return ret;
}
bool SetPauseControler(bool val) {
    HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, TargetPID);
    if (!IS_HANDLE_VALID(hProcess)) return false;
    if (!NT_SUCCESS(val ? ZwSuspendProcess(hProcess) : ZwResumeProcess(hProcess))) {
        val ?
            LOG_ERROR("未能暂停控制端，目标进程 PID %lu，原因：%s", TargetPID, win32::GetLastErrorString().c_str()) :
            LOG_ERROR("未能恢复控制端，目标进程 PID %lu，原因：%s", TargetPID, win32::GetLastErrorString().c_str());
        return false;
    }
    CloseHandle(hProcess);
    Paused = val;
    return true;
}
DWORD StopControlerService() {
    LOG_INFO("正在停止控制端的服务...");
    LOG_INFO("正在初始化服务管理器对象...");
    SC_HANDLE Service = win32::OpenServiceControlManager(SC_MANAGER_ALL_ACCESS);
    if (!Service) {
        const DWORD err = GetLastError();
        LOG_ERROR("未能初始化服务管理器对象，原因：%s", win32::GetLastErrorString().c_str());
        return err;
    }
    // 记录第一个真实失败原因，全部成功则返回 ERROR_SUCCESS
    DWORD first_error = ERROR_SUCCESS;
    auto RecordError = [&first_error](DWORD err) {
        if (first_error == ERROR_SUCCESS) first_error = err ? err : ERROR_GEN_FAILURE;
    };
    for (auto& ServiceName : ServiceList) {
        LOG_INFO("正在尝试停止服务：%ls...", ServiceName.c_str());
        if (!win32::StopServiceByName(Service, ServiceName.c_str())) {
            const DWORD err = GetLastError();
            LOG_ERROR("未能停止服务：%ls，原因：%s", ServiceName.c_str(), win32::GetLastErrorString().c_str());
            RecordError(err);
            continue;
        }
        LOG_INFO("服务 %ls 已成功停止！", ServiceName.c_str());
        LOG_INFO("正在尝试禁用服务：%ls...", ServiceName.c_str());
        if (!win32::SetServiceStartType(Service, ServiceName.c_str(), SERVICE_DISABLED)) {
            const DWORD err = GetLastError();
            LOG_ERROR("未能禁用服务：%ls，原因：%s", ServiceName.c_str(), win32::GetLastErrorString().c_str());
            RecordError(err);
            continue;
        }
        LOG_INFO("服务 %ls 已成功禁用！", ServiceName.c_str());
    }
    for (auto& ProcessName : ProcessList) {
        LOG_INFO("正在尝试结束进程：%ls...", ProcessName.c_str());
        if (!win32::NtTerminateProcessByProcessID(win32::GetProcessIdByName(ProcessName.c_str(), win32::ProcessIdQueryFlags::IgnoreCase | win32::ProcessIdQueryFlags::FuzzyMatch))) {
            const DWORD err = GetLastError();
            LOG_ERROR("未能结束进程：%ls，原因：%s", ProcessName.c_str(), win32::GetLastErrorString().c_str());
            RecordError(err);
            continue;
        }
        LOG_INFO("进程 %ls 已成功被结束！", ProcessName.c_str());
    }
    CloseServiceHandle(Service);
    LOG_INFO("已完成停止控制端的服务");
    return first_error;
}

bool ResumeSettings() {
    // 逐项恢复：每项都执行，最后汇总是否全部成功
    bool all_succeeded = true;
    for (const auto& binding : kFeatureBindings) {
        if (!SetFeatureofControler(binding.type, *(binding.local_state))) all_succeeded = false;
    }
    if (!SetEnableModifyVideoStream(EnableModifyVideoStream)) all_succeeded = false;
    if (EnableModifyVideoStream && !VideoSrc.empty() &&
        !SetModifyVideoStreamVideoFromFile(VideoSrc.c_str())) all_succeeded = false;
    return all_succeeded;
}

void CloseControlWindow() {
    if (!IsWindow(Main::FullScreenWindow)) Main::FullScreenWindow = NULL;
    CustomEnumWindows(EnumWindowsProc);
}
void OnControlerWindowShow(HWND hWnd, HANDLE hProcess) {
    if (!GetProcessId(hProcess)) return;
    BOOL ret = FALSE;
    if (!Main::FullScreenWindow) {
        if (!win32::IsAeroEnabled()) ShowWindow(Main::hWnd, SW_HIDE);
        Sleep(1000);
        if (IsWindowVisible(hWnd)) {
            Main::SetModifyVideoStreamFromhWnd(hWnd, { 0 }, { 0 }, 2);
            Main::FullScreenWindow = hWnd;
        }
    }
    switch (Main::OnFullScreenWindowShow) {
        case 3: {
            ret = ZwSuspendProcess(hProcess);
            break;
        }
        case 4: {
            ret = NtTerminateProcess(hProcess, 0);
            break;
        }
        case 1: {
            SetWindowPos(hWnd, NULL, 0, 0, 1280, 720, SWP_NOMOVE | SWP_NOACTIVATE);
            SetWindowLongW(hWnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
            break;
        }
        case 2: {
            BOOL canclose = PostMessageW(hWnd, WM_CLOSE, 0, 0);
            if (canclose == TRUE) break;
            ShowWindowAsync(hWnd, SW_HIDE);
        }
    }
    ShowWindow(Main::hWnd, SW_SHOW);
    CloseHandle(hProcess);
}
void WindowOnTop() {
    SetWindowPos(Main::hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    HWND hForegroundWnd = GetForegroundWindow();
    if (!hForegroundWnd) return;
    DWORD dwPid = 0;
    GetWindowThreadProcessId(hForegroundWnd, &dwPid);
    if (dwPid != GetCurrentProcessId()) return;
    SetWindowPos(hForegroundWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
bool Init() {
    hHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, win32::GetCurrentModuleHandle(), NULL);
    return hHook;
}
void UnInit() {
    RemoveAllFiltedProcess();
    DestroyModifyVideoStreamVideo();
    if (hHook) UnhookWindowsHookEx(hHook);
}
BOOL EnumWindowsProc(HWND hWnd) {
    if (hWnd == Main::hWnd) return TRUE;
    if (!IsFullScreenWindow(hWnd)) return TRUE;
    //bool topmost = false;
    bool closeDisabled = false;
    HMENU hSysMenu = GetSystemMenu(hWnd, FALSE);
    UINT state = GetMenuState(hSysMenu, SC_CLOSE, MF_BYCOMMAND);
    if (state == 0xFFFFFFFF) closeDisabled = true;
    DWORD processId = 0;
    GetWindowThreadProcessId(hWnd, &processId);
    if (Main::OnlyKillControler && processId != Main::TargetPID) return TRUE;
    HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, processId);
    if (!hProcess) {
        DWORD err = GetLastError();
        int trycount = 0;
        while (err == ERROR_TIMEOUT && trycount <= 3) {
            hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, processId);
            if (hProcess) break;
            err = GetLastError();
            if (err == ERROR_TIMEOUT) {
                Sleep(50 * (1 << trycount));
                trycount += 1;
            }
            else return TRUE;
            if (trycount > 3) return TRUE;
        }
    }
    if (!hProcess) return TRUE;
    std::wstring Processname = win32::GetProcessName(hProcess);
    if (_wcsicmp(Processname.c_str(), L"explorer.exe") == 0 || _wcsicmp(Processname.c_str(), L"taskmgr.exe") == 0) {
        CloseHandle(hProcess);
        return TRUE;
    }
    if (closeDisabled) {
        OnControlerWindowShow(hWnd, hProcess);
        KillSBZMjfglzs();
        return TRUE;
    }
    CloseHandle(hProcess);
    return FALSE;
}
}
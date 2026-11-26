#include <Windows.h>
#ifdef _CPL_MODE
#ifndef EXPORTS
#define EXPORTS __declspec(dllexport)
#endif // !EXPORTS
#include <cpl.h>
#endif

// 本工程内部头文件（包含根：src）
#include "App/MainThread.h"
#include "Bootstrap/AppGlobal.h"
#include "Common/CheckUIAccess.h"
#include "Common/Console.h"
#include "Common/Logger.h"

// 外部依赖工程头文件（包含根：..）
#include "Base/win32/winntEx.h"
#include "logger/LiteLog.hpp"

int LoadWindow(IN PWSTR lpCmdLine) {
    _Logger::InitLogger();
#ifdef _CPL_MODE
    static bool IsLoaded;
    if (IsLoaded) return 0;
#endif
    if (!NT_SUCCESS(RtlAdjustPrivilege(SE_DEBUG_PRIVILEGE, TRUE, FALSE, &EnabledDebug))) 
        LOG_WARN("启用DEBUG权限失败！部分功能可能无法使用");
    InitUIAccess(lpCmdLine);
#ifdef _CPL_MODE
    IsLoaded = true;
#endif
    if (FAILED(CoInitialize(NULL))) {
        LOG_WARN("CoInitialize failed!");
    }
    MainThread thread;
    thread.RunOnCurrentThreadWithLoop(MessageLoop::kUIMessageLoop);
    CoUninitialize();
    return 0;
}
// 控制面板项模式
#ifdef _CPL_MODE
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
        case DLL_PROCESS_ATTACH:
            break;
        case DLL_THREAD_ATTACH:
            break;
        case DLL_THREAD_DETACH:
            break;
        case DLL_PROCESS_DETACH:
            break;
    }
    return TRUE;
}
extern "C" EXPORTS BOOL APIENTRY CPlApplet(HWND hWndCPL, UINT uMsg, LPARAM lParam1, LPARAM lParam2) {
    switch (uMsg) {
        case CPL_NEWINQUIRE: {
            LPNEWCPLINFO lpCplInfo = (LPNEWCPLINFO)lParam2;
            lpCplInfo->dwSize = sizeof(NEWCPLINFO);
            lpCplInfo->dwFlags = 0;
            lpCplInfo->dwHelpContext = 0;
            lpCplInfo->lData = 0;
            lpCplInfo->hIcon = LoadIcon(NULL, IDC_ICON);
            lpCplInfo->szHelpFile[0] = '\0';
            wcscpy_s(lpCplInfo->szName, L"机房工具箱");
            wcscpy_s(lpCplInfo->szInfo, L"");
            return TRUE;
        }
        case CPL_DBLCLK: return LoadWindow(GetCommandLineW());
        default: break;
    }
    return TRUE;
}
#else
int APIENTRY wWinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE hPrevInstance, _In_ PWSTR lpCmdLine, _In_ int nCmdShow) {
#ifdef _DEBUG
    ShowConsole();
#endif // _DEBUG
    return LoadWindow(lpCmdLine);
}
#endif
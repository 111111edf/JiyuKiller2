#include "CheckUIAccess.h"
#include <shellapi.h>
#include "Core/utils/System.h"
#include "Core/main/main.h"
#include "Base/win32/dwm_util.h"
bool UIAccess = false;
HWINEVENTHOOK hHook = NULL;
using namespace nbase;
void CALLBACK Hook_WindowCreated(HWINEVENTHOOK hWinEventHook, DWORD event, HWND hWnd, LONG idObject, LONG idChild, DWORD dwEventThread, DWORD dwmsEventTime) {
    if (idObject != OBJID_WINDOW) return;
    if (!(GetWindowLong(hWnd, GWL_STYLE) & WS_POPUP)) return;
    if (!Main::hWnd) return;
    win32::SetWindowDisplayAffinityEx(hWnd, false);
    win32::SetWindowDisplayAffinityEx(hWnd, Main::DontCapture);
    PostMessageW(Main::hWnd, WM_SETOWNER, (WPARAM)hWnd, (LPARAM)dwEventThread);
}
void InitUIAccess(LPCWSTR lpCmdLine) {
    int argc = 0;
    PWSTR* argv = CommandLineToArgvW(lpCmdLine, &argc);
#ifdef _CPL_MODE
    if (argc >= 4 && _wcsicmp(argv[3], L"--set-system") == NULL)
#else
    if (argc >= 1 && _wcsicmp(argv[0], L"--set-system") == NULL)
#endif
        UIAccess = PrepareForUIAccess() == 0;
    if (!UIAccess)
        hHook = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, 0, Hook_WindowCreated, GetCurrentProcessId(), NULL, WINEVENT_OUTOFCONTEXT);
    LocalFree(argv);
}

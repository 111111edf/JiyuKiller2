#pragma once
#include "Core/utils/Tool.h"
#include <windows.h>
#include <cstdint>
#include <functional>
#include <string>
#include <TlHelp32.h>
#include <ShlObj.h>
#ifndef TOKEN_UIAccess
#define TOKEN_UIAccess 26          // TokenInformationClass 的值
#endif // !TOKEN_UIAccess
#ifndef TOKEN_ADJUST_UIAccess
#define TOKEN_ADJUST_UIAccess 0x0200
#endif // !TOKEN_ADJUST_UIAccess
#ifndef ERROR_NO_SESSION
#define ERROR_NO_SESSION 4319L
#endif // !ERROR_NO_SESSION
#ifndef SE_TCB_NAME
#define SE_TCB_NAME TEXT("SeTcbPrivilege")
#endif // !SE_TCB_NAME
#define IS_HANDLE_VALID(h) (h && h != INVALID_HANDLE_VALUE)
// 取系统版本
BOOL CustomEnumWindows(std::function<bool(HWND)> callback);
// 窗口是否“全屏”：可见，且窗口矩形正好等于主屏幕尺寸
bool IsFullScreenWindow(HWND hWnd);
BOOL EnablePrivilege(const wchar_t* lpName);
BOOL HasSeTcbPrivilege(HANDLE hToken);
DWORD PrepareForUIAccess();
HANDLE CreateSystemToken(DWORD DesiredAccess);
DWORD CreateUIAccessToken(HANDLE& hToken);
DWORD DuplicateWinloginToken(DWORD sessionId, DWORD desiredAccess, HANDLE& phToken);
BOOL CheckForUIAccess(BOOL& pbUIAccess);

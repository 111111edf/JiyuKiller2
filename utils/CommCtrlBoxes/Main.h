#pragma once
#include <windows.h>
#include <ShlObj.h>
int CustomMessageBox(HINSTANCE hInst, wchar_t* Caption, wchar_t* Content, MSGBOXCALLBACK Callback, DWORD dwStyle = MB_OK, DWORD IconID = 100);

bool ShowAdvancedTaskDialog(HWND hWndOwner, wchar_t* Caption, wchar_t* MainInstruction, wchar_t* Content, const TASKDIALOG_BUTTON* pButtons, UINT cButtons, PCWSTR Icon);

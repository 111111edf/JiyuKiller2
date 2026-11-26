#pragma once
#include <Windows.h>
extern bool UIAccess;
extern HWINEVENTHOOK hHook;
extern void InitUIAccess(LPCWSTR lpCmdLine);
// Diagnose which MH_CreateHook target fails on this machine (mirrors Hook/Hooks.cpp list).
#include <windows.h>
#include <stdio.h>
#include "MinHook.h"

static int __stdcall Dummy() { return 0; }

struct Item { const wchar_t* dll; const char* name; };

int wmain() {
    Item items[] = {
        { L"gdi32.dll", "BitBlt" }, { L"user32.dll", "SetWindowPos" },
        { L"user32.dll", "SetWindowLongW" }, { L"user32.dll", "SetWindowLongA" },
        { L"user32.dll", "MoveWindow" }, { L"user32.dll", "SetCursorPos" },
        { L"user32.dll", "mouse_event" }, { L"user32.dll", "SendInput" },
        { L"kernel32.dll", "CreateProcessW" }, { L"kernel32.dll", "CreateToolhelp32Snapshot" },
        { L"kernel32.dll", "TerminateProcess" }, { L"user32.dll", "ExitWindowsEx" },
        { L"dwmapi.dll", "DwmEnableComposition" },
        { L"user32.dll", "SendMessageA" }, { L"user32.dll", "SendMessageW" },
        { L"user32.dll", "PostMessageA" }, { L"user32.dll", "PostMessageW" },
        { L"user32.dll", "SetFocus" }, { L"user32.dll", "SetForegroundWindow" },
        { L"user32.dll", "BringWindowToTop" }, { L"user32.dll", "WindowFromPoint" },
        { L"user32.dll", "WindowFromPhysicalPoint" }, { L"user32.dll", "GetForegroundWindow" },
        { L"user32.dll", "GetCapture" }, { L"user32.dll", "EnumWindows" },
        { L"user32.dll", "EnumChildWindows" }, { L"user32.dll", "GetWindow" },
        { L"user32.dll", "GetTopWindow" }, { L"kernel32.dll", "WinExec" },
        { L"gdi32.dll", "CreateDCW" }, { L"kernel32.dll", "LoadLibraryExW" },
        { L"kernel32.dll", "LoadLibraryW" },
    };
    if (MH_Initialize() != MH_OK) { printf("MH_Initialize failed\n"); return 1; }
    int fails = 0;
    for (auto& it : items) {
        HMODULE m = GetModuleHandleW(it.dll);
        if (!m) m = LoadLibraryW(it.dll);
        void* fn = m ? (void*)GetProcAddress(m, it.name) : nullptr;
        if (!fn) { printf("%-28s MISSING\n", it.name); ++fails; continue; }
        MH_STATUS s = MH_CreateHook(fn, (void*)&Dummy, nullptr);
        if (s != MH_OK) { printf("%-28s MH_FAIL status=%d\n", it.name, (int)s); ++fails; }
    }
    void* ntdll = (void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation");
    MH_STATUS s = MH_CreateHook(ntdll, (void*)&Dummy, nullptr);
    if (s != MH_OK) { printf("%-28s MH_FAIL status=%d\n", "NtQuerySystemInformation", (int)s); ++fails; }
    printf("fails=%d\n", fails);
    return 0;
}

// Phase B: hook the *import thunks* of this module (same thing Hook.dll does with &BitBlt).
#include <windows.h>
#include <stdio.h>
#include <tlhelp32.h>
#include <dwmapi.h>
#include "MinHook.h"

static int __stdcall Dummy() { return 0; }

struct T { const char* name; void* addr; };

int wmain() {
    T items[] = {
        { "BitBlt", (void*)&BitBlt },
        { "SetWindowPos", (void*)&SetWindowPos },
        { "SetWindowLongW", (void*)&SetWindowLongW },
        { "SetWindowLongA", (void*)&SetWindowLongA },
        { "MoveWindow", (void*)&MoveWindow },
        { "SetCursorPos", (void*)&SetCursorPos },
        { "mouse_event", (void*)&mouse_event },
        { "SendInput", (void*)&SendInput },
        { "CreateProcessW", (void*)&CreateProcessW },
        { "CreateToolhelp32Snapshot", (void*)&CreateToolhelp32Snapshot },
        { "TerminateProcess", (void*)&TerminateProcess },
        { "ExitWindowsEx", (void*)&ExitWindowsEx },
        { "DwmEnableComposition", (void*)&DwmEnableComposition },
        { "SendMessageA", (void*)&SendMessageA },
        { "SendMessageW", (void*)&SendMessageW },
        { "PostMessageA", (void*)&PostMessageA },
        { "PostMessageW", (void*)&PostMessageW },
        { "SetFocus", (void*)&SetFocus },
        { "SetForegroundWindow", (void*)&SetForegroundWindow },
        { "BringWindowToTop", (void*)&BringWindowToTop },
        { "WindowFromPoint", (void*)&WindowFromPoint },
        { "WindowFromPhysicalPoint", (void*)&WindowFromPhysicalPoint },
        { "GetForegroundWindow", (void*)&GetForegroundWindow },
        { "GetCapture", (void*)&GetCapture },
        { "EnumWindows", (void*)&EnumWindows },
        { "EnumChildWindows", (void*)&EnumChildWindows },
        { "GetWindow", (void*)&GetWindow },
        { "GetTopWindow", (void*)&GetTopWindow },
        { "WinExec", (void*)&WinExec },
        { "CreateDCW", (void*)&CreateDCW },
        { "LoadLibraryExW", (void*)&LoadLibraryExW },
        { "LoadLibraryW", (void*)&LoadLibraryW },
    };
    if (MH_Initialize() != MH_OK) { printf("MH_Initialize failed\n"); return 1; }
    int fails = 0;
    for (auto& it : items) {
        printf("%-26s thunk=%p bytes=", it.name, it.addr);
        unsigned char* p = (unsigned char*)it.addr;
        for (int i = 0; i < 8; ++i) printf("%02X ", p[i]);
        MH_STATUS s = MH_CreateHook(it.addr, (void*)&Dummy, nullptr);
        printf(" status=%d\n", (int)s);
        if (s != MH_OK) ++fails;
    }
    printf("fails=%d\n", fails);
    return 0;
}


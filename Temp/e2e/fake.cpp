// Fake libTDDesk2.dll: only used to prove that Hook.dll virtualizes the
// screen-size imports of the module it is loaded into.
#include <windows.h>

extern "C" __declspec(dllexport) void __stdcall QueryScreen(int* out) {
    out[0] = GetSystemMetrics(SM_CXSCREEN);
    out[1] = GetSystemMetrics(SM_CYSCREEN);
    HDC dc = GetDC(NULL);
    out[2] = GetDeviceCaps(dc, DESKTOPHORZRES);
    out[3] = GetDeviceCaps(dc, DESKTOPVERTRES);
    ReleaseDC(NULL, dc);
}

extern "C" __declspec(dllexport) void __stdcall QueryMixed(int* out) {
    // non-screen metrics must stay untouched
    out[0] = GetSystemMetrics(SM_CXFRAME);
    out[1] = GetSystemMetrics(SM_CYFRAME);
    HDC dc = GetDC(NULL);
    out[2] = GetDeviceCaps(dc, BITSPIXEL);
    out[3] = GetDeviceCaps(dc, RASTERCAPS);
    ReleaseDC(NULL, dc);
}

BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID) { return TRUE; }

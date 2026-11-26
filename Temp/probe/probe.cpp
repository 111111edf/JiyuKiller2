// Verify libTDDesk2.dll sub_1000FF30: BOOL __stdcall(RECT* rc, DWORD* bpp)
#include <windows.h>
#include <stdio.h>

typedef BOOL(__stdcall* Fn)(RECT*, DWORD*);

int main() {
    HMODULE h = LoadLibraryW(L"F:\\proj\\JK2\\Hook\\original_dll\\libTDDesk2.dll");
    if (!h) {
        printf("LoadLibrary failed: %lu\n", GetLastError());
        return 1;
    }
    BYTE* base = (BYTE*)h;
    Fn fn = (Fn)(base + 0xFF30);
    printf("base=%p fn=%p\n", (void*)base, (void*)fn);

    RECT rc = { -1, -1, -1, -1 };
    DWORD bpp = 0;
    BOOL r = fn(&rc, &bpp);
    printf("ret=%d rc=(%ld,%ld,%ld,%ld) bpp=%lu\n",
        (int)r, rc.left, rc.top, rc.right, rc.bottom, bpp);

    HDC hdc = GetDC(NULL);
    printf("GetDeviceCaps: HORZRES=%d VERTRES=%d BITSPIXEL=%d\n",
        GetDeviceCaps(hdc, 118), GetDeviceCaps(hdc, 117), GetDeviceCaps(hdc, 12));
    ReleaseDC(NULL, hdc);
    printf("GetSystemMetrics: cx=%d cy=%d\n", GetSystemMetrics(0), GetSystemMetrics(1));
    return 0;
}

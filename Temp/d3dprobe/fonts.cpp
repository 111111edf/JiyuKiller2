#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <cstdio>

static int CALLBACK EnumProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM)
{
    wprintf(L"%s  (charset=%u)\n", lf->lfFaceName, lf->lfCharSet);
    return 1;
}

int main()
{
    HDC dc = CreateCompatibleDC(nullptr);
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &lf, EnumProc, 0, 0);
    DeleteDC(dc);
    return 0;
}

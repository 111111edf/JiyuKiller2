#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <cstdio>
#include <vector>

static void Test(const wchar_t* face, int height, const wchar_t* text)
{
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    // 32bpp top-down DIB
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 96;
    bmi.bmiHeader.biHeight = -96;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = SelectObject(dc, dib);
    memset(bits, 0, 96 * 96 * 4);

    LOGFONTW lf{};
    lf.lfHeight = -height;
    lf.lfWeight = FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = ANTIALIASED_QUALITY;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    HFONT font = CreateFontIndirectW(&lf);
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
    SIZE sz{}; GetTextExtentPoint32W(dc, text, (int)wcslen(text), &sz);
    printf("face=%ls h=%d tm=%ld ascent=%ld text=%ls extent=%ldx%ld\n", face, height, tm.tmHeight, tm.tmAscent, text, sz.cx, sz.cy);
    BOOL ok = ExtTextOutW(dc, 4, 4, 0, nullptr, text, (UINT)wcslen(text), nullptr);
    printf("  ExtTextOut ok=%d err=%lu\n", ok, GetLastError());
    int minx = 999, miny = 999, maxx = -1, maxy = -1;
    for (int y = 0; y < 96; ++y) {
        for (int x = 0; x < 96; ++x) {
            BYTE r = ((BYTE*)bits)[(y * 96 + x) * 4 + 0];
            BYTE g = ((BYTE*)bits)[(y * 96 + x) * 4 + 1];
            BYTE b = ((BYTE*)bits)[(y * 96 + x) * 4 + 2];
            BYTE a = ((BYTE*)bits)[(y * 96 + x) * 4 + 3];
            if (r || g || b || a) {
                if (x < minx) minx = x; if (x > maxx) maxx = x;
                if (y < miny) miny = y; if (y > maxy) maxy = y;
            }
        }
    }
    printf("  ink bbox=(%d,%d)-(%d,%d)\n", minx, miny, maxx, maxy);
    for (int y = miny; y <= maxy && y < miny + 30; ++y) {
        for (int x = minx; x <= maxx; ++x) {
            BYTE r = ((BYTE*)bits)[(y * 96 + x) * 4 + 0];
            putchar(" .:-=+*#%@"[r * 9 / 255]);
        }
        putchar('\n');
    }
    SelectObject(dc, oldFont); DeleteObject(font);
    SelectObject(dc, oldBmp); DeleteObject(dib);
    DeleteDC(dc); ReleaseDC(nullptr, screen);
}

int main()
{
    Test(L"Microsoft YaHei UI", 20, L"A");
    Test(L"Microsoft YaHei UI", 20, L"\u6D4B");
    Test(L"Microsoft YaHei UI", 20, L"\u6D4B\u8BD5Ab");
    Test(L"Arial", 20, L"A");
    return 0;
}

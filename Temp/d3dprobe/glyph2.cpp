#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <cstdio>
#include <initializer_list>

static MAT2 MakeMat(short v)
{
    MAT2 m{};
    m.eM11.fract = 0; m.eM11.value = v;
    m.eM12.fract = 0; m.eM12.value = 0;
    m.eM21.fract = 0; m.eM21.value = 0;
    m.eM22.fract = 0; m.eM22.value = v;
    return m;
}

static void Test(const wchar_t* face, int height)
{
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    HGDIOBJ old = SelectObject(dc, font);
    wchar_t actual[LF_FACESIZE]{};
    GetTextFaceW(dc, LF_FACESIZE, actual);
    TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
    SIZE sz{}; GetTextExtentPoint32W(dc, L"A", 1, &sz);
    WORD giA = 0, giC = 0;
    GetGlyphIndicesW(dc, L"A", 1, &giA, GGI_MARK_NONEXISTING_GLYPHS);
    GetGlyphIndicesW(dc, L"\u6D4B", 1, &giC, GGI_MARK_NONEXISTING_GLYPHS);
    printf("face=%ls actual=%ls height=%d tm=%ld/%ld/%ld extentA=%ldx%ld giA=%u giC=%u\n", face, actual, height, tm.tmHeight, tm.tmAscent, tm.tmDescent, sz.cx, sz.cy, giA, giC);
    MAT2 m = MakeMat(1);
    GLYPHMETRICS gm{};
    DWORD bytes = GetGlyphOutlineW(dc, giA, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &m);
    printf("  A gray8 bytes=%lu box=%lux%lu origin=(%ld,%ld) cell=%ld\n", bytes, gm.gmBlackBoxX, gm.gmBlackBoxY, gm.gmptGlyphOrigin.x, gm.gmptGlyphOrigin.y, gm.gmCellIncX);
    GLYPHMETRICS gm2{};
    bytes = GetGlyphOutlineW(dc, giA, GGO_NATIVE, &gm2, 0, nullptr, &m);
    printf("  A native bytes=%lu box=%lux%lu origin=(%ld,%ld) cell=%ld\n", bytes, gm2.gmBlackBoxX, gm2.gmBlackBoxY, gm2.gmptGlyphOrigin.x, gm2.gmptGlyphOrigin.y, gm2.gmCellIncX);
    GLYPHMETRICS gmC{};
    DWORD bytesC = GetGlyphOutlineW(dc, giC, GGO_GRAY8_BITMAP, &gmC, 0, nullptr, &m);
    printf("  C gray8 bytes=%lu box=%lux%lu origin=(%ld,%ld) cell=%ld\n", bytesC, gmC.gmBlackBoxX, gmC.gmBlackBoxY, gmC.gmptGlyphOrigin.x, gmC.gmptGlyphOrigin.y, gmC.gmCellIncX);
    SelectObject(dc, old); DeleteObject(font); DeleteDC(dc);
}

int main()
{
    for (const wchar_t* f : { L"Microsoft YaHei UI", L"Arial", L"Segoe UI", L"Microsoft JhengHei" }) {
        for (int h : {20, 14}) Test(f, h);
    }
    return 0;
}

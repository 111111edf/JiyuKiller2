#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <cstdio>
#include <initializer_list>

static MAT2 MakeMat(short v)
{
    MAT2 m{};
    m.eM11.fract = 0; m.eM11.value = v;
    m.eM22.fract = 0; m.eM22.value = v;
    return m;
}

static double Fix(FIXED f) { return (double)f.value + (double)f.fract / 65536.0; }

static void Test(const wchar_t* face, int height)
{
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    SelectObject(dc, font);
    TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
    OUTLINETEXTMETRICW otm{};
    UINT otmSize = GetOutlineTextMetricsW(dc, sizeof(otm), &otm);
    WORD gi = 0; GetGlyphIndicesW(dc, L"A", 1, &gi, GGI_MARK_NONEXISTING_GLYPHS);
    MAT2 m = MakeMat(1);
    GLYPHMETRICS gm{};
    GetGlyphOutlineW(dc, gi, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &m);
    GLYPHMETRICS gmN{};
    DWORD bytesN = GetGlyphOutlineW(dc, gi, GGO_NATIVE, &gmN, 0, nullptr, &m);
    printf("%ls h=%d tm=%ld otm=%u em=%u box=%lux%lu cell=%ld native=%lu/%lux%lu\n", face, height,
        tm.tmHeight, otmSize, otmSize ? otm.otmEMSquare : 0, gm.gmBlackBoxX, gm.gmBlackBoxY, gm.gmCellIncX, bytesN, gmN.gmBlackBoxX, gmN.gmBlackBoxY);
    if (bytesN > 0 && bytesN < 100000) {
        BYTE* buf = new BYTE[bytesN];
        GetGlyphOutlineW(dc, gi, GGO_NATIVE, &gmN, bytesN, buf, &m);
        TTPOLYGONHEADER* ph = (TTPOLYGONHEADER*)buf;
        printf("  native first: type=%lu pfx=%.2f pfy=%.2f\n", ph->dwType, Fix(ph->pfxStart.x), Fix(ph->pfxStart.y));
        delete[] buf;
    }
    DeleteObject(font); DeleteDC(dc);
}

int main()
{
    const wchar_t* faces[] = { L"Microsoft YaHei UI", L"Microsoft JhengHei", L"Arial" };
    int heights[] = { 10, 12, 14, 16, 20, 24, 32, 48 };
    for (auto f : faces) for (int h : heights) Test(f, h);
    return 0;
}

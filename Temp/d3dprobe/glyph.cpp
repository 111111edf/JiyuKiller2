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

int main()
{
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    SelectObject(dc, font);
    WORD gi = 0;
    GetGlyphIndicesW(dc, L"A", 1, &gi, GGI_MARK_NONEXISTING_GLYPHS);
    printf("gi=%u\n", gi);
    const wchar_t* names[] = { L"GGO_BITMAP", L"GGO_GRAY2_BITMAP", L"GGO_GRAY4_BITMAP", L"GGO_GRAY8_BITMAP", L"GGO_NATIVE" };
    UINT modes[] = { GGO_BITMAP, GGO_GRAY2_BITMAP, GGO_GRAY4_BITMAP, GGO_GRAY8_BITMAP, GGO_NATIVE };
    for (short v : {1, 0}) {
        for (int k = 0; k < 5; ++k) {
            GLYPHMETRICS gm{};
            MAT2 m = MakeMat(v);
            SetLastError(0);
            DWORD size = GetGlyphOutlineW(dc, gi, modes[k], &gm, 0, nullptr, &m);
            printf("mat=%d mode=%s size=%lu err=%lu blackbox=%lux%lu cell=%ld origin=(%ld,%ld)\n",
                v, names[k], size, GetLastError(), gm.gmBlackBoxX, gm.gmBlackBoxY, gm.gmCellIncX, gm.gmptGlyphOrigin.x, gm.gmptGlyphOrigin.y);
        }
    }
    DeleteObject(font); DeleteDC(dc);
    return 0;
}

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <gdiplus.h>
#include <cstdio>
#pragma comment(lib, "gdiplus.lib")

int main()
{
    FILE* fp = nullptr;
    fopen_s(&fp, "alpha_out.txt", "w");
    if (!fp) return 2;
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    Gdiplus::Status ss = Gdiplus::GdiplusStartup(&token, &in, nullptr);
    fprintf(fp, "startup=%d token=%llu\n", (int)ss, (unsigned long long)token);
    Gdiplus::Bitmap bmp(4, 4, PixelFormat32bppARGB);
    Gdiplus::Graphics g(&bmp);
    Gdiplus::Status cs = g.Clear(Gdiplus::Color(128, 255, 0, 0));
    fprintf(fp, "clear=%d\n", (int)cs);
    HBITMAP hb = nullptr;
    Gdiplus::Status st = bmp.GetHBITMAP(Gdiplus::Color(0, 0, 0), &hb);
    fprintf(fp, "status=%d hb=%p\n", (int)st, (void*)hb);
    if (hb) {
        BITMAP bm{};
        GetObject(hb, sizeof(bm), &bm);
        fprintf(fp, "bits=%p w=%ld h=%ld bpp=%u\n", bm.bmBits, bm.bmWidth, bm.bmHeight, bm.bmBitsPixel);
        if (bm.bmBits) {
            BYTE* p = (BYTE*)bm.bmBits;
            for (int i = 0; i < 4; ++i) fprintf(fp, "pixel[%d] = B%u G%u R%u A%u\n", i, p[i*4+0], p[i*4+1], p[i*4+2], p[i*4+3]);
        }
        DeleteObject(hb);
    }
    Gdiplus::GdiplusShutdown(token);
    fclose(fp);
    return 0;
}

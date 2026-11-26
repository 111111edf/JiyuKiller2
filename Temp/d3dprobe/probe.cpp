#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <cstdio>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

typedef HRESULT(WINAPI* PFN_D3DCompile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*,
    LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);

static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static const char* kVS = R"(
struct VSIn { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR0; };
VSOut main(VSIn i) { VSOut o; o.pos = float4(i.pos,0,1); o.uv=i.uv; o.col=i.col; return o; }
)";

int main()
{
    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_10_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, _countof(levels), D3D11_SDK_VERSION, &g_dev, &got, &g_ctx);
    printf("hardware hr=0x%08lX level=%d dev=%p ctx=%p\n", (unsigned long)hr, (int)got, (void*)g_dev, (void*)g_ctx);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, _countof(levels), D3D11_SDK_VERSION, &g_dev, &got, &g_ctx);
        printf("warp hr=0x%08lX level=%d dev=%p ctx=%p\n", (unsigned long)hr, (int)got, (void*)g_dev, (void*)g_ctx);
    }
    if (!g_dev) return 1;
    for (UINT s : {1u, 2u, 4u, 8u}) {
        UINT q = 0;
        HRESULT h = g_dev->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, s, &q);
        printf("msaa %u: hr=0x%08lX quality=%u\n", s, (unsigned long)h, q);
    }

    HMODULE comp = LoadLibraryW(L"d3dcompiler_47.dll");
    printf("d3dcompiler=%p\n", (void*)comp);
    if (comp) {
        auto fn = (PFN_D3DCompile)GetProcAddress(comp, "D3DCompile");
        ID3DBlob* blob = nullptr; ID3DBlob* err = nullptr;
        HRESULT h = fn(kVS, strlen(kVS), "probe.hlsl", nullptr, nullptr, "main", "vs_4_0", 0, 0, &blob, &err);
        printf("compile vs hr=0x%08lX blob=%p err=%s\n", (unsigned long)h, (void*)blob, err ? (const char*)err->GetBufferPointer() : "-");
    }

    // GDI glyph probe
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
    printf("tm height=%ld ascent=%ld descent=%ld extlead=%ld\n", tm.tmHeight, tm.tmAscent, tm.tmDescent, tm.tmExternalLeading);
    const wchar_t* test = L"A\u6D4B";
    WORD gi[8]{}; DWORD ggFlags = GGI_MARK_NONEXISTING_GLYPHS;
    BOOL ok = GetGlyphIndicesW(dc, test, 2, gi, ggFlags);
    printf("glyph indices ok=%d A=%u CE=%u\n", ok, gi[0], gi[1]);
    for (int i = 0; i < 2; ++i) {
        GLYPHMETRICS gm{}; MAT2 mat = { {0x00010000,0},{0,0},{0,0},{0x00010000} };
        DWORD size = GetGlyphOutlineW(dc, gi[i], GGO_GRAY8_BITMAP, &gm, 0, nullptr, &mat);
        printf("glyph %u size=%lu origin=(%ld,%ld) cell=(%ld,%ld) blackbox=(%ld,%ld,%ld,%ld)\n", gi[i], size, gm.gmptGlyphOrigin.x, gm.gmptGlyphOrigin.y, gm.gmCellIncX, gm.gmCellIncY, gm.gmBlackBoxX, gm.gmBlackBoxY);
        std::vector<BYTE> buf(size ? size : 1);
        DWORD size2 = GetGlyphOutlineW(dc, gi[i], GGO_GRAY8_BITMAP, &gm, size, buf.data(), &mat);
        int nonZero = 0; for (BYTE b : buf) if (b) ++nonZero;
        printf("  second size=%lu nonzero=%d\n", size2, nonZero);
    }
    SelectObject(dc, old); DeleteObject(font); DeleteDC(dc);

    // MSAA update/copy probe
    D3D11_TEXTURE2D_DESC d{};
    d.Width = 64; d.Height = 64; d.MipLevels = 1; d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 4; d.SampleDesc.Quality = 0;
    d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D* msaa = nullptr;
    hr = g_dev->CreateTexture2D(&d, nullptr, &msaa);
    printf("msaa tex hr=0x%08lX tex=%p\n", (unsigned long)hr, (void*)msaa);
    if (msaa) {
        std::vector<unsigned> pix(64 * 64, 0xFF00FF00u);
        g_ctx->UpdateSubresource(msaa, 0, nullptr, pix.data(), 64 * 4, 0);
        printf("UpdateSubresource msaa issued\n");
        D3D11_TEXTURE2D_DESC sd = d; sd.SampleDesc.Count = 1; sd.Usage = D3D11_USAGE_DEFAULT; sd.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ID3D11Texture2D* resolve = nullptr;
        g_dev->CreateTexture2D(&sd, nullptr, &resolve);
        g_ctx->ResolveSubresource(resolve, 0, msaa, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
        printf("ResolveSubresource issued\n");
        sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ID3D11Texture2D* staging = nullptr;
        g_dev->CreateTexture2D(&sd, nullptr, &staging);
        g_ctx->CopyResource(staging, resolve);
        printf("CopyResource resolve-staging issued\n");
        D3D11_MAPPED_SUBRESOURCE map{};
        hr = g_ctx->Map(staging, 0, D3D11_MAP_READ, 0, &map);
        printf("Map msaa staging hr=0x%08lX\n", (unsigned long)hr);
        if (SUCCEEDED(hr)) g_ctx->Unmap(staging, 0);
        if (staging) staging->Release();
        if (resolve) resolve->Release();
        msaa->Release();
    }
    g_ctx->Release(); g_dev->Release();
    return 0;
}

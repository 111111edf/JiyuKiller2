#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <dwrite.h>
#include <cstdio>
#include <vector>
#include <algorithm>

#pragma comment(lib, "dwrite.lib")

static IDWriteFactory* g_factory = nullptr;
static IDWriteGdiInterop* g_gdi = nullptr;

static void DumpGlyph(const wchar_t* label, IDWriteFontFace* face, UINT16 glyph, float emSize,
	DWRITE_RENDERING_MODE mode, const char* path)
{
	float advance = 0.0f;
	DWRITE_GLYPH_RUN run{};
	run.fontFace = face;
	run.fontEmSize = emSize;
	run.glyphCount = 1;
	run.glyphIndices = &glyph;
	run.glyphAdvances = &advance;
	run.glyphOffsets = nullptr;
	run.isSideways = FALSE;
	run.bidiLevel = 0;

	IDWriteGlyphRunAnalysis* analysis = nullptr;
	HRESULT hr = g_factory->CreateGlyphRunAnalysis(&run, 1.0f, nullptr, mode,
		DWRITE_MEASURING_MODE_NATURAL, 0.0f, 0.0f, &analysis);
	if (FAILED(hr))
	{
		printf("%ls mode=%d create failed hr=0x%08lX\n", label, (int)mode, (unsigned long)hr);
		return;
	}

	RECT bounds{};
	hr = analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds);
	if (FAILED(hr) || bounds.right <= bounds.left || bounds.bottom <= bounds.top)
	{
		printf("%ls mode=%d bounds failed hr=0x%08lX rect=%ld,%ld,%ld,%ld\n", label, (int)mode,
			(unsigned long)hr, bounds.left, bounds.top, bounds.right, bounds.bottom);
		analysis->Release();
		return;
	}

	int width = bounds.right - bounds.left;
	int height = bounds.bottom - bounds.top;
	std::vector<BYTE> texture(width * height * 3);
	hr = analysis->CreateAlphaTexture(DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds, texture.data(), (UINT32)texture.size());
	if (FAILED(hr))
	{
		printf("%ls mode=%d texture failed hr=0x%08lX\n", label, (int)mode, (unsigned long)hr);
		analysis->Release();
		return;
	}

	int ink = 0;
	int maxValue = 0;
	for (size_t i = 0; i < texture.size(); ++i)
	{
		if (texture[i]) ++ink;
		maxValue = std::max<int>(maxValue, texture[i]);
	}
	printf("%ls mode=%d bounds=(%ld,%ld,%ld,%ld) size=%dx%d ink=%d max=%d\n", label, (int)mode,
		bounds.left, bounds.top, bounds.right, bounds.bottom, width, height, ink, maxValue);

	// Save a grayscale preview: average ClearType channels, scale x4.
	int scale = 4;
	std::vector<BYTE> gray(width * height);
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x)
		{
			int i = (y * width + x) * 3;
			gray[y * width + x] = (BYTE)((texture[i] + texture[i + 1] + texture[i + 2]) / 3);
		}

	wchar_t file[512]{};
	swprintf_s(file, L"%hs", path);
	BITMAPINFO info{};
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = width * scale;
	info.bmiHeader.biHeight = -height * scale;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;
	void* bits = nullptr;
	HDC screen = GetDC(nullptr);
	HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	ReleaseDC(nullptr, screen);
	if (bitmap && bits)
	{
		BYTE* pixels = (BYTE*)bits;
		for (int y = 0; y < height * scale; ++y)
			for (int x = 0; x < width * scale; ++x)
			{
				BYTE v = gray[(y / scale) * width + (x / scale)];
				BYTE* p = pixels + (y * width * scale + x) * 4;
				p[0] = p[1] = p[2] = v;
				p[3] = 255;
			}
		// Minimal BMP writer
		BITMAPFILEHEADER fh{};
		BITMAPINFOHEADER ih = info.bmiHeader;
		DWORD dataSize = width * scale * height * scale * 4;
		fh.bfType = 0x4D42;
		fh.bfOffBits = sizeof(fh) + sizeof(ih);
		fh.bfSize = fh.bfOffBits + dataSize;
		FILE* fp = nullptr;
		_wfopen_s(&fp, file, L"wb");
		if (fp)
		{
			fwrite(&fh, sizeof(fh), 1, fp);
			fwrite(&ih, sizeof(ih), 1, fp);
			fwrite(pixels, dataSize, 1, fp);
			fclose(fp);
		}
		DeleteObject(bitmap);
	}
	analysis->Release();
}

int main()
{
	HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
		reinterpret_cast<IUnknown**>(&g_factory));
	printf("factory hr=0x%08lX\n", (unsigned long)hr);
	if (FAILED(hr)) return 1;
	hr = g_factory->GetGdiInterop(&g_gdi);
	printf("gdi interop hr=0x%08lX\n", (unsigned long)hr);
	if (FAILED(hr)) return 1;

	HDC dc = CreateCompatibleDC(nullptr);
	HFONT font = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
	SelectObject(dc, font);

	IDWriteFontFace* face = nullptr;
	hr = g_gdi->CreateFontFaceFromHdc(dc, &face);
	printf("face hr=0x%08lX\n", (unsigned long)hr);
	if (FAILED(hr)) return 1;

	DWRITE_FONT_METRICS metrics{};
	face->GetMetrics(&metrics);
	printf("metrics em=%u ascent=%u descent=%u\n", metrics.designUnitsPerEm, metrics.ascent, metrics.descent);
	TEXTMETRICW tm{};
	GetTextMetricsW(dc, &tm);
	printf("gdi tm height=%ld ascent=%ld\n", tm.tmHeight, tm.tmAscent);
	float emSize = (float)tm.tmHeight * metrics.designUnitsPerEm / (metrics.ascent + metrics.descent);
	printf("emSize=%.3f\n", emSize);

	UINT32 cpA = L'A';
	UINT32 cpC = 0x6D4B;
	UINT16 glyphA = 0, glyphC = 0;
	face->GetGlyphIndices(&cpA, 1, &glyphA);
	face->GetGlyphIndices(&cpC, 1, &glyphC);
	printf("glyphA=%u glyphC=%u\n", glyphA, glyphC);

	DWRITE_RENDERING_MODE modes[] = {
		DWRITE_RENDERING_MODE_CLEARTYPE_GDI_CLASSIC,
		DWRITE_RENDERING_MODE_CLEARTYPE_GDI_NATURAL,
		DWRITE_RENDERING_MODE_CLEARTYPE_NATURAL,
		DWRITE_RENDERING_MODE_CLEARTYPE_NATURAL_SYMMETRIC,
		DWRITE_RENDERING_MODE_NATURAL,
		DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
	};
	for (int i = 0; i < 6; ++i)
	{
		char path[128]{};
		sprintf_s(path, "F:\\proj\\JK2\\Temp\\render_test\\out\\dwrite_A_%d.bmp", i);
		DumpGlyph(L"A", face, glyphA, emSize, modes[i], path);
	}

	face->Release();
	DeleteObject(font);
	DeleteDC(dc);
	g_gdi->Release();
	g_factory->Release();
	return 0;
}

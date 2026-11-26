#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <gdiplus.h>
#include <crtdbg.h>
#include <cstdio>
#include <cstddef>
#include <cmath>
#include <vector>
#include <string>
#include <memory>

#include "UIlib.h"
#include "Render/D3D11/D3D11Factory.h"
#include "Render/D3D11/D3D11Context.h"
#include "Render/D3D11/D3D11Device.h"
#include "Render/D3D11/D3D11Path.h"
#include "Render/D3D11/D3D11Pen.h"
#include "Render/D3D11/D3D11Brush.h"
#include "Render/GDI+/Factory.h"

#undef min
#undef max

#pragma comment(lib, "gdiplus.lib")

using namespace ui;

static int g_failures = 0;
static int g_checks = 0;


#define CHECK(condition, message) \
	do { \
		++g_checks; \
		if (!(condition)) { ++g_failures; std::printf("FAIL: %s (%s:%d)\n", message, __FILE__, __LINE__); } \
	} while (0)

struct Snapshot
{
	int width = 0;
	int height = 0;
	std::vector<BYTE> bgra;
};

static Snapshot Capture(IRenderContext* context)
{
	Snapshot snapshot;
	snapshot.width = context->GetWidth();
	snapshot.height = context->GetHeight();
	BYTE* bits = context->GetBits();
	if (bits && snapshot.width > 0 && snapshot.height > 0)
		snapshot.bgra.assign(bits, bits + static_cast<size_t>(snapshot.width) * snapshot.height * 4);
	return snapshot;
}

static bool Near(int value, int expected, int tolerance = 2)
{
	return std::abs(value - expected) <= tolerance;
}

static void Check(bool condition, const char* message)
{
	++g_checks;
	if (!condition)
	{
		++g_failures;
		std::printf("FAIL: %s\n", message);
	}
}

static void CheckPixel(const Snapshot& snapshot, int x, int y, int a, int r, int g, int b,
	const char* name, int tolerance = 2)
{
	++g_checks;
	if (x < 0 || y < 0 || x >= snapshot.width || y >= snapshot.height || snapshot.bgra.empty())
	{
		++g_failures;
		std::printf("FAIL: %s (out of bounds %d,%d)\n", name, x, y);
		return;
	}
	const BYTE* pixel = snapshot.bgra.data() + (static_cast<size_t>(y) * snapshot.width + x) * 4;
	if (!Near(pixel[3], a, tolerance) || !Near(pixel[2], r, tolerance) ||
		!Near(pixel[1], g, tolerance) || !Near(pixel[0], b, tolerance))
	{
		++g_failures;
		std::printf("FAIL: %s at (%d,%d): got A=%u R=%u G=%u B=%u, expected A=%d R=%d G=%d B=%d\n",
			name, x, y, pixel[3], pixel[2], pixel[1], pixel[0], a, r, g, b);
	}
}

static int CountNonTransparent(const Snapshot& snapshot, const UiRect& rc)
{
	int count = 0;
	for (int y = std::max(0, static_cast<int>(rc.top)); y < std::min(snapshot.height, static_cast<int>(rc.bottom)); ++y)
	{
		for (int x = std::max(0, static_cast<int>(rc.left)); x < std::min(snapshot.width, static_cast<int>(rc.right)); ++x)
		{
			const BYTE* pixel = snapshot.bgra.data() + (static_cast<size_t>(y) * snapshot.width + x) * 4;
			if (pixel[3] > 8)
				++count;
		}
	}
	return count;
}

static int GetEncoderClsid(const WCHAR* format, CLSID* clsid)
{
	UINT count = 0;
	UINT size = 0;
	Gdiplus::GetImageEncodersSize(&count, &size);
	if (size == 0)
		return -1;
	std::vector<BYTE> buffer(size);
	Gdiplus::ImageCodecInfo* codecs = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buffer.data());
	Gdiplus::GetImageEncoders(count, size, codecs);
	for (UINT i = 0; i < count; ++i)
	{
		if (wcscmp(codecs[i].MimeType, format) == 0)
		{
			*clsid = codecs[i].Clsid;
			return static_cast<int>(i);
		}
	}
	return -1;
}

static void SavePng(const Snapshot& snapshot, const std::wstring& path)
{
	if (snapshot.bgra.empty())
		return;

	Gdiplus::Bitmap bitmap(snapshot.width, snapshot.height, PixelFormat32bppPARGB);
	Gdiplus::Rect rect(0, 0, snapshot.width, snapshot.height);
	Gdiplus::BitmapData data{};
	if (bitmap.LockBits(&rect, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &data) != Gdiplus::Ok)
		return;

	BYTE* scan0 = static_cast<BYTE*>(data.Scan0);
	const int stride = data.Stride;
	for (int y = 0; y < snapshot.height; ++y)
	{
		BYTE* destination = stride >= 0
			? scan0 + static_cast<size_t>(y) * stride
			: scan0 + static_cast<size_t>(snapshot.height - 1 - y) * (-stride);
		memcpy(destination,
			snapshot.bgra.data() + static_cast<size_t>(y) * snapshot.width * 4,
			static_cast<size_t>(snapshot.width) * 4);
	}
	bitmap.UnlockBits(&data);

	CLSID pngClsid{};
	if (GetEncoderClsid(L"image/png", &pngClsid) >= 0)
		bitmap.Save(path.c_str(), &pngClsid, nullptr);
}

static HBITMAP CreatePremultipliedBitmap(int width, int height, BYTE b, BYTE g, BYTE r, BYTE a)
{
	BITMAPINFO info{};
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = width;
	info.bmiHeader.biHeight = -height;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;

	void* bits = nullptr;
	HDC screen = ::GetDC(NULL);
	HBITMAP bitmap = ::CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	::ReleaseDC(NULL, screen);
	if (!bitmap || !bits)
		return nullptr;

	BYTE* pixels = static_cast<BYTE*>(bits);
	for (int i = 0; i < width * height; ++i)
	{
		pixels[i * 4 + 0] = b;
		pixels[i * 4 + 1] = g;
		pixels[i * 4 + 2] = r;
		pixels[i * 4 + 3] = a;
	}
	return bitmap;
}

static HBITMAP CreateHalfSplitBitmap(int width, int height)
{
	BITMAPINFO info{};
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = width;
	info.bmiHeader.biHeight = -height;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;

	void* bits = nullptr;
	HDC screen = ::GetDC(NULL);
	HBITMAP bitmap = ::CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	::ReleaseDC(NULL, screen);
	if (!bitmap || !bits)
		return nullptr;

	BYTE* pixels = static_cast<BYTE*>(bits);
	for (int y = 0; y < height; ++y)
	{
		for (int x = 0; x < width; ++x)
		{
			BYTE* pixel = pixels + (y * width + x) * 4;
			if (x < width / 2)
			{
				pixel[0] = 0; pixel[1] = 0; pixel[2] = 255; pixel[3] = 255;
			}
			else
			{
				pixel[0] = 255; pixel[1] = 0; pixel[2] = 0; pixel[3] = 255;
			}
		}
	}
	return bitmap;
}

static void TestSolidAndAlpha(std::unique_ptr<IRenderContext>& context, const std::wstring& output)
{
	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 10, 10, 255, 255, 0, 0, "opaque red");
	SavePng(snapshot, output + L"\\solid.png");

	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0x80FF0000, 255);
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 10, 10, 128, 128, 0, 0, "half transparent red", 3);

	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 128);
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 10, 10, 128, 128, 0, 0, "fade red", 3);
}

static void TestClip(std::unique_ptr<IRenderContext>& context)
{
	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->SetClip(UiRect(16, 16, 48, 48));
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->ClearClip();

	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 8, 8, 255, 255, 0, 0, "rect clip outside");
	CheckPixel(snapshot, 32, 32, 255, 0, 0, 255, "rect clip inside");
	CheckPixel(snapshot, 16, 16, 255, 0, 0, 255, "rect clip edge");

	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->SetRoundClip(UiRect(16, 16, 48, 48), 16, 16);
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->ClearClip();

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 17, 17, 255, 255, 0, 0, "round clip corner");
	CheckPixel(snapshot, 32, 32, 255, 0, 0, 255, "round clip center");
	CheckPixel(snapshot, 32, 17, 255, 0, 0, 255, "round clip top middle", 5);
	SavePng(snapshot, L"F:\\proj\\JK2\\Temp\\render_test\\out\\clip_round.png");
}

static void TestWindowOrg(std::unique_ptr<IRenderContext>& context)
{
	context->Clear();
	CPoint old = context->SetWindowOrg(CPoint(16, 16));
	context->DrawColor(UiRect(16, 16, 32, 32), 0xFF00FF00, 255);
	context->SetWindowOrg(old);

	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 0, 0, 255, 0, 255, 0, "window org origin");
	CheckPixel(snapshot, 24, 24, 0, 0, 0, 0, "window org outside");
}

static void TestLinesAndShapes(std::unique_ptr<IRenderContext>& context, RenderFactory_D3D11& factory,
	const std::wstring& output)
{
	context->Clear();
	context->DrawLine(UiRect(8, 8, 56, 56), 4, 0xFF00FF00);
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 32, 32, 255, 0, 255, 0, "diagonal line", 40);

	context->Clear();
	context->DrawRect(UiRect(8, 8, 56, 56), 2, 0xFF00FF00);
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 8, 32, 255, 0, 255, 0, "rect stroke edge", 40);
	CheckPixel(snapshot, 32, 32, 0, 0, 0, 0, "rect stroke interior");

	context->Clear();
	context->DrawRoundRect(UiRect(8, 8, 56, 56), CSize(16, 16), 2, 0xFF00FF00);
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 32, 8, 255, 0, 255, 0, "round stroke top", 40);
	CheckPixel(snapshot, 8, 8, 0, 0, 0, 0, "round stroke corner");

	context->Clear();
	context->FillEllipse(UiRect(8, 8, 56, 56), 0xFF00FF00);
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 32, 32, 255, 0, 255, 0, "filled ellipse", 5);
	CheckPixel(snapshot, 10, 10, 0, 0, 0, 0, "filled ellipse corner");

	context->Clear();
	context->DrawEllipse(UiRect(8, 8, 56, 56), 2, 0xFF00FF00);
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 32, 8, 255, 0, 255, 0, "ellipse stroke top", 40);
	CheckPixel(snapshot, 32, 32, 0, 0, 0, 0, "ellipse stroke interior");

	std::unique_ptr<IPen> pen(factory.CreatePen(0xFF00FFFF, 3));
	context->Clear();
	context->DrawBezier(pen.get(), 8, 56, 24, 8, 40, 8, 56, 56);
	snapshot = Capture(context.get());
	Check(snapshot.width > 0, "bezier rendered");
	Check(CountNonTransparent(snapshot, UiRect(0, 0, 64, 64)) > 20, "bezier has ink");
	SavePng(snapshot, output + L"\\shapes.png");
}

static void TestPaths(std::unique_ptr<IRenderContext>& context, RenderFactory_D3D11& factory)
{
	std::unique_ptr<IPath> path(factory.CreatePath());
	CPoint triangle[] = { { 16, 16 }, { 48, 16 }, { 32, 48 } };
	path->AddPolygon(triangle, 3);
	Check(path->IsContainsPoint(32, 24), "path contains point");
	Check(!path->IsContainsPoint(8, 8), "path does not contain outer point");
	Check(path->GetBound(nullptr).GetWidth() >= 31, "path bounds");

	std::unique_ptr<IBrush> brush(factory.CreateBrush(0xFF00FF00));
	context->Clear();
	context->FillPath(path.get(), brush.get());
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 32, 24, 255, 0, 255, 0, "path fill");
	CheckPixel(snapshot, 8, 8, 0, 0, 0, 0, "path fill outside");

	std::unique_ptr<IPen> pen(factory.CreatePen(0xFFFF0000, 3));
	context->Clear();
	context->DrawPath(path.get(), pen.get());
	snapshot = Capture(context.get());
	Check(CountNonTransparent(snapshot, UiRect(0, 0, 64, 64)) > 20, "path stroke has ink");

	// Even-odd hole vs winding fill.
	std::unique_ptr<IPath> hole(factory.CreatePath());
	hole->SetFillMode(IPath::FillModeAlternate);
	hole->AddRect(16, 16, 48, 48);
	hole->AddRect(24, 24, 40, 40);
	context->Clear();
	context->FillPath(hole.get(), brush.get());
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 32, 32, 0, 0, 0, 0, "even-odd hole center");
	CheckPixel(snapshot, 20, 32, 255, 0, 255, 0, "even-odd ring");

	hole->SetFillMode(IPath::FillModeWinding);
	context->Clear();
	context->FillPath(hole.get(), brush.get());
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 32, 32, 255, 0, 255, 0, "winding fills center");
}

static void TestText(std::unique_ptr<IRenderContext>& context, const std::wstring& output)
{
	context->Clear();
	context->DrawText(UiRect(4, 4, 200, 48), L"\u6D4B\u8BD5Ab12", 0xFFFFFFFF,
		L"test14", DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	Snapshot snapshot = Capture(context.get());
	int ink = CountNonTransparent(snapshot, UiRect(0, 0, 200, 48));
	Check(ink > 30, "text has ink");
	Check(CountNonTransparent(snapshot, UiRect(200, 0, 220, 48)) == 0, "text clipped to rect");
	SavePng(snapshot, output + L"\\text.png");

	UiRect measured = context->MeasureText(L"\u6D4B\u8BD5Ab12", L"test14",
		DT_LEFT | DT_SINGLELINE, DUI_NOSET_VALUE);
	Check(measured.GetWidth() > 20, "measured text width");
	Check(measured.GetHeight() > 10, "measured text height");

	context->Clear();
	context->DrawText(UiRect(4, 4, 60, 40), L"\u6D4B\u8BD5Ab12\u6D4B\u8BD5", 0xFFFFFFFF,
		L"test14", DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	snapshot = Capture(context.get());
	Check(CountNonTransparent(snapshot, UiRect(60, 0, 80, 40)) == 0, "ellipsis clipped");

	context->Clear();
	context->DrawText(UiRect(4, 4, 100, 100), L"\u6D4B\u8BD5Ab12\u6D4B\u8BD5", 0xFFFFFFFF,
		L"test14", DT_LEFT | DT_TOP);
	snapshot = Capture(context.get());
	Check(CountNonTransparent(snapshot, UiRect(0, 0, 100, 100)) > 30, "wrapped text has ink");
	SavePng(snapshot, output + L"\\text_wrap.png");
}

static HBITMAP CreateTopDownRowsBitmap();

static void TestImage(std::unique_ptr<IRenderContext>& context, const std::wstring& output)
{
	HBITMAP bitmap = CreatePremultipliedBitmap(8, 8, 0, 0, 128, 128);	Check(bitmap != nullptr, "image bitmap");
	if (!bitmap)
		return;

	context->Clear();
	context->DrawImage(UiRect(0, 0, 64, 64), bitmap, true,
		UiRect(8, 8, 40, 40), UiRect(0, 0, 8, 8), UiRect());
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 20, 20, 128, 128, 0, 0, "drawn image", 5);
	CheckPixel(snapshot, 4, 4, 0, 0, 0, 0, "image outside");
	SavePng(snapshot, output + L"\\image.png");

	context->Clear();
	context->DrawImage(UiRect(0, 0, 64, 64), bitmap, true,
		UiRect(0, 0, 64, 64), UiRect(0, 0, 8, 8), UiRect(2, 2, 2, 2));
	snapshot = Capture(context.get());
	Check(CountNonTransparent(snapshot, UiRect(0, 0, 64, 64)) > 1000, "nine slice has ink");
	SavePng(snapshot, output + L"\\image_nine.png");

	HBITMAP split = CreateHalfSplitBitmap(4, 4);
	context->Clear();
	context->DrawImage(UiRect(0, 0, 64, 64), split, true,
		UiRect(0, 0, 64, 64), UiRect(0, 0, 4, 4), UiRect(1, 1, 1, 1));
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 2, 2, 255, 255, 0, 0, "nine slice top left");
	CheckPixel(snapshot, 61, 2, 255, 0, 0, 255, "nine slice top right");
	CheckPixel(snapshot, 2, 61, 255, 255, 0, 0, "nine slice bottom left");
	CheckPixel(snapshot, 61, 61, 255, 0, 0, 255, "nine slice bottom right");
	Check(CountNonTransparent(snapshot, UiRect(28, 28, 36, 36)) > 0, "nine slice middle");
	::DeleteObject(split);

	::DeleteObject(bitmap);

	// GDI+ GetHBITMAP returns a bottom-up DIB; verify the D3D upload flips it.
	Gdiplus::Bitmap oriented(4, 4, PixelFormat32bppARGB);
	{
		Gdiplus::Graphics graphics(&oriented);
		Gdiplus::SolidBrush red(Gdiplus::Color(255, 255, 0, 0));
		Gdiplus::SolidBrush blue(Gdiplus::Color(255, 0, 0, 255));
		graphics.FillRectangle(&red, 0, 0, 4, 2);
		graphics.FillRectangle(&blue, 0, 2, 4, 2);
	}
	HBITMAP orientedBitmap = nullptr;
	oriented.GetHBITMAP(Gdiplus::Color(0, 0, 0), &orientedBitmap);
	if (orientedBitmap)
	{
		context->Clear();
		context->DrawImage(UiRect(0, 0, 64, 64), orientedBitmap, true,
			UiRect(0, 0, 4, 4), UiRect(0, 0, 4, 4), UiRect());
		snapshot = Capture(context.get());
		CheckPixel(snapshot, 1, 1, 255, 255, 0, 0, "gdi+ hbitmap top row");
		CheckPixel(snapshot, 1, 2, 255, 0, 0, 255, "gdi+ hbitmap bottom row");
		::DeleteObject(orientedBitmap);
	}

	HBITMAP topDown = CreateTopDownRowsBitmap();
	if (topDown)
	{
		context->Clear();
		context->DrawImage(UiRect(0, 0, 64, 64), topDown, true,
			UiRect(0, 0, 4, 4), UiRect(0, 0, 4, 4), UiRect());
		snapshot = Capture(context.get());
		CheckPixel(snapshot, 1, 1, 255, 255, 0, 0, "top-down hbitmap top row");
		CheckPixel(snapshot, 1, 2, 255, 0, 0, 255, "top-down hbitmap bottom row");
		::DeleteObject(topDown);
	}

	Gdiplus::Bitmap alphaSource(2, 2, PixelFormat32bppARGB);
	{
		Gdiplus::Graphics graphics(&alphaSource);
		graphics.Clear(Gdiplus::Color(128, 255, 0, 0));
	}
	HBITMAP alphaBitmap = nullptr;
	alphaSource.GetHBITMAP(Gdiplus::Color(0, 0, 0), &alphaBitmap);
	if (alphaBitmap)
	{
		context->Clear();
		context->DrawImage(UiRect(0, 0, 64, 64), alphaBitmap, true,
			UiRect(0, 0, 2, 2), UiRect(0, 0, 2, 2), UiRect());
		snapshot = Capture(context.get());
		CheckPixel(snapshot, 1, 1, 128, 128, 0, 0, "gdi+ hbitmap alpha preserved", 3);
		::DeleteObject(alphaBitmap);
	}
}

static void TestShadow(std::unique_ptr<IRenderContext>& context, const std::wstring& output)
{
	context->Clear();
	context->DrawBoxShadow(UiRect(32, 32, 96, 96), CSize(8, 8), CPoint(0, 0),
		6, 8, 0, 0x80000000, true);
	Snapshot snapshot = Capture(context.get());
	Check(CountNonTransparent(snapshot, UiRect(16, 16, 112, 112)) > 50, "shadow has ink");
	Check(CountNonTransparent(snapshot, UiRect(0, 0, 8, 8)) == 0, "shadow far corner clear");
	Check(CountNonTransparent(snapshot, UiRect(48, 48, 80, 80)) == 0, "shadow hollow center");
	SavePng(snapshot, output + L"\\shadow.png");
}

static void TestGdiInterop(std::unique_ptr<IRenderContext>& context)
{
	context->Clear();
	HDC dc = context->GetDC();
	RECT rect = { 0, 0, 32, 32 };
	HBRUSH brush = ::CreateSolidBrush(RGB(0, 255, 0));
	::FillRect(dc, &rect, brush);
	::DeleteObject(brush);
	context->DrawColor(UiRect(32, 0, 64, 32), 0xFFFF0000, 255);
	context->RestoreAlpha(UiRect(0, 0, 32, 32));

	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 10, 10, 255, 0, 255, 0, "gdi content preserved");
	CheckPixel(snapshot, 40, 10, 255, 255, 0, 0, "d3d content after gdi");

	// The mirror HDC must carry the same clip so RichEdit/CEF/loading GDI drawing
	// cannot escape the control clip.
	context->Clear();
	context->SetClip(UiRect(16, 16, 32, 32));
	dc = context->GetDC();
	rect = { 0, 0, 64, 64 };
	brush = ::CreateSolidBrush(RGB(0, 255, 0));
	::FillRect(dc, &rect, brush);
	::DeleteObject(brush);
	context->RestoreAlpha(UiRect(0, 0, 64, 64));
	context->ClearClip();

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 20, 20, 255, 0, 255, 0, "gdi clip inside");
	CheckPixel(snapshot, 8, 8, 255, 0, 0, 0, "gdi clip outside");
}

static void TestCloneAndDetach(std::unique_ptr<IRenderContext>& context)
{
	context->Clear();
	context->DrawColor(UiRect(0, 0, 32, 32), 0xFFFF0000, 255);
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 16, 16, 255, 255, 0, 0, "clone source");

	std::unique_ptr<IRenderContext> clone = context->Clone();
	Snapshot cloneSnapshot = Capture(clone.get());
	CheckPixel(cloneSnapshot, 16, 16, 255, 255, 0, 0, "clone content");

	std::unique_ptr<IRenderContext> detachedContext(new RenderContext_D3D11());
	detachedContext->Resize(16, 16, true);
	detachedContext->Clear();
	detachedContext->DrawColor(UiRect(0, 0, 16, 16), 0xFF00FF00, 255);
	HBITMAP bitmap = detachedContext->DetachBitmap();
	Check(bitmap != nullptr, "detach bitmap");
	if (bitmap)
		::DeleteObject(bitmap);
}

static void TestNestedClipAndState(std::unique_ptr<IRenderContext>& context)
{
	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->SetClip(UiRect(16, 16, 48, 48));
	context->SetRoundClip(UiRect(8, 8, 40, 40), 16, 16);
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->ClearClip();
	context->ClearClip();

	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 32, 32, 255, 0, 0, 255, "nested clip center");
	CheckPixel(snapshot, 17, 17, 255, 0, 0, 255, "nested clip round inside");
	CheckPixel(snapshot, 39, 39, 255, 255, 0, 0, "nested clip round corner");
	CheckPixel(snapshot, 12, 12, 255, 255, 0, 0, "nested clip rect outside");

	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->SetRoundClip(UiRect(16, 16, 48, 48), 16, 16);
	context->SetRoundClip(UiRect(16, 16, 48, 48), 16, 16);
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->ClearClip();
	context->ClearClip();

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 17, 17, 255, 255, 0, 0, "two round clips corner");
	CheckPixel(snapshot, 32, 32, 255, 0, 0, 255, "two round clips center");

	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->SetRoundClip(UiRect(16, 16, 48, 48), 16, 16);
	context->SetClip(UiRect(8, 8, 40, 40));
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->ClearClip();
	context->ClearClip();

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 17, 17, 255, 255, 0, 0, "round then rect corner");
	CheckPixel(snapshot, 32, 32, 255, 0, 0, 255, "round then rect center");

	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->SetClip(UiRect(16, 16, 48, 48));
	context->SetClip(UiRect(8, 8, 40, 40));
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->ClearClip();
	context->ClearClip();

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 20, 20, 255, 0, 0, 255, "two rect clips center");
	CheckPixel(snapshot, 44, 20, 255, 255, 0, 0, "two rect clips second bound");

	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->SetClip(UiRect(0, 0, 64, 64));
	context->SetRoundClip(UiRect(16, 16, 48, 48), 16, 16);
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->ClearClip();
	context->ClearClip();

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 17, 17, 255, 255, 0, 0, "full rect then round corner");
	CheckPixel(snapshot, 32, 32, 255, 0, 0, 255, "full rect then round center");

	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->Save();
	context->SetWindowOrg(CPoint(16, 16));
	context->DrawColor(UiRect(20, 20, 40, 40), 0xFF0000FF, 255);
	context->Restore();
	context->DrawColor(UiRect(0, 0, 8, 8), 0xFF00FF00, 255);
	Check(context->GetWindowOrg().x == 0 && context->GetWindowOrg().y == 0, "restore window org");

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 2, 2, 255, 0, 255, 0, "save restore green");
	CheckPixel(snapshot, 20, 20, 255, 0, 0, 255, "save restore blue");
	CheckPixel(snapshot, 50, 50, 255, 255, 0, 0, "save restore red");

	context->Clear();
	context->SetWindowOrg(CPoint(16, 16));
	context->SetClip(UiRect(16, 16, 48, 48));
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->SetWindowOrg(CPoint(0, 0));
	context->ClearClip();

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 0, 0, 255, 0, 0, 255, "window org clip origin");
	CheckPixel(snapshot, 30, 30, 255, 0, 0, 255, "window org clip inside");
	CheckPixel(snapshot, 40, 40, 0, 0, 0, 0, "window org clip outside");

	// A clip created before the window origin changes must stay fixed in device
	// space (Control::AlphaPaint and ScrollableBox rely on this).
	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->SetClip(UiRect(0, 0, 32, 32));
	context->SetWindowOrg(CPoint(16, 16));
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF0000FF, 255);
	context->SetWindowOrg(CPoint(0, 0));
	context->ClearClip();

	snapshot = Capture(context.get());
	CheckPixel(snapshot, 0, 0, 255, 0, 0, 255, "device clip after org origin");
	CheckPixel(snapshot, 30, 30, 255, 0, 0, 255, "device clip after org inside");
	CheckPixel(snapshot, 40, 40, 255, 255, 0, 0, "device clip after org outside");
}

static void TestBlitAndAlpha(std::unique_ptr<IRenderContext>& context, RenderFactory_D3D11& factory)
{
	std::unique_ptr<IRenderContext> source(factory.CreateRenderContext());
	source->Resize(32, 32, true);
	source->Clear();
	source->DrawColor(UiRect(0, 0, 32, 32), 0x80FF0000, 255);

	context->Clear();
	context->BitBlt(0, 0, 32, 32, source->GetDC(), 0, 0, SRCCOPY);
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 10, 10, 128, 128, 0, 0, "bitblt from render context", 3);

	context->Clear();
	context->AlphaBlend(0, 0, 32, 32, source->GetDC(), 0, 0, 32, 32, 128);
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 10, 10, 64, 64, 0, 0, "alpha blend from render context", 5);

	context->Clear();
	context->StretchBlt(0, 0, 64, 64, source->GetDC(), 0, 0, 32, 32, SRCCOPY);
	snapshot = Capture(context.get());
	// GDI StretchBlt copies the RGB channels but drops the alpha channel, exactly
	// like the legacy GDI+ backend does.
	CheckPixel(snapshot, 30, 30, 0, 128, 0, 0, "stretch blt from render context", 5);
}

static void TestTiling(std::unique_ptr<IRenderContext>& context)
{
	HBITMAP bitmap = CreateHalfSplitBitmap(4, 4);
	Check(bitmap != nullptr, "tiling bitmap");
	if (!bitmap)
		return;

	context->Clear();
	context->DrawImage(UiRect(0, 0, 64, 64), bitmap, true,
		UiRect(0, 0, 16, 16), UiRect(0, 0, 4, 4), UiRect(),
		false, 255, true, true);

	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 1, 1, 255, 255, 0, 0, "tile left red");
	CheckPixel(snapshot, 5, 1, 255, 255, 0, 0, "tile next left red");
	CheckPixel(snapshot, 3, 1, 255, 0, 0, 255, "tile right blue");
	CheckPixel(snapshot, 7, 1, 255, 0, 0, 255, "tile next right blue");
	::DeleteObject(bitmap);
}

static void TestMatrixArcsAndCurves(std::unique_ptr<IRenderContext>& context, RenderFactory_D3D11& factory,
	const std::wstring& output)
{
	std::unique_ptr<IBrush> brush(factory.CreateBrush(0xFF00FF00));
	std::unique_ptr<IMatrix> matrix(factory.CreateMatrix());
	std::unique_ptr<IPath> path(factory.CreatePath());
	path->AddRect(0, 0, 10, 10);
	matrix->Translate(20, 20);
	path->Transform(matrix.get());

	context->Clear();
	context->FillPath(path.get(), brush.get());
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 25, 25, 255, 0, 255, 0, "matrix translated path");
	CheckPixel(snapshot, 5, 5, 0, 0, 0, 0, "matrix original origin empty");

	std::unique_ptr<IPath> pie(factory.CreatePath());
	pie->AddPie(16, 16, 32, 32, 0, 90);
	context->Clear();
	context->FillPath(pie.get(), brush.get());
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 38, 38, 255, 0, 255, 0, "pie fill inside");
	CheckPixel(snapshot, 20, 20, 0, 0, 0, 0, "pie fill outside");
	SavePng(snapshot, output + L"\\pie.png");

	std::unique_ptr<IPath> curved(factory.CreatePath());
	CPoint points[] = { { 8, 48 }, { 24, 8 }, { 40, 48 }, { 56, 8 } };
	curved->AddCurve(points, 4);
	std::unique_ptr<IPen> pen(factory.CreatePen(0xFFFF0000, 2));
	context->Clear();
	context->DrawPath(curved.get(), pen.get());
	snapshot = Capture(context.get());
	Check(CountNonTransparent(snapshot, UiRect(0, 0, 64, 64)) > 20, "curve path ink");
	SavePng(snapshot, output + L"\\curve.png");

	std::unique_ptr<IPath> arcPath(factory.CreatePath());
	arcPath->AddLine(8, 48, 32, 48);
	arcPath->AddArc(8, 16, 32, 32, 180, 90);
	Check(static_cast<Path_D3D11*>(arcPath.get())->GetContours().size() == 1, "arc continues current figure");
	context->Clear();
	context->DrawPath(arcPath.get(), pen.get());
	snapshot = Capture(context.get());
	Check(CountNonTransparent(snapshot, UiRect(0, 0, 64, 64)) > 10, "arc path ink");
	SavePng(snapshot, output + L"\\arc.png");
}

static void TestPenStyles(std::unique_ptr<IRenderContext>& context, RenderFactory_D3D11& factory,
	const std::wstring& output)
{
	std::unique_ptr<IPen> pen(factory.CreatePen(0xFFFF00FF, 6));
	pen->SetStartCap(IPen::LineCapRound);
	pen->SetEndCap(IPen::LineCapRound);
	context->Clear();
	context->DrawLine(pen.get(), 16, 32, 48, 32);
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 16, 32, 255, 255, 0, 255, "round cap start", 20);
	CheckPixel(snapshot, 32, 32, 255, 255, 0, 255, "round cap center", 20);
	SavePng(snapshot, output + L"\\pen_round.png");

	pen->SetWidth(2);
	pen->SetStartCap(IPen::LineCapFlat);
	pen->SetEndCap(IPen::LineCapFlat);
	pen->SetDashStyle(IPen::DashStyleDash);
	context->Clear();
	context->DrawLine(pen.get(), 8, 32, 56, 32);
	snapshot = Capture(context.get());
	int colored = 0;
	int empty = 0;
	for (int x = 8; x < 56; ++x)
	{
		const BYTE* pixel = snapshot.bgra.data() + (32 * snapshot.width + x) * 4;
		if (pixel[3] > 8)
			++colored;
		else
			++empty;
	}
	Check(colored > 5 && empty > 5, "dash line has gaps");
	SavePng(snapshot, output + L"\\pen_dash.png");
}

static void TestClearAlpha(std::unique_ptr<IRenderContext>& context)
{
	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	context->ClearAlpha(UiRect(0, 0, 64, 64), 128);
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 10, 10, 128, 255, 0, 0, "clear alpha", 2);

	context->RestoreAlpha(UiRect(0, 0, 64, 64));
	snapshot = Capture(context.get());
	CheckPixel(snapshot, 10, 10, 255, 255, 0, 0, "restore alpha", 2);
}

static void TestTextOnDark(std::unique_ptr<IRenderContext>& context, const std::wstring& output)
{
	context->Clear();
	context->DrawColor(UiRect(0, 0, 256, 256), 0xFF202020, 255);
	context->DrawText(UiRect(8, 8, 240, 48), L"\u6D4B\u8BD5Ab12 Hello", 0xFFFFFFFF,
		L"test20", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	context->DrawText(UiRect(8, 64, 240, 100), L"\u7B2C\u4E8C\u884C Line2", 0xFFFFC000,
		L"test14", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	context->DrawText(UiRect(8, 110, 240, 140), L"12px \u6D4B\u8BD5Abc Hello", 0xFF80FF80,
		L"test12", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	Snapshot snapshot = Capture(context.get());
	Check(CountNonTransparent(snapshot, UiRect(8, 8, 240, 48)) > 100, "dark text ink");
	SavePng(snapshot, output + L"\\text_dark.png");

	RenderFactory_GdiPlus gdiFactory;
	std::unique_ptr<IRenderContext> gdi(gdiFactory.CreateRenderContext());
	gdi->Resize(256, 256, true);
	gdi->Clear();
	gdi->DrawColor(UiRect(0, 0, 256, 256), 0xFF202020, 255);
	gdi->DrawText(UiRect(8, 8, 240, 48), L"\u6D4B\u8BD5Ab12 Hello", 0xFFFFFFFF,
		L"test20", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	gdi->DrawText(UiRect(8, 64, 240, 100), L"\u7B2C\u4E8C\u884C Line2", 0xFFFFC000,
		L"test14", DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	SavePng(Capture(gdi.get()), output + L"\\text_dark_gdi.png");

	UiRect d3dMeasure = context->MeasureText(L"\u6D4B\u8BD5Ab12 Hello", L"test20",
		DT_LEFT | DT_SINGLELINE, DUI_NOSET_VALUE);
	UiRect gdiMeasure = gdi->MeasureText(L"\u6D4B\u8BD5Ab12 Hello", L"test20",
		DT_LEFT | DT_SINGLELINE, DUI_NOSET_VALUE);
	std::printf("measure d3d=%dx%d gdi=%dx%d\n", d3dMeasure.GetWidth(), d3dMeasure.GetHeight(),
		gdiMeasure.GetWidth(), gdiMeasure.GetHeight());
	Check(std::abs(d3dMeasure.GetWidth() - gdiMeasure.GetWidth()) < 24, "text width near GDI+");
	Check(std::abs(d3dMeasure.GetHeight() - gdiMeasure.GetHeight()) < 16, "text height near GDI+");

	UiRect wrapped = context->MeasureText(
		L"\u6D4B\u8BD5\u6D4B\u8BD5\u6D4B\u8BD5\u6D4B\u8BD5Ab12", L"test14", DT_LEFT, 80);
	Check(wrapped.GetHeight() > 20, "wrapped measure height");
}


static void TestSurrogateText(std::unique_ptr<IRenderContext>& context, const std::wstring& output)
{
	GlobalManager::AddFont(L"emoji20", L"Segoe UI Emoji", 20, false, false, false, false, false);
	context->Clear();
	context->DrawText(UiRect(4, 4, 200, 48), L"\U0001F600 Emoji", 0xFFFFFFFF, L"emoji20",
		DT_LEFT | DT_VCENTER | DT_SINGLELINE);
	Snapshot snapshot = Capture(context.get());
	int ink = CountNonTransparent(snapshot, UiRect(0, 0, 200, 48));
	std::printf("emoji ink=%d\n", ink);
	Check(ink > 0, "surrogate pair text has ink");
	SavePng(snapshot, output + L"\\text_emoji.png");
}

static void TestMatrixParity(RenderFactory_D3D11& factory)
{
	std::unique_ptr<IMatrix> matrix(factory.CreateMatrix());
	matrix->Translate(10, 0);
	matrix->Scale(2, 3);
	matrix->Rotate(30.0f);

	Gdiplus::Matrix reference;
	reference.Translate(10, 0);
	reference.Scale(2, 3);
	reference.Rotate(30.0f);

	Gdiplus::PointF point(3.0f, 4.0f);
	reference.TransformPoints(&point, 1);

	float x = 3.0f;
	float y = 4.0f;
	static_cast<Matrix_D3D11*>(matrix.get())->TransformPoint(x, y);
	Check(std::fabs(x - point.X) < 0.01f, "matrix parity x");
	Check(std::fabs(y - point.Y) < 0.01f, "matrix parity y");

	std::unique_ptr<IMatrix> rotateAt(factory.CreateMatrix());
	rotateAt->RotateAt(45.0f, CPoint(5, 5));
	Gdiplus::Matrix rotateReference;
	rotateReference.RotateAt(45.0f, Gdiplus::PointF(5.0f, 5.0f));
	Gdiplus::PointF rotatePoint(8.0f, 2.0f);
	rotateReference.TransformPoints(&rotatePoint, 1);
	float rx = 8.0f;
	float ry = 2.0f;
	static_cast<Matrix_D3D11*>(rotateAt.get())->TransformPoint(rx, ry);
	Check(std::fabs(rx - rotatePoint.X) < 0.01f, "matrix rotateAt parity x");
	Check(std::fabs(ry - rotatePoint.Y) < 0.01f, "matrix rotateAt parity y");
	std::printf("rotateAt our=(%.3f,%.3f) gdi=(%.3f,%.3f)\n", rx, ry, rotatePoint.X, rotatePoint.Y);
}

static HBITMAP CreateTopDownRowsBitmap()
{
	BITMAPINFO info{};
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = 4;
	info.bmiHeader.biHeight = -4;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;

	void* bits = nullptr;
	HDC screen = ::GetDC(NULL);
	HBITMAP bitmap = ::CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	::ReleaseDC(NULL, screen);
	if (!bitmap || !bits)
		return nullptr;

	BYTE* pixels = static_cast<BYTE*>(bits);
	for (int y = 0; y < 4; ++y)
	{
		for (int x = 0; x < 4; ++x)
		{
			BYTE* pixel = pixels + (y * 4 + x) * 4;
			if (y < 2)
			{
				pixel[0] = 0; pixel[1] = 0; pixel[2] = 255; pixel[3] = 255;
			}
			else
			{
				pixel[0] = 255; pixel[1] = 0; pixel[2] = 0; pixel[3] = 255;
			}
		}
	}
	return bitmap;
}

static void TestPartialClear(std::unique_ptr<IRenderContext>& context, const std::wstring& output)
{
	Check(context->SupportsPartialClear(), "partial clear supported");
	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFFFF0000, 255);
	{
		Snapshot pre = Capture(context.get());
		CheckPixel(pre, 8, 8, 255, 255, 0, 0, "partial clear pre red");
	}
	context->Clear(UiRect(16, 16, 32, 32));
	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 8, 8, 255, 255, 0, 0, "partial clear keeps outside");
	CheckPixel(snapshot, 24, 24, 0, 0, 0, 0, "partial clear clears inside");
	SavePng(snapshot, output + L"\\partial_clear.png");
}

static void TestGdiPlusBackend(const std::wstring& output)
{
	RenderFactory_GdiPlus factory;
	std::unique_ptr<IRenderContext> context(factory.CreateRenderContext());
	context->Resize(64, 64, true);
	TestPartialClear(context, output);
	context->Clear();
	context->DrawColor(UiRect(0, 0, 64, 64), 0xFF00FF00, 255);
	context->DrawText(UiRect(2, 2, 60, 30), L"\u6D4B\u8BD5", 0xFF000000, L"test14",
		DT_LEFT | DT_TOP | DT_SINGLELINE);

	Snapshot snapshot = Capture(context.get());
	CheckPixel(snapshot, 50, 50, 255, 0, 255, 0, "gdiplus fallback fill");
	Check(CountNonTransparent(snapshot, UiRect(0, 0, 64, 64)) > 100, "gdiplus fallback text");
	SavePng(snapshot, output + L"\\gdiplus.png");
}

int main()
{
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
	setvbuf(stdout, nullptr, _IONBF, 0);

	Gdiplus::GdiplusStartupInput startupInput;
	ULONG_PTR token = 0;
	if (Gdiplus::GdiplusStartup(&token, &startupInput, nullptr) != Gdiplus::Ok)
	{
		std::printf("FAIL: GdiplusStartup\n");
		return 1;
	}

	HRESULT comResult = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	(void)comResult;

	GlobalManager::AddFont(L"test14", L"Microsoft YaHei UI", 14, false, false, false, false, true);
	GlobalManager::AddFont(L"test20", L"Microsoft YaHei UI", 20, false, false, false, false, false);
	GlobalManager::AddFont(L"test12", L"Microsoft YaHei UI", 12, false, false, false, false, false);

	std::wstring output = L"F:\\proj\\JK2\\Temp\\render_test\\out";
	::CreateDirectoryW(output.c_str(), nullptr);

	RenderFactory_D3D11 factory;
	std::unique_ptr<IRenderContext> context(factory.CreateRenderContext());
	if (!context || !context->Resize(256, 256, true))
	{
		std::printf("FAIL: create/resize D3D11 context\n");
		return 1;
	}

	std::printf("frame sizeof=%zu clipGeometry=%zu clipRadius=%zu\n",
		sizeof(D3D11FrameConstants), offsetof(D3D11FrameConstants, clipGeometry),
		offsetof(D3D11FrameConstants, clipRadius));
	context->SetRenderTransparent(true);

	Check(context->GetWidth() == 256 && context->GetHeight() == 256, "context size");
	Check(dynamic_cast<RenderContext_D3D11*>(context.get()) != nullptr, "context type");

	TestSolidAndAlpha(context, output);
	TestPartialClear(context, output);
	TestClip(context);
	TestWindowOrg(context);
	TestNestedClipAndState(context);
	TestLinesAndShapes(context, factory, output);
	TestPaths(context, factory);
	TestMatrixParity(factory);
	TestMatrixArcsAndCurves(context, factory, output);
	TestPenStyles(context, factory, output);
	TestText(context, output);
	TestTextOnDark(context, output);
	TestSurrogateText(context, output);
	TestImage(context, output);
	TestTiling(context);
	TestShadow(context, output);
	TestGdiInterop(context);
	TestBlitAndAlpha(context, factory);
	TestClearAlpha(context);
	TestCloneAndDetach(context);
	TestGdiPlusBackend(output);

	std::printf("checks=%d failures=%d\n", g_checks, g_failures);

	Gdiplus::GdiplusShutdown(token);
	::CoUninitialize();
	return g_failures == 0 ? 0 : 1;
}

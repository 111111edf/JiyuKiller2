#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <gdiplus.h>
#include <crtdbg.h>
#include <cstdio>
#include <chrono>
#include <thread>
#include <string>

#include "UIlib.h"

#pragma comment(lib, "gdiplus.lib")

using namespace ui;

class TestWindow : public WindowImplBase
{
public:
	std::wstring GetSkinFolder() override { return L"F:\\proj\\JK2\\Temp\\render_test\\skin\\"; }
	std::wstring GetSkinFile() override { return L"test.xml"; }
	std::wstring GetWindowClassName() const override { return L"D3D11WindowTest"; }
};

static void SaveWindow(HWND hwnd, const std::wstring& path)
{
	RECT rc{};
	::GetWindowRect(hwnd, &rc);
	int width = rc.right - rc.left;
	int height = rc.bottom - rc.top;
	if (width <= 0 || height <= 0)
		return;

	HDC screen = ::GetDC(NULL);
	HDC memory = ::CreateCompatibleDC(screen);
	HBITMAP bitmap = ::CreateCompatibleBitmap(screen, width, height);
	HGDIOBJ old = ::SelectObject(memory, bitmap);
	::BitBlt(memory, 0, 0, width, height, screen, rc.left, rc.top, SRCCOPY);
	::SelectObject(memory, old);
	::DeleteDC(memory);
	::ReleaseDC(NULL, screen);

	Gdiplus::Bitmap image(bitmap, nullptr);
	CLSID png{};
	UINT count = 0, size = 0;
	Gdiplus::GetImageEncodersSize(&count, &size);
	if (size > 0)
	{
		std::vector<BYTE> buffer(size);
		Gdiplus::ImageCodecInfo* codecs = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buffer.data());
		Gdiplus::GetImageEncoders(count, size, codecs);
		for (UINT i = 0; i < count; ++i)
		{
			if (wcscmp(codecs[i].MimeType, L"image/png") == 0)
			{
				png = codecs[i].Clsid;
				break;
			}
		}
	}
	image.Save(path.c_str(), &png, nullptr);
	::DeleteObject(bitmap);
}

static DWORD g_createException = 0;

static HWND CreateTestWindow(TestWindow* window)
{
	__try
	{
		return window->Create(NULL, L"D3D11 Window Test", WS_OVERLAPPEDWINDOW,
			0, true, UiRect(0, 0, 0, 0));
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		g_createException = GetExceptionCode();
		return nullptr;
	}
}

int main()
{
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);

	FILE* log = nullptr;
	fopen_s(&log, "F:\\proj\\JK2\\Temp\\render_test\\window_test.log", "w");
	auto trace = [log](const char* text) {
		if (log) { fprintf(log, "%s\n", text); fflush(log); }
		fprintf(stderr, "%s\n", text);
	};

	Gdiplus::GdiplusStartupInput input;
	ULONG_PTR token = 0;
	Gdiplus::GdiplusStartup(&token, &input, nullptr);

	GlobalManager::SetRenderBackend(RenderBackendType::D3D11);
	GlobalManager::Startup(L"F:\\proj\\JK2\\Main\\resources\\themes\\",
		CreateControlCallback(), false, L"default", L"..\\lang");
	int backend = static_cast<int>(GlobalManager::GetRenderBackend());
	{
		char buffer[64];
		sprintf_s(buffer, "backend=%d", backend);
		trace(buffer);
	}

	{
		TestWindow window;
		trace("before create");
		HWND hwnd = CreateTestWindow(&window);
		if (g_createException != 0)
		{
			char buffer[64];
			sprintf_s(buffer, "create exception=%08lX", g_createException);
			trace(buffer);
			return 2;
		}
		{
			char buffer[64];
			sprintf_s(buffer, "hwnd=%p", static_cast<void*>(hwnd));
			trace(buffer);
		}
		if (!hwnd)
			return 1;

		trace("before show");
		window.CenterWindow();
		window.ShowWindow(true, true);
		::SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		::SetForegroundWindow(hwnd);
		trace("after show");

		auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1200);
		MSG message{};
		while (std::chrono::steady_clock::now() < deadline)
		{
			while (::PeekMessage(&message, NULL, 0, 0, PM_REMOVE))
			{
				if (message.message == WM_QUIT)
					break;
				::TranslateMessage(&message);
				::DispatchMessage(&message);
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}

		::RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
		::Sleep(300);
		trace("before capture");
		SaveWindow(hwnd, L"F:\\proj\\JK2\\Temp\\render_test\\out\\window.png");
		trace("after capture");
	}

	GlobalManager::Shutdown();
	Gdiplus::GdiplusShutdown(token);
	if (log) fclose(log);
	return backend == static_cast<int>(RenderBackendType::D3D11) ? 0 : 1;
}

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <gdiplus.h>
#include <cstdio>

#include "UIlib.h"

#pragma comment(lib, "gdiplus.lib")

using namespace ui;

int main(int argc, char** argv)
{
	Gdiplus::GdiplusStartupInput input;
	ULONG_PTR token = 0;
	Gdiplus::GdiplusStartup(&token, &input, nullptr);

	const bool forceGdiPlus = argc > 1 && strcmp(argv[1], "gdi") == 0;
	GlobalManager::SetRenderBackend(forceGdiPlus ? RenderBackendType::GdiPlus : RenderBackendType::D3D11);
	std::printf("requested=%d\n", static_cast<int>(GlobalManager::GetRenderBackend()));

	GlobalManager::Startup(L"F:\\proj\\JK2\\Main\\resources\\themes\\",
		CreateControlCallback(), false, L"default", L"..\\lang");

	int active = static_cast<int>(GlobalManager::GetRenderBackend());
	std::printf("active=%d (0=Auto,1=D3D11,2=GdiPlus)\n", active);
	int expected = static_cast<int>(forceGdiPlus ? RenderBackendType::GdiPlus : RenderBackendType::D3D11);
	bool ok = active == expected;

	GlobalManager::Shutdown();
	Gdiplus::GdiplusShutdown(token);
	return ok ? 0 : 1;
}

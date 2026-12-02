#include "display_util.h"
namespace nbase {
namespace win32 {

bool BASE_EXPORT GetScreenSizeByDC(DWORD* w, DWORD* h) {
	HDC screen = GetDC(NULL);
	if (!screen) return false;
	if (w) *w = GetDeviceCaps(screen, DESKTOPHORZRES);
	if (h) *h = GetDeviceCaps(screen, DESKTOPVERTRES);
	ReleaseDC(NULL, screen);
	return (w ? *w > 0 : false) && (h ? *h > 0 : false);
}
bool BASE_EXPORT GetScreenSizeByEnum(DWORD* w, DWORD* h, DWORD screenindex) {
	PDISPLAY_DEVICEW pdisplay = new DISPLAY_DEVICEW{ 0 };
	PDEVMODEW pmode = new DEVMODEW{ 0 };
	if (!pdisplay || !pmode) return false;
	pdisplay->cb = sizeof(DISPLAY_DEVICEW);
	pmode->dmSize = sizeof(DEVMODEW);
	DWORD activeOpt = 0;
	for (DWORD Index = 0; ; ++Index) {
		if (!EnumDisplayDevicesW(NULL, Index, pdisplay, 0)) break;
		if (!(pdisplay->StateFlags & DISPLAY_DEVICE_ACTIVE)) continue;
		if (activeOpt ++ != screenindex) continue;
		if (!EnumDisplaySettingsW(pdisplay->DeviceName, ENUM_CURRENT_SETTINGS, pmode)) break;
		if (w) *w = pmode->dmPelsWidth;
		if (h) *h = pmode->dmPelsHeight;
		delete pdisplay; pdisplay = nullptr;
		delete pmode; pmode = nullptr;
		return (w ? *w > 0 : false) && (h ? *h > 0 : false);
	}
	delete pdisplay; pdisplay = nullptr;
	delete pmode; pmode = nullptr;
	return false;
}
bool BASE_EXPORT GetScreenSizeByEnum2(DWORD* w, DWORD* h, DWORD screenindex) {
	PDEVMODEW pprimaryMode = new DEVMODEW{ 0 };
	pprimaryMode->dmSize = sizeof(DEVMODEW);
	if (!EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, pprimaryMode)) {
		delete pprimaryMode;
		pprimaryMode = nullptr;
		return false;
	}
	if (w) *w = pprimaryMode->dmPelsWidth;
	if (h) *h = pprimaryMode->dmPelsHeight;
	delete pprimaryMode; pprimaryMode = nullptr;
	return (w ? *w > 0 : false) && (h ? *h > 0 : false);
}

}
}

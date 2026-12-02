#ifndef BASE_WIN32_DWM_UTIL_H_
#define BASE_WIN32_DWM_UTIL_H_

#include "base/base_config.h"

#if defined(OS_WIN)
#pragma comment(lib, "dwmapi.lib")
#include "base/base_export.h"
namespace nbase {
namespace win32 {
bool BASE_EXPORT DwmSetMargin(HWND hWnd, int Val);
bool BASE_EXPORT DwmSetMargin(HWND hWnd, int Val1, int Val2);
bool BASE_EXPORT DwmSetMargin(HWND hWnd, int Val1, int Val2, int Val3, int Val4);
bool BASE_EXPORT SetWindowDisplayAffinityEx(HWND hWnd, bool enable = true);
bool BASE_EXPORT IsAeroEnabled();
bool BASE_EXPORT SetAeroEnable(bool Val);
}
}
#endif // OS_WIN
#endif // BASE_WIN32_DWM_UTIL_H_
#ifndef BASE_WIN32_DISPLAY_UTIL_H_
#define BASE_WIN32_DISPLAY_UTIL_H_
#include "base/base_config.h"

#ifdef OS_WIN
#include "base/base_export.h"
namespace nbase {
namespace win32 {
bool BASE_EXPORT GetScreenSizeByDC(DWORD* w, DWORD* h);
bool BASE_EXPORT GetScreenSizeByEnum(DWORD* w, DWORD* h, DWORD screenindex = 0);
bool BASE_EXPORT GetScreenSizeByEnum2(DWORD* w, DWORD* h, DWORD screenindex = 0);
}
}
#endif // OS_WIN

#endif // BASE_WIN32_DISPLAY_UTIL_H_
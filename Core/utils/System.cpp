#include "Core/utils/System.h"
#include "Base/win32/winntEx.h"
#include "Base/win32/platform_string_util.h"
using namespace nbase;
BOOL CALLBACK EnumWindowsProcWrapper(HWND hWnd, LPARAM lParam) {
	auto* pFunc = (std::function<bool(HWND)>*)lParam;
	if (pFunc && *pFunc) return (*pFunc)(hWnd) ? TRUE : FALSE;
	return TRUE;
}
BOOL CustomEnumWindows(std::function<bool(HWND)> callback) {
	LPARAM lParam = reinterpret_cast<LPARAM>(&callback);
	return EnumWindows(EnumWindowsProcWrapper, lParam);
}
bool IsFullScreenWindow(HWND hWnd) {
	if (!IsWindowVisible(hWnd)) return false;
	RECT rect;
	if (!GetWindowRect(hWnd, &rect)) return false;
	return rect.left == 0 && rect.top == 0 &&
		rect.right == GetSystemMetrics(SM_CXSCREEN) &&
		rect.bottom == GetSystemMetrics(SM_CYSCREEN);
}

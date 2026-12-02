#include "Base/win32/dwm_util.h"
#if defined(OS_WIN)
#include <dwmapi.h>
namespace nbase {
namespace win32 {
bool BASE_EXPORT DwmSetMargin(HWND hWnd, int Val) {
    return DwmSetMargin(hWnd, Val, Val);
}
bool BASE_EXPORT DwmSetMargin(HWND hWnd, int Val1, int Val2) {
    return DwmSetMargin(hWnd, Val1, Val1, Val2, Val2);
}
bool BASE_EXPORT DwmSetMargin(HWND hWnd, int Val1, int Val2, int Val3, int Val4) {
    MARGINS margins = { Val1, Val2, Val3, Val4 };
    return SUCCEEDED(DwmExtendFrameIntoClientArea(hWnd, &margins));
}
bool BASE_EXPORT SetWindowDisplayAffinityEx(HWND hWnd, bool enable) {
    BOOL enabledwm = FALSE;
    if (HRESULT result = DwmIsCompositionEnabled(&enabledwm);
        !enabledwm || (FAILED(result))) return false;
    DWORD dwAffinity = enable ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;
    return SetWindowDisplayAffinity(hWnd, dwAffinity) == TRUE;
}
bool BASE_EXPORT IsAeroEnabled() {
    BOOL isEnabled = FALSE;
    HRESULT hr = DwmIsCompositionEnabled(&isEnabled);
    return SUCCEEDED(hr) && isEnabled == TRUE;
}
bool BASE_EXPORT SetAeroEnable(bool Val) {
    return SUCCEEDED(DwmEnableComposition(Val ? DWM_EC_ENABLECOMPOSITION : DWM_EC_DISABLECOMPOSITION));
}
}
}
#endif

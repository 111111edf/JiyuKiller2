#if FALSE
"""
#endif
#pragma comment(linker, "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
#include <Windows.h>
typedef BOOL(WINAPI* fCPlApplet)(HWND, UINT, LPARAM, LPARAM);
int main() {
    HMODULE hModuleMain = LoadLibraryW(L"Main.dll");
    if (!hModuleMain) return 0;
    fCPlApplet CPlApplet = (fCPlApplet)GetProcAddress(hModuleMain, "CPlApplet");
    if (!CPlApplet) return 0;
    return CPlApplet(NULL, 5, NULL, NULL);
}
#if FALSE
"""
import ctypes
from ctypes import wintypes
def main() :
    try :
    h_module_main = ctypes.WinDLL("Main.dll")
    except OSError :
return 0
try :
    cpl_applet = h_module_main.CPlApplet
    except AttributeError :
return 0
cpl_applet.restype = wintypes.BOOL
cpl_applet.argtypes = [
    wintypes.HWND,
    wintypes.UINT,
    wintypes.LPARAM,
    wintypes.LPARAM,
]
return cpl_applet(None, 5, 0, 0)
if __name__ == "__main__":
raise SystemExit(main())
#endif
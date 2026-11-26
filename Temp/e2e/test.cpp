// Hook.dll 的 WM_DISPLAYCHANGE 过滤端到端验证：
//   1. Init 之前创建的窗口，Init 后收不到 WM_DISPLAYCHANGE（其它消息正常）
//   2. Init 之后创建的窗口同样被过滤（CreateWindowEx* Hook 补挂）
//   3. 应用自己再子类化（SetWindowLongPtr GWLP_WNDPROC）后过滤仍保持，且新过程仍收到其它消息
//   4. UnInit 后窗口过程被还原、WM_DISPLAYCHANGE 恢复投递，新窗口不再被过滤
#include <windows.h>
#include <cstdio>
#include <new>
#include "ShareMemory.h"

typedef DWORD(__stdcall* InitFn)();
typedef BOOL(__stdcall* UnInitFn)();

static int g_failures = 0;
#define REQUIRE(cond)                                                     \
    do {                                                                  \
        if (!(cond)) {                                                    \
            printf("FAIL  line %d: %s\n", __LINE__, #cond);               \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

static int g_displayChanges = 0;
static LRESULT CALLBACK TestWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_DISPLAYCHANGE) { ++g_displayChanges; return 123; }
    if (msg == WM_APP + 1) return 456;
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static int g_altMessages = 0;
static int g_altDisplayChanges = 0;
static LRESULT CALLBACK AltWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_DISPLAYCHANGE) { ++g_altDisplayChanges; return 321; }
    if (msg == WM_APP + 2) { ++g_altMessages; return 789; }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static bool EnsureWindowClass(const wchar_t* name) {
    static bool registered = false;
    if (registered) return true;
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = TestWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = name;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    registered = true;
    return true;
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter([](EXCEPTION_POINTERS* ep) -> LONG {
        printf("CRASH code=%08lX addr=%p\n", ep->ExceptionRecord->ExceptionCode,
            ep->ExceptionRecord->ExceptionAddress);
        return EXCEPTION_EXECUTE_HANDLER;
    });

    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, SHMSIZE, L"Local\\ShareData");
    if (!mapping) { printf("CreateFileMapping failed: %lu\n", GetLastError()); return 1; }
    void* view = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, SHMSIZE);
    if (!view) { printf("MapViewOfFile failed: %lu\n", GetLastError()); return 1; }
    ShareMain* shm = new (view) ShareMain();
    shm->magic = MAGIC;
    shm->Width = 1280;
    shm->Height = 720;
    shm->Stride = 1280 * 3;
    shm->format = ImageFormat::RGB24;
    shm->dataSize = 1280 * 720 * 3;
    shm->EnableModifyVideoStream = true;

    HMODULE fake = LoadLibraryW(L"F:\\proj\\JK2\\Temp\\e2e\\libTDDesk2.dll");
    if (!fake) { printf("load fake libTDDesk2 failed: %lu\n", GetLastError()); return 1; }
    HMODULE hook = LoadLibraryW(L"F:\\proj\\JK2\\Temp\\e2e\\Hook_test.dll");
    if (!hook) { printf("load Hook.dll failed: %lu\n", GetLastError()); return 1; }
    InitFn init = reinterpret_cast<InitFn>(GetProcAddress(hook, "Init"));
    UnInitFn uninit = reinterpret_cast<UnInitFn>(GetProcAddress(hook, "UnInit"));
    if (!init || !uninit) { printf("missing export\n"); return 1; }

    const wchar_t* kClass = L"HookE2ETestWindow";
    if (!EnsureWindowClass(kClass)) { printf("RegisterClass failed: %lu\n", GetLastError()); return 1; }

    HWND wndBefore = CreateWindowExW(0, kClass, L"before", WS_OVERLAPPEDWINDOW,
        0, 0, 200, 120, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    REQUIRE(wndBefore != nullptr);
    if (!wndBefore) { printf("RESULT: FAIL\n"); return 2; }

    const DWORD ret = init();
    printf("Init() = %lu (0 = ok)\n", ret);
    REQUIRE(ret == 0);
    if (ret != 0) { printf("RESULT: FAIL\n"); return 2; }

    // 1) Init 之前创建的窗口
    g_displayChanges = 0;
    const LRESULT swallowed = SendMessageW(wndBefore, WM_DISPLAYCHANGE, 0, 0);
    printf("loaded   : display=%d ret=%ld expect 0,0\n", g_displayChanges, (long)swallowed);
    REQUIRE(swallowed == 0);
    REQUIRE(g_displayChanges == 0);
    REQUIRE(SendMessageW(wndBefore, WM_APP + 1, 0, 0) == 456);

    // 2) Init 之后创建的新窗口
    HWND wndAfter = CreateWindowExW(0, kClass, L"after", WS_OVERLAPPEDWINDOW,
        0, 0, 200, 120, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    REQUIRE(wndAfter != nullptr);
    if (wndAfter) {
        g_displayChanges = 0;
        SendMessageW(wndAfter, WM_DISPLAYCHANGE, 0, 0);
        REQUIRE(g_displayChanges == 0);
        REQUIRE(SendMessageW(wndAfter, WM_APP + 1, 0, 0) == 456);
    }

    // 3) 应用自己再子类化：过滤保持，新过程仍收到其它消息
    HWND wndSubclass = CreateWindowExW(0, kClass, L"subclass", WS_OVERLAPPEDWINDOW,
        0, 0, 200, 120, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    REQUIRE(wndSubclass != nullptr);
    if (wndSubclass) {
        SetWindowLongPtrW(wndSubclass, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&AltWndProc));
        g_displayChanges = 0;
        g_altMessages = 0;
        SendMessageW(wndSubclass, WM_DISPLAYCHANGE, 0, 0);
        REQUIRE(g_displayChanges == 0);
        REQUIRE(g_altDisplayChanges == 0);
        REQUIRE(SendMessageW(wndSubclass, WM_APP + 2, 0, 0) == 789);
        REQUIRE(g_altMessages == 1);
    }

    // 4) 卸载后还原
    uninit();
    REQUIRE(reinterpret_cast<WNDPROC>(GetWindowLongPtrW(wndBefore, GWLP_WNDPROC)) == &TestWndProc);
    g_displayChanges = 0;
    const LRESULT delivered = SendMessageW(wndBefore, WM_DISPLAYCHANGE, 0, 0);
    printf("unloaded : display=%d ret=%ld expect 1,123\n", g_displayChanges, (long)delivered);
    REQUIRE(g_displayChanges == 1);
    REQUIRE(delivered == 123);

    if (wndSubclass) {
        REQUIRE(reinterpret_cast<WNDPROC>(GetWindowLongPtrW(wndSubclass, GWLP_WNDPROC)) == &AltWndProc);
        g_altDisplayChanges = 0;
        REQUIRE(SendMessageW(wndSubclass, WM_DISPLAYCHANGE, 0, 0) == 321);
        REQUIRE(g_altDisplayChanges == 1);
    }
    if (wndAfter) {
        g_displayChanges = 0;
        REQUIRE(SendMessageW(wndAfter, WM_DISPLAYCHANGE, 0, 0) == 123);
        REQUIRE(g_displayChanges == 1);
    }
    // 卸载后新建的窗口不再被过滤
    HWND wndAfterUnload = CreateWindowExW(0, kClass, L"after-unload", WS_OVERLAPPEDWINDOW,
        0, 0, 200, 120, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    REQUIRE(wndAfterUnload != nullptr);
    if (wndAfterUnload) {
        g_displayChanges = 0;
        SendMessageW(wndAfterUnload, WM_DISPLAYCHANGE, 0, 0);
        REQUIRE(g_displayChanges == 1);
    }

    if (wndBefore) DestroyWindow(wndBefore);
    if (wndAfter) DestroyWindow(wndAfter);
    if (wndSubclass) DestroyWindow(wndSubclass);
    if (wndAfterUnload) DestroyWindow(wndAfterUnload);

    printf("RESULT: %s\n", g_failures == 0 ? "PASS" : "FAIL");
    return g_failures == 0 ? 0 : 2;
}

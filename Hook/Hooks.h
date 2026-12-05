#pragma once
#include <Windows.h>
#include <filesystem>
#include <string>
#include <MinHook.h>
#include <sstream>
#include "helper.h"
#include <mutex>
#include <tlhelp32.h>
#include <dwmapi.h>
#include "Base/win32/shared_memory.h"
#include "Public/ShareMemory.h"
#include "apidefines.h"
#pragma warning(disable : 4995)
#define STATUS_ACCESS_DENIED 0xC0000022 // 访问被拒绝，权限不足。
#define FAILED_TO_OPEN_SHAREDMEMORY 1001
#define FAILED_TO_HOOK 1002
#define IsIllegalWinMsg(msg, wp) (msg == WM_CLOSE || msg == WM_DESTROY || (msg == WM_SYSCOMMAND && wp == SC_CLOSE))
#define IsFullScreen(x, y, w, h) (x == 0 && y == 0 && w >= ScreenW && h >= ScreenH)
#define IS_LOADED (g.active() && pSharememoryData && pPixelData)
#define EXTERN_GUARD hookrt::Lifecycle::Guard g

using namespace nbase;
extern HMODULE StudentMain;			// 电子教室主程序
extern HMODULE libTDMaster;			// 用于锁定输入、模拟输入
extern HMODULE libTDDesk2;			// 屏幕广播、实时监控

BOOL IsChildFilled(HWND hParent, HWND hChild);
extern std::vector<LPCWSTR> FiltedProcess;
extern thread_local bool bitBltHookActive;

extern WORD       ScreenW, ScreenH;	// 屏幕宽高
extern DWORD      CurrentProcessID;	// 当前进程ID

extern HGDIOBJ    hOldGdiobject;
extern HBITMAP    VideoFramehBmp;	// 绑定用于替换的帧的数据的位图句柄
extern HDC        hVideoFrameDCMem;	// 用于替换的帧所在的设备场景

extern DWORD      Lasterror;
extern ShareMain* pSharememoryData;	// 共享内存中的配置
extern PBYTE      pPixelData;		// 用于替换的帧的数据
extern win32::SharedMemory							SharedMemory;	 // 共享内存
extern win32::SharedMemory::MappedViewOf<ShareMain>	SharedMemoryMap; // 共享内存页

extern bool       Loaded;			// 已载入
//  内存布局
//  格式：<对象名>[对象大小]
//  +------------------------------+---------------------------------------+
//  | ShareMain[sizeof(ShareMain)] | PixelData[SHMSIZE - sizeof(ShareMain) |
//  +------------------------------+---------------------------------------+

extern bool Load();
extern void UnLoad();

extern bool InitGlobalHooks();
extern void UnInitGlobalHooks();

extern bool LoadCalls();
extern void UnLoadCalls();

extern bool OpenSharememory();
extern void CloseSharememory();

extern bool InithBitmapVideoFrame();
extern void UnInithBitmapVideoFrame();

extern bool InitDC();
extern void UnInitDC();

extern void InitModuleAddress();

extern bool InitPattern();

extern bool GetVideoSize(int* w, int* h);
namespace Mythware_only {
extern UpdateRects* UpdateRect;
BOOL WINAPI Hook_TDMaster_LocalInputToRemoteHost();
BOOL WINAPI Hook_TDMaster_LockLocalInput();
BOOL WINAPI Hook_BeginSimulate();
BOOL __cdecl Hook_sub10020710(UpdateRects* update);
}
HWND WINAPI Hook_CreateWindowExW(DWORD dwExStyle, LPCWSTR lpClassName, LPCWSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
HWND WINAPI Hook_CreateWindowExA(DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle, int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam);
BOOL WINAPI Hook_BitBlt(HDC hdc, int x, int y, int cx, int cy, HDC hdcSrc, int x1, int y1, DWORD rop);
BOOL WINAPI Hook_SetWindowPos(HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags);
BOOL WINAPI Hook_SetWindowLongW(HWND hWnd, int nIndex, LONG_PTR dwNewLong);
BOOL WINAPI Hook_SetWindowLongA(HWND hWnd, int nIndex, LONG_PTR dwNewLong);
BOOL WINAPI Hook_MoveWindow(HWND hWnd, int X, int Y, int nWidth, int nHeight, BOOL bRepaint);
BOOL WINAPI Hook_SetCursorPos(int X, int Y);
void WINAPI Hook_mouse_event(DWORD dwFlags, DWORD dx, DWORD dy, DWORD dwData, ULONG_PTR dwExtraInfo);
UINT WINAPI Hook_SendInput(UINT cInputs, LPINPUT pInputs, int cbSize);
BOOL WINAPI Hook_CreateProcessW(LPCWSTR lpApplicationName, LPWSTR lpCommandLine, LPSECURITY_ATTRIBUTES lpProcessAttributes, LPSECURITY_ATTRIBUTES lpThreadAttributes, BOOL bInheritHandles, DWORD dwCreationFlags, LPVOID lpEnvironment, LPCWSTR lpCurrentDirectory, LPSTARTUPINFOW lpStartupInfo, LPPROCESS_INFORMATION lpProcessInformation);
HANDLE WINAPI Hook_CreateToolhelp32Snapshot(DWORD dwFlags, DWORD th32ProcessID);
BOOL WINAPI Hook_TerminateProcess(HANDLE hProcess, UINT uExitCode);
BOOL WINAPI Hook_ExitWindowsEx(UINT uFlags, DWORD dwReason);
HRESULT WINAPI Hook_DwmEnableComposition(UINT uCompositionAction);
LRESULT WINAPI Hook_SendMessageA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
LRESULT WINAPI Hook_SendMessageW(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
BOOL WINAPI Hook_PostMessageA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
BOOL WINAPI Hook_PostMessageW(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
BOOL WINAPI Hook_SetForegroundWindow(HWND hWnd);
HWND WINAPI Hook_SetFocus(HWND hWnd);
BOOL WINAPI Hook_BringWindowToTop(HWND hWnd);
HWND WINAPI Hook_WindowFromPoint(POINT Point);
HWND WINAPI Hook_WindowFromPhysicalPoint(POINT Point);
HWND WINAPI Hook_GetForegroundWindow();
HWND WINAPI Hook_GetCapture();
BOOL WINAPI Hook_EnumWindows(WNDENUMPROC lpEnumFunc, LPARAM lParam);
BOOL WINAPI Hook_EnumChildWindows(HWND hWndParent, WNDENUMPROC lpEnumFunc, LPARAM lParam);
HWND WINAPI Hook_GetWindow(HWND hWnd, UINT uCmd);
HWND WINAPI Hook_GetTopWindow(HWND hWnd);
NTSTATUS NTAPI Hook_NtQuerySystemInformation(SYSTEM_INFORMATION_CLASS SystemInformationClass, PVOID SystemInformation, ULONG SystemInformationLength, PULONG ReturnLength);
UINT WINAPI Hook_WinExec(LPCSTR lpCmdLine, UINT uCmdShow);
HDC WINAPI Hook_CreateDCW(LPCWSTR pwszDriver, LPCWSTR pwszDevice, LPCWSTR pszPort, const DEVMODEW* pdm);
HMODULE WINAPI Hook_LoadLibraryW(LPCWSTR lpLibFileName);
HMODULE WINAPI Hook_LoadLibraryExW(LPCWSTR lpLibFileName, HANDLE hFile, DWORD dwFlags);
BOOL WINAPI Hook_Process32FirstW(HANDLE hSnapshot, LPPROCESSENTRY32W lppe);
BOOL WINAPI Hook_Process32NextW(HANDLE hSnapshot, LPPROCESSENTRY32W lppe);
BOOL WINAPI Hook_Process32First(HANDLE hSnapshot, LPPROCESSENTRY32 lppe);
BOOL WINAPI Hook_Process32Next(HANDLE hSnapshot, LPPROCESSENTRY32 lppe);

HBITMAP LoadBitmapFromShareMem(HDC hdc);
/// <summary>
/// 添加被过滤进程名，需要保证 Val 有效，指针指向的文本必须以 \0 结尾
/// </summary>
/// <param name="Val">进程名文本指针</param>
/// <returns>新元素的索引（0 基）；Val 为空时返回 (DWORD)-1</returns>
DWORD PushFiltedProcessName(LPCWSTR Val);
/// <summary>
/// 取被过滤进程名
/// </summary>
/// <param name="index">元素索引</param>
/// <returns>进程名文本指针</returns>
LPCWSTR GetFiltedProcessName(DWORD index);
/// <summary>
/// 删除指定索引被过滤进程名，文本指针需要自行释放
/// </summary>
/// <param name="index">元素索引</param>
/// <returns>true：成功，false：失败</returns>
bool RemoveFiltedProcessName(DWORD index);
/// <summary>
/// 更改指定索引被过滤进程名指针，旧指针需要自行释放，指针指向的文本必须以 \0 结尾
/// </summary>
/// <param name="index">元素索引</param>
/// <param name="Val">进程名文本指针</param>
/// <returns>true：成功，false：失败</returns>
bool SetFiltedProcessName(DWORD index, LPCWSTR Val);
/// <summary>
/// 取被过滤进程名列表的项目总数
/// </summary>
/// <returns>被过滤进程名列表的项目总数</returns>
DWORD GetFiltedProcessCount();
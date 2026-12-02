#pragma once
#include "Windows.h"
#include <winternl.h>
#include <TlHelp32.h>
#ifdef Process32First
#undef Process32First
#endif // Process32First
#ifdef Process32Next
#undef Process32Next
#endif // Process32Next
#ifdef LPPROCESSENTRY32
#undef LPPROCESSENTRY32
#endif // LPPROCESSENTRY32
#ifdef PROCESSENTRY32
#undef PROCESSENTRY32
#endif // PROCESSENTRY32
typedef BOOL(WINAPI* BitBltFunc)(HDC, int, int, int, int, HDC, int, int, DWORD);
typedef BOOL(WINAPI* SetWindowPosFunc)(HWND, HWND, int, int, int, int, UINT);
typedef HWND(WINAPI* CreateWindowExWFunc)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
typedef HWND(WINAPI* CreateWindowExAFunc)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
typedef BOOL(WINAPI* SetWindowLongFunc)(HWND, int, LONG_PTR);
typedef BOOL(WINAPI* MoveWindowFunc)(HWND, int, int, int, int, BOOL);
typedef BOOL(WINAPI* SetWindowsHookExFunc)(int, HOOKPROC, HINSTANCE, DWORD);
typedef BOOL(WINAPI* SetCursorPosFunc)(int X, int Y);
typedef void(WINAPI* mouse_eventFunc)(DWORD dwFlags, DWORD dx, DWORD dy, DWORD dwData, ULONG_PTR dwExtraInfo);
typedef UINT(WINAPI* SendInputFunc)(UINT cInputs, LPINPUT pInputs, int cbSize);
typedef BOOL(WINAPI* CreateProcessWFunc)(LPCWSTR lpApplicationName, LPWSTR lpCommandLine, LPSECURITY_ATTRIBUTES lpProcessAttributes, LPSECURITY_ATTRIBUTES lpThreadAttributes, BOOL bInheritHandles, DWORD dwCreationFlags, LPVOID lpEnvironment, LPCWSTR lpCurrentDirectory, LPSTARTUPINFOW lpStartupInfo, LPPROCESS_INFORMATION lpProcessInformation);
typedef HANDLE(WINAPI* CreateToolhelp32SnapshotFunc)(DWORD dwFlags, DWORD th32ProcessID);
typedef BOOL(WINAPI* TerminateProcessFunc)(HANDLE hProcess, UINT uExitCode);
typedef BOOL(WINAPI* ExitWindowsExFunc)(UINT uFlags, DWORD dwReason);
typedef HRESULT(WINAPI* DwmEnableCompositionFunc)(UINT uCompositionAction);
typedef LRESULT(WINAPI* SendMessageAFunc)(HWND, UINT, WPARAM, LPARAM);
typedef LRESULT(WINAPI* SendMessageWFunc)(HWND, UINT, WPARAM, LPARAM);
typedef BOOL(WINAPI* PostMessageAFunc)(HWND, UINT, WPARAM, LPARAM);
typedef BOOL(WINAPI* PostMessageWFunc)(HWND, UINT, WPARAM, LPARAM);
typedef BOOL(WINAPI* SetForegroundWindowFunc)(HWND);
typedef HWND(WINAPI* SetFocusFunc)(HWND);
typedef BOOL(WINAPI* BringWindowToTopFunc)(HWND);
typedef HWND(WINAPI* WindowFromPointFunc)(POINT);
typedef HWND(WINAPI* WindowFromPhysicalPointFunc)(POINT);
typedef HWND(WINAPI* GetForegroundWindowFunc)();
typedef HWND(WINAPI* GetCaptureFunc)();
typedef BOOL(WINAPI* EnumWindowsFunc)(WNDENUMPROC, LPARAM);
typedef BOOL(WINAPI* EnumChildWindowsFunc)(HWND, WNDENUMPROC, LPARAM);
typedef HWND(WINAPI* GetWindowFunc)(HWND, UINT);
typedef HWND(WINAPI* GetTopWindowFunc)(HWND);
typedef NTSTATUS(WINAPI* NtQuerySystemInformationFunc)(SYSTEM_INFORMATION_CLASS, PVOID, ULONG, PULONG);
typedef UINT(WINAPI* WinExecFunc)(LPCSTR, UINT);
typedef HDC(WINAPI* CreateDCWFunc)(LPCWSTR, LPCWSTR, LPCWSTR, const DEVMODEW*);
typedef HMODULE(WINAPI* LoadLibraryWFunc)(LPCWSTR);
typedef HMODULE(WINAPI* LoadLibraryExWFunc)(LPCWSTR, HANDLE, DWORD);
typedef BOOL(WINAPI* Process32FirstWFunc)(HANDLE, LPPROCESSENTRY32W);
typedef BOOL(WINAPI* Process32NextWFunc)(HANDLE, LPPROCESSENTRY32W);
typedef BOOL(WINAPI* Process32FirstFunc)(HANDLE, LPPROCESSENTRY32);
typedef BOOL(WINAPI* Process32NextFunc)(HANDLE, LPPROCESSENTRY32);
extern BitBltFunc OriginalBitBlt;
extern SetWindowPosFunc OriginalSetWindowPos;
extern CreateWindowExWFunc OriginalCreateWindowExW;
extern CreateWindowExAFunc OriginalCreateWindowExA;
extern SetWindowLongFunc OriginalSetWindowLongW;
extern SetWindowLongFunc OriginalSetWindowLongA;
extern MoveWindowFunc OriginalMoveWindow;
extern SetCursorPosFunc OriginalSetCursorPos;
extern mouse_eventFunc Originalmouse_event;
extern SendInputFunc OriginalSendInput;
extern CreateProcessWFunc OriginalCreateProcessW;
extern CreateToolhelp32SnapshotFunc OriginalCreateToolhelp32Snapshot;
extern TerminateProcessFunc OriginalTerminateProcess;
extern ExitWindowsExFunc OriginalExitWindowsEx;
extern DwmEnableCompositionFunc OriginalDwmEnableComposition;
extern SendMessageAFunc OriginalSendMessageA;
extern SendMessageWFunc OriginalSendMessageW;
extern PostMessageAFunc OriginalPostMessageA;
extern PostMessageWFunc OriginalPostMessageW;
extern SetForegroundWindowFunc OriginalSetForegroundWindow;
extern SetFocusFunc OriginalSetFocus;
extern BringWindowToTopFunc OriginalBringWindowToTop;
extern WindowFromPointFunc OriginalWindowFromPoint;
extern WindowFromPhysicalPointFunc OriginalWindowFromPhysicalPoint;
extern GetForegroundWindowFunc OriginalGetForegroundWindow;
extern GetCaptureFunc OriginalGetCapture;
extern EnumWindowsFunc OriginalEnumWindows;
extern EnumChildWindowsFunc OriginalEnumChildWindows;
extern GetWindowFunc OriginalGetWindow;
extern GetTopWindowFunc OriginalGetTopWindow;
extern NtQuerySystemInformationFunc OriginalNtQuerySystemInformation;
extern WinExecFunc OriginalWinExec;
extern CreateDCWFunc OriginalCreateDCW;
extern LoadLibraryWFunc OriginalLoadLibraryW;
extern LoadLibraryExWFunc OriginalLoadLibraryExW;
extern Process32FirstWFunc OriginalProcess32FirstW;
extern Process32NextWFunc OriginalProcess32NextW;
extern Process32FirstFunc OriginalProcess32First;
extern Process32NextFunc OriginalProcess32Next;

// 仅极域
namespace Mythware_only {
struct UpdateRects { DWORD count; RECT rects[200]; };
// LocalInputToRemoteHost LockLocalInput BeginSimulate 参数、返回值均相同，共用同一个函数签名
typedef BOOL(WINAPI* LibTDMasterFunc)();
typedef BOOL(__cdecl* DispDXGIBitBltFunc)(RECT*, DWORD*);
typedef BOOL(__cdecl* sub10020710Func)(UpdateRects*);
extern LibTDMasterFunc OriginalTDMaster_LocalInputToRemoteHost;
extern LibTDMasterFunc OriginalTDMaster_LockLocalInput;
extern LibTDMasterFunc OriginalTDMaster_BeginSimulate;
extern sub10020710Func Originalsub10020710;

extern void* Pattern_wFulScrWindowed_Address;
extern void* Pattern_callsub10020710_1;
extern void* Pattern_callsub10020710_2;
}
#include "pch.h"
#include "Hooks.h"
#include "Base/util/string_util.h"
#include "Base/file/file_util.h"
#include "Base/win32/platform_string_util.h"
#include "libInjecter/RemoteMem/remotememoryIO.h"
#include "libInjecter/RemoteMem/IAT.h"
#include "libInjecter/RemoteMem/Pattern.h"
#include "libInjecter/RemoteMem/call.h"
#include "hook_guard.hpp"
#include "WindowFilter.h"
using namespace nbase;
using namespace RemoteMemory;

HMODULE StudentMain;
HMODULE libTDMaster;
HMODULE libTDDesk2;

thread_local bool bitBltHookActive = false;
WORD              ScreenW, ScreenH;
DWORD             CurrentProcessID;

HGDIOBJ           hOldGdiobject;
HBITMAP           VideoFramehBmp;
HDC               hVideoFrameDCMem;

DWORD             Lasterror        = 0;
ShareMain*        pSharememoryData = nullptr;
PBYTE             pPixelData       = nullptr;
win32::SharedMemory SharedMemory;
win32::SharedMemory::MappedViewOf<ShareMain> SharedMemoryMap;
bool       Loaded;

BOOL IsChildFilled(HWND hParent, HWND hChild) {
	// 获取父窗口客户区的屏幕坐标矩形
	RECT parentClient;
	GetClientRect(hParent, &parentClient);
	POINT ptTL = { parentClient.left, parentClient.top };
	POINT ptBR = { parentClient.right, parentClient.bottom };
	ClientToScreen(hParent, &ptTL);
	ClientToScreen(hParent, &ptBR);
	RECT parentScreen = { ptTL.x, ptTL.y, ptBR.x, ptBR.y };

	// 获取子窗口的屏幕坐标矩形
	RECT childRect;
	GetWindowRect(hChild, &childRect);

	// 允许 ±1 像素误差，避免因 DPI/边框取整导致的偏差
	return (abs(childRect.left - parentScreen.left) <= 72 &&
		abs(childRect.top - parentScreen.top) <= 72 &&
		abs(childRect.right - parentScreen.right) <= 72 &&
		abs(childRect.bottom - parentScreen.bottom) <= 72);
}

bool Load() {
	if (Loaded) return true;
	InitModuleAddress();
	if (!OpenSharememory()) return false;
	if (!InitPattern()) return false;
	if (!InitDC()) return false;
	if (!InithBitmapVideoFrame()) return false;
	if (!InitGlobalHooks()) return false;
	if (!WindowFilter::Install()) return false;
	if (!LoadCalls()) return false;
	pSharememoryData->pid = GetCurrentProcessId();
	hookrt::Lifecycle::markLoaded();
	Loaded = true;
	return true;
}
void UnLoad() {
	if (!Loaded) return;
	WindowFilter::Uninstall();
	Mythware_only::UpdateRect = nullptr;
	UnLoadCalls();
	UnInitGlobalHooks();
	UnInithBitmapVideoFrame();
	UnInitDC();
	CloseSharememory();
}

bool InitGlobalHooks() {
	if (MH_Initialize() != MH_OK) goto FAILED;

	if (MH_CreateHook(&BitBlt,					&Hook_BitBlt,					(void**)&OriginalBitBlt						) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SetWindowPos,			&Hook_SetWindowPos,				(void**)&OriginalSetWindowPos				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SetWindowLongW,			&Hook_SetWindowLongW,			(void**)&OriginalSetWindowLongW				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SetWindowLongA,			&Hook_SetWindowLongA,			(void**)&OriginalSetWindowLongA				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&MoveWindow,				&Hook_MoveWindow,				(void**)&OriginalMoveWindow					) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SetCursorPos,			&Hook_SetCursorPos,				(void**)&OriginalSetCursorPos				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&mouse_event,				&Hook_mouse_event,				(void**)&Originalmouse_event				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SendInput,				&Hook_SendInput,				(void**)&OriginalSendInput					) != MH_OK) goto FAILED;
	if (MH_CreateHook(&CreateProcessW,			&Hook_CreateProcessW,			(void**)&OriginalCreateProcessW				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&CreateToolhelp32Snapshot,&Hook_CreateToolhelp32Snapshot,	(void**)&OriginalCreateToolhelp32Snapshot	) != MH_OK) goto FAILED;
	if (MH_CreateHook(&TerminateProcess,		&Hook_TerminateProcess,			(void**)&OriginalTerminateProcess			) != MH_OK) goto FAILED;
	if (MH_CreateHook(&ExitWindowsEx,			&Hook_ExitWindowsEx,			(void**)&OriginalExitWindowsEx				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&DwmEnableComposition,	&Hook_DwmEnableComposition,		(void**)&OriginalDwmEnableComposition		) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SendMessageA,			&Hook_SendMessageA,				(void**)&OriginalSendMessageA				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SendMessageW,			&Hook_SendMessageW,				(void**)&OriginalSendMessageW				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&PostMessageA,			&Hook_PostMessageA,				(void**)&OriginalPostMessageA				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&PostMessageW,			&Hook_PostMessageW,				(void**)&OriginalPostMessageW				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SetFocus,				&Hook_SetFocus,					(void**)&OriginalSetFocus					) != MH_OK) goto FAILED;
	if (MH_CreateHook(&SetForegroundWindow,		&Hook_SetForegroundWindow,		(void**)&OriginalSetForegroundWindow		) != MH_OK) goto FAILED;
	if (MH_CreateHook(&BringWindowToTop,		&Hook_BringWindowToTop,			(void**)&OriginalBringWindowToTop			) != MH_OK) goto FAILED;
	if (MH_CreateHook(&WindowFromPoint,			&Hook_WindowFromPoint,			(void**)&OriginalWindowFromPoint			) != MH_OK) goto FAILED;
	if (MH_CreateHook(&WindowFromPhysicalPoint,	&Hook_WindowFromPhysicalPoint,	(void**)&OriginalWindowFromPhysicalPoint	) != MH_OK) goto FAILED;
	if (MH_CreateHook(&GetForegroundWindow,		&Hook_GetForegroundWindow,		(void**)&OriginalGetForegroundWindow		) != MH_OK) goto FAILED;
	if (MH_CreateHook(&GetCapture,				&Hook_GetCapture,				(void**)&OriginalGetCapture					) != MH_OK) goto FAILED;
	if (MH_CreateHook(&EnumWindows,				&Hook_EnumWindows,				(void**)&OriginalEnumWindows				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&EnumChildWindows,		&Hook_EnumChildWindows,			(void**)&OriginalEnumChildWindows			) != MH_OK) goto FAILED;
	if (MH_CreateHook(&GetWindow,				&Hook_GetWindow,				(void**)&OriginalGetWindow					) != MH_OK) goto FAILED;
	if (MH_CreateHook(&GetTopWindow,			&Hook_GetTopWindow,				(void**)&OriginalGetTopWindow				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&WinExec,					&Hook_WinExec,					(void**)&OriginalWinExec					) != MH_OK) goto FAILED;
	if (MH_CreateHook(&CreateDCW,				&Hook_CreateDCW,				(void**)&OriginalCreateDCW					) != MH_OK) goto FAILED;
	if (MH_CreateHook(&LoadLibraryExW,			&Hook_LoadLibraryExW,			(void**)&OriginalLoadLibraryExW				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&LoadLibraryW,			&Hook_LoadLibraryW,				(void**)&OriginalLoadLibraryW				) != MH_OK) goto FAILED;
	if (MH_CreateHook(&CreateWindowExW,           &Hook_CreateWindowExW,           (void**)&OriginalCreateWindowExW         ) != MH_OK) goto FAILED;
	if (MH_CreateHook(&CreateWindowExA,           &Hook_CreateWindowExA,           (void**)&OriginalCreateWindowExA         ) != MH_OK) goto FAILED;
	if (MH_CreateHookApi(L"ntdll.dll", "NtQuerySystemInformation", &Hook_NtQuerySystemInformation, (void**)&OriginalNtQuerySystemInformation) != MH_OK) goto FAILED;
	if (libTDMaster) {
		pSharememoryData->type = ControlerType::Mythware;
		void* TDMaster_LocalInputToRemoteHost = GetProcAddress(libTDMaster, "HookLocalInputToRemoteHost");
		void* TDMaster_LockLocalInput = GetProcAddress(libTDMaster, "LockLocalInput");
		void* TDMaster_BeginSimulate = GetProcAddress(libTDMaster, "BeginSimulate");
		if (MH_CreateHook(TDMaster_LocalInputToRemoteHost, &Mythware_only::Hook_TDMaster_LocalInputToRemoteHost, (void**)&Mythware_only::OriginalTDMaster_LocalInputToRemoteHost) != MH_OK) goto FAILED;
		if (MH_CreateHook(TDMaster_LockLocalInput        , &Mythware_only::Hook_TDMaster_LocalInputToRemoteHost, (void**)&Mythware_only::OriginalTDMaster_LockLocalInput        ) != MH_OK) goto FAILED;
		if (MH_CreateHook(TDMaster_BeginSimulate         , &Mythware_only::Hook_TDMaster_LocalInputToRemoteHost, (void**)&Mythware_only::OriginalTDMaster_BeginSimulate         ) != MH_OK) goto FAILED;
	}
	if (libTDDesk2) {
		pSharememoryData->type = ControlerType::Mythware;
	}
	if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) goto FAILED;
	Lasterror = 0;
	return true;
FAILED:
	assert(0);
	Lasterror = FAILED_TO_HOOK;
	return false;
}
void UnInitGlobalHooks() {
#ifdef _DEBUG
	MH_STATUS ret = MH_DisableHook(MH_ALL_HOOKS);
	assert(ret == MH_OK);
#else
	MH_DisableHook(MH_ALL_HOOKS);
#endif // _DEBUG
	MH_Uninitialize();
	OriginalBitBlt = nullptr;
	OriginalSetWindowPos = nullptr;
	OriginalSetWindowLongW = nullptr;
	OriginalSetWindowLongA = nullptr;
	OriginalMoveWindow = nullptr;
	OriginalSetCursorPos = nullptr;
	Originalmouse_event = nullptr;
	OriginalSendInput = nullptr;
	OriginalCreateProcessW = nullptr;
	OriginalCreateToolhelp32Snapshot = nullptr;
	OriginalTerminateProcess = nullptr;
	OriginalExitWindowsEx = nullptr;
	OriginalDwmEnableComposition = nullptr;
	OriginalSendMessageA = nullptr;
	OriginalSendMessageW = nullptr;
	OriginalPostMessageA = nullptr;
	OriginalPostMessageW = nullptr;
	OriginalSetForegroundWindow = nullptr;
	OriginalSetFocus = nullptr;
	OriginalBringWindowToTop = nullptr;
	OriginalWindowFromPoint = nullptr;
	OriginalWindowFromPhysicalPoint = nullptr;
	OriginalGetForegroundWindow = nullptr;
	OriginalGetCapture = nullptr;
	OriginalEnumWindows = nullptr;
	OriginalEnumChildWindows = nullptr;
	OriginalGetWindow = nullptr;
	OriginalGetTopWindow = nullptr;
	OriginalNtQuerySystemInformation = nullptr;
	OriginalWinExec = nullptr;
	OriginalCreateDCW = nullptr;
	OriginalLoadLibraryW = nullptr;
	OriginalLoadLibraryExW = nullptr;
	OriginalCreateWindowExW = nullptr;
	OriginalCreateWindowExA = nullptr;
	OriginalNtQuerySystemInformation = nullptr;
	Mythware_only::OriginalTDMaster_LocalInputToRemoteHost = nullptr;
	Mythware_only::OriginalTDMaster_LockLocalInput = nullptr;
	Mythware_only::OriginalTDMaster_BeginSimulate = nullptr;
	Mythware_only::Originalsub10020710 = nullptr;
	hookrt::Lifecycle::disableAndDrain();
}

bool LoadCalls() {
	using namespace Mythware_only;
	Originalsub10020710 = (sub10020710Func)GetCallTarget(Pattern_callsub10020710_1);

	SetCallTarget(Pattern_callsub10020710_1, Hook_sub10020710);
	SetCallTarget(Pattern_callsub10020710_2, Hook_sub10020710);
	return true;
}
void UnLoadCalls() {
	using namespace Mythware_only;
	if (!Originalsub10020710) {
		assert(0);
		return;
	}
	SetCallTarget(Pattern_callsub10020710_1, Originalsub10020710);
	SetCallTarget(Pattern_callsub10020710_2, Originalsub10020710);
}

bool OpenSharememory() {
	if (!SharedMemory)
		if (!SharedMemory.Open(SHMNAME))
			return false;
	if (!SharedMemoryMap) {
		if (!SharedMemoryMap.OpenView(&SharedMemory, true)) {
			CloseSharememory();
			return false;
		}
	}
	pSharememoryData = SharedMemoryMap.get();
	if (pSharememoryData->magic != MAGIC) {
		CloseSharememory();
		return false;
	}
	return true;
}
void CloseSharememory() {
	SharedMemoryMap.CloseView();
	SharedMemory.Close();
	pSharememoryData = nullptr;
	pPixelData = nullptr;
}

bool InitDC() {
	UnInitDC();
	hVideoFrameDCMem = CreateCompatibleDC(NULL);
	return hVideoFrameDCMem;
}
void UnInitDC() {
	if (hVideoFrameDCMem) {
		DeleteDC(hVideoFrameDCMem);
		hVideoFrameDCMem = NULL;
	}
}
std::wstring GetLastErrorString() {
	DWORD errorCode = GetLastError();
	if (errorCode == 0) return std::wstring();

	LPWSTR messageBuffer = nullptr;
	DWORD size = FormatMessageW(
		FORMAT_MESSAGE_ALLOCATE_BUFFER |
		FORMAT_MESSAGE_FROM_SYSTEM |
		FORMAT_MESSAGE_IGNORE_INSERTS,
		nullptr,
		errorCode,
		MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
		(LPWSTR)&messageBuffer,
		0,
		nullptr
	);
	std::wstring result;
	if (size > 0 && messageBuffer) {
		size_t len = size;
		while (len > 0 && (messageBuffer[len - 1] == L'\n' || messageBuffer[len - 1] == L'\r')) --len;
		result.assign(messageBuffer, len);
		LocalFree(messageBuffer);
	}
	else {
		wchar_t fallback[256];
		swprintf_s(fallback, L"未知错误。(%lu)", errorCode);
		result = fallback;
	}
	return result;
}

bool InithBitmapVideoFrame() {
	if (!hVideoFrameDCMem) return false;
	UnInithBitmapVideoFrame();
	VideoFramehBmp = LoadBitmapFromShareMem(hVideoFrameDCMem);
	if (!VideoFramehBmp) return false;
	hOldGdiobject = SelectObject(hVideoFrameDCMem, VideoFramehBmp);
	return hOldGdiobject;
}
void UnInithBitmapVideoFrame() {
	if (!VideoFramehBmp) return;
	SelectObject(hVideoFrameDCMem, hOldGdiobject);
	DeleteObject(VideoFramehBmp);
	VideoFramehBmp = NULL;
}

void InitModuleAddress() {
	StudentMain = GetModuleHandleW(NULL);
	libTDMaster = GetModuleHandleW(L"libTDMaster.dll");
	libTDDesk2 = GetModuleHandleW(L"libTDDesk2.dll");
}

bool InitPattern() {
	using namespace Mythware_only;
	if (!StudentMain) return false;
	Pattern_wFulScrWindowed_Address = GetPatternAddr(StudentMain, 特征码_广播窗口化, 16);
	if (!libTDDesk2) return false;
	Pattern_callsub10020710_1 = GetPatternAddr(libTDDesk2, libTDDesk2_sub_100157C0_call1, 44);
	// 第二处 call 由 call2 特征码定位（call1 的 +50 落在下一条指令的 0xC4 上，SetCallTarget 会静默失败）
	Pattern_callsub10020710_2 = GetPatternAddr(libTDDesk2, libTDDesk2_sub_100157C0_call2, 50);
	return true;
}

HWND WINAPI Hook_CreateWindowExW(DWORD dwExStyle, LPCWSTR lpClassName, LPCWSTR lpWindowName, DWORD dwStyle,
	int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam) {
	if (!OriginalCreateWindowExW) return nullptr;
	EXTERN_GUARD;
	HWND hwnd = OriginalCreateWindowExW(dwExStyle, lpClassName, lpWindowName, dwStyle,
		X, Y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam);
	if (hwnd && IS_LOADED) WindowFilter::OnWindowCreated(hwnd);
	return hwnd;
}
HWND WINAPI Hook_CreateWindowExA(DWORD dwExStyle, LPCSTR lpClassName, LPCSTR lpWindowName, DWORD dwStyle,
	int X, int Y, int nWidth, int nHeight, HWND hWndParent, HMENU hMenu, HINSTANCE hInstance, LPVOID lpParam) {
	if (!OriginalCreateWindowExA) return nullptr;
	EXTERN_GUARD;
	HWND hwnd = OriginalCreateWindowExA(dwExStyle, lpClassName, lpWindowName, dwStyle,
		X, Y, nWidth, nHeight, hWndParent, hMenu, hInstance, lpParam);
	if (hwnd && IS_LOADED) WindowFilter::OnWindowCreated(hwnd);
	return hwnd;
}

BOOL WINAPI Hook_BitBlt(HDC hdc, int x, int y, int cx, int cy, HDC hdcSrc, int x1, int y1, DWORD rop) {

	if (!OriginalBitBlt) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED || bitBltHookActive || !pSharememoryData->EnableModifyVideoStream) return OriginalBitBlt(hdc, x, y, cx, cy, hdcSrc, x1, y1, rop);
	if (GetObjectType(hdcSrc) == OBJ_DC && GetObjectType(hdc) == OBJ_MEMDC)
		return OriginalBitBlt(hdc, 0, 0, pSharememoryData->Width, pSharememoryData->Height, hVideoFrameDCMem, 0, 0, rop);
	return OriginalBitBlt(hdc, x, y, cx, cy, hdcSrc, x1, y1, rop);
}
BOOL WINAPI Hook_SetWindowPos(HWND hWnd, HWND hWndInsertAfter, int X, int Y, int cx, int cy, UINT uFlags) {
	if (!OriginalSetWindowPos) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSetWindowPos(hWnd, hWndInsertAfter, X, Y, cx, cy, uFlags);
	if (pSharememoryData->AllowWindowed) {
		if (IsFullScreen(X, Y, cx, cy) && pSharememoryData->type != ControlerType::Mythware) {
			HWND hParent = GetParent(hWnd);
			if (hParent) {
				if (IsChildFilled(hParent, hWnd)) {
					RECT rc;
					GetClientRect(hParent, &rc);
					OriginalSetWindowPos(hWnd, NULL, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
						SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
				}
			}
		}
	}
	if (pSharememoryData->DisableControlerWindowTopmost) {
		if (X + Y + cx + cy <= 512) return TRUE;
		OriginalSetWindowPos(hWnd, NULL, X, Y, cx, cy, SWP_NOOWNERZORDER | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}
	return OriginalSetWindowPos(hWnd, hWndInsertAfter, X, Y, cx, cy, uFlags);
}
BOOL WINAPI Hook_SetWindowLongW(HWND hWnd, int nIndex, LONG_PTR dwNewLong) {
	if (!OriginalSetWindowLongW) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSetWindowLongW(hWnd, nIndex, dwNewLong);
	if (nIndex == GWLP_WNDPROC && WindowFilter::OnSetWindowProc(hWnd, dwNewLong)) return TRUE;
	LONG_PTR dwLong = dwNewLong;
	if (!GetParent(hWnd) && nIndex == GWL_EXSTYLE && pSharememoryData->DisableControlerWindowTopmost)
		dwLong &= ~WS_EX_TOPMOST;
	return OriginalSetWindowLongW(hWnd, nIndex, dwLong);
}
BOOL WINAPI Hook_SetWindowLongA(HWND hWnd, int nIndex, LONG_PTR dwNewLong) {
	if (!OriginalSetWindowLongA) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSetWindowLongA(hWnd, nIndex, dwNewLong);
	if (nIndex == GWLP_WNDPROC && WindowFilter::OnSetWindowProc(hWnd, dwNewLong)) return TRUE;
	LONG_PTR dwLong = dwNewLong;
	if (!GetParent(hWnd) && nIndex == GWL_EXSTYLE && pSharememoryData->DisableControlerWindowTopmost)
		dwLong &= ~WS_EX_TOPMOST;
	return OriginalSetWindowLongA(hWnd, nIndex, dwLong);
}
BOOL WINAPI Hook_MoveWindow(HWND hWnd, int X, int Y, int nWidth, int nHeight, BOOL bRepaint) {
	if (!OriginalMoveWindow) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalMoveWindow(hWnd, X, Y, nWidth, nHeight, bRepaint);
	if (IsFullScreen(X, Y, nWidth, nHeight) && pSharememoryData->AllowWindowed)
		return OriginalMoveWindow(hWnd, X, Y, 1280, 720, bRepaint);
	return OriginalMoveWindow(hWnd, X, Y, nWidth, nHeight, bRepaint);
}
BOOL WINAPI Hook_SetCursorPos(int X, int Y) {
	if (!OriginalSetCursorPos) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSetCursorPos(X, Y);
	if (pSharememoryData->DisableRemoteControl) return TRUE;
	return OriginalSetCursorPos(X, Y);
}
VOID WINAPI Hook_mouse_event(DWORD dwFlags, DWORD dx, DWORD dy, DWORD dwData, ULONG_PTR dwExtraInfo) {
	if (!Originalmouse_event) return;
	EXTERN_GUARD;
	if (!IS_LOADED) return Originalmouse_event(dwFlags, dx, dy, dwData, dwExtraInfo);
	if (pSharememoryData->DisableRemoteControl) return;
	Originalmouse_event(dwFlags, dx, dy, dwData, dwExtraInfo);
	return;
}
UINT WINAPI Hook_SendInput(UINT cInputs, LPINPUT pInputs, int cbSize) {
	if (!OriginalSendInput) return 0;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSendInput(cInputs, pInputs, cbSize);
	if (pSharememoryData->DisableRemoteControl) return 0;
	return OriginalSendInput(cInputs, pInputs, cbSize);
}
BOOL WINAPI Hook_CreateProcessW(LPCWSTR lpApplicationName, LPWSTR lpCommandLine, LPSECURITY_ATTRIBUTES lpProcessAttributes, LPSECURITY_ATTRIBUTES lpThreadAttributes, BOOL bInheritHandles, DWORD dwCreationFlags, LPVOID lpEnvironment, LPCWSTR lpCurrentDirectory, LPSTARTUPINFOW lpStartupInfo, LPPROCESS_INFORMATION lpProcessInformation) {
	if (!OriginalCreateProcessW) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalCreateProcessW(lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes, bInheritHandles, dwCreationFlags, lpEnvironment, lpCurrentDirectory, lpStartupInfo, lpProcessInformation);
	if (pSharememoryData->DisableRemoteRun) return FALSE;
	if (pSharememoryData->DisableRemoteShutdown) {
		std::wstring CmdName = lpCommandLine;
		if (!ExtractMiddleText(CmdName, 0, L"\"", L"\"")) return FALSE;
		std::wstring FileName;
		FilePathApartFileName(CmdName, FileName);
		LowerString(FileName);
		if (FileName != L"shutdown.exe") goto _Label_Finally;
		if (MessageBoxW(NULL, L"控制端软件试图关机、重启，是否允许继续操作？", L"提示", MB_ICONWARNING | MB_DEFBUTTON2 | MB_OKCANCEL) == IDCANCEL)
			return FALSE;
	}
_Label_Finally:
	return OriginalCreateProcessW(lpApplicationName, lpCommandLine, lpProcessAttributes, lpThreadAttributes, bInheritHandles, dwCreationFlags, lpEnvironment, lpCurrentDirectory, lpStartupInfo, lpProcessInformation);
}
HANDLE WINAPI Hook_CreateToolhelp32Snapshot(DWORD dwFlags, DWORD th32ProcessID) {
	if (!OriginalCreateToolhelp32Snapshot) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalCreateToolhelp32Snapshot(dwFlags, th32ProcessID);
	if (pSharememoryData->DisableCheckProcesses) return NULL;
	return OriginalCreateToolhelp32Snapshot(dwFlags, th32ProcessID);
}
BOOL WINAPI Hook_TerminateProcess(HANDLE hProcess, UINT uExitCode) {
	if (!OriginalTerminateProcess) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalTerminateProcess(hProcess, uExitCode);
	if (pSharememoryData->DisableCloseProgram) return TRUE;
	return OriginalTerminateProcess(hProcess, uExitCode);
}
BOOL WINAPI Hook_ExitWindowsEx(UINT uFlags, DWORD dwReason) {
	if (!OriginalExitWindowsEx) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalExitWindowsEx(uFlags, dwReason);
	if (pSharememoryData->DisableRemoteShutdown) {
		std::wstring TypeName;
		switch (uFlags) {
			case EWX_POWEROFF: {
				TypeName = L"关机";
				break;
			}
			case EWX_REBOOT: {
				TypeName = L"重启";
				break;
			}
			case EWX_LOGOFF:  {
				TypeName = L"注销";
				break;
			}
		}
		if (MessageBoxW(NULL, std::wstring(L"控制端软件试图" + TypeName + L"，是否允许继续操作？").c_str(), L"提示", MB_ICONWARNING | MB_DEFBUTTON2 | MB_OKCANCEL) == IDCANCEL)
			return FALSE;
	}
	return OriginalExitWindowsEx(uFlags, dwReason);
}
HRESULT WINAPI Hook_DwmEnableComposition(UINT uCompositionAction) {
	if (!OriginalDwmEnableComposition) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalDwmEnableComposition(uCompositionAction);
	return 0;
}
LRESULT WINAPI Hook_SendMessageA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) {
	if (!OriginalSendMessageA) return 0;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSendMessageA(hWnd, Msg, wParam, lParam);
	if (pSharememoryData->DisableCloseProgram) {
		DWORD pid = 0;
		GetWindowThreadProcessId(hWnd, &pid);
		if (pid != CurrentProcessID && IsIllegalWinMsg(Msg, wParam)) return FALSE;
	}
	return OriginalSendMessageA(hWnd, Msg, wParam, lParam);
}
LRESULT WINAPI Hook_SendMessageW(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) {
	if (!OriginalSendMessageW) return 0;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSendMessageW(hWnd, Msg, wParam, lParam);
	if (pSharememoryData->DisableCloseProgram) {
		DWORD pid = 0;
		GetWindowThreadProcessId(hWnd, &pid);
		if (pid != CurrentProcessID && IsIllegalWinMsg(Msg, wParam)) return FALSE;
	}
	return OriginalSendMessageW(hWnd, Msg, wParam, lParam);
}
BOOL WINAPI Hook_PostMessageA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) {
	if (!OriginalPostMessageA) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalPostMessageA(hWnd, Msg, wParam, lParam);
	if (pSharememoryData->DisableCloseProgram) {
		DWORD pid = 0;
		GetWindowThreadProcessId(hWnd, &pid);
		if (pid != CurrentProcessID && IsIllegalWinMsg(Msg, wParam)) return FALSE;
	}
	return OriginalPostMessageA(hWnd, Msg, wParam, lParam);
}
BOOL WINAPI Hook_PostMessageW(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam) {
	if (!OriginalPostMessageW) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalPostMessageW(hWnd, Msg, wParam, lParam);
	if (pSharememoryData->DisableCloseProgram) {
		DWORD pid = 0;
		GetWindowThreadProcessId(hWnd, &pid);
		if (pid != CurrentProcessID && IsIllegalWinMsg(Msg, wParam)) return FALSE;
	}
	return OriginalPostMessageW(hWnd, Msg, wParam, lParam);
}
BOOL WINAPI Hook_SetForegroundWindow(HWND hWnd) {
	if (!OriginalSetForegroundWindow) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSetForegroundWindow(hWnd);
	if (pSharememoryData->DisableControlerWindowTopmost) return TRUE;
	return OriginalSetForegroundWindow(hWnd);
}
HWND WINAPI Hook_SetFocus(HWND hWnd) {
	if (!OriginalSetFocus) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalSetFocus(hWnd);
	if (pSharememoryData->DisableControlerWindowTopmost)
		return hWnd;
	return OriginalSetFocus(hWnd);
}
BOOL WINAPI Hook_BringWindowToTop(HWND hWnd) {
	if (!OriginalBringWindowToTop) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalBringWindowToTop(hWnd);
	if (pSharememoryData->DisableControlerWindowTopmost)
		return TRUE;
	return OriginalBringWindowToTop(hWnd);
}
HWND WINAPI Hook_WindowFromPoint(POINT Point) {
	if (!OriginalWindowFromPoint) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalWindowFromPoint(Point);
	if (pSharememoryData->DisableCheckProcesses) return NULL;
	return OriginalWindowFromPoint(Point);
}
HWND WINAPI Hook_WindowFromPhysicalPoint(POINT Point) {
	if (!OriginalWindowFromPhysicalPoint) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalWindowFromPhysicalPoint(Point);
	if (pSharememoryData->DisableCheckProcesses) return NULL;
	return OriginalWindowFromPhysicalPoint(Point);
}
HWND WINAPI Hook_GetForegroundWindow() {
	if (!OriginalGetForegroundWindow) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalGetForegroundWindow();
	if (pSharememoryData->DisableCheckProcesses) return NULL;
	return OriginalGetForegroundWindow();
}
HWND WINAPI Hook_GetCapture() {
	if (!OriginalGetCapture) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalGetCapture();
	if (pSharememoryData->DisableCheckProcesses) return NULL;
	return OriginalGetCapture();
}
BOOL WINAPI Hook_EnumWindows(WNDENUMPROC lpEnumFunc, LPARAM lParam) {
	if (!OriginalEnumWindows) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalEnumWindows(lpEnumFunc, lParam);
	if (pSharememoryData->DisableCheckProcesses) return FALSE;
	return OriginalEnumWindows(lpEnumFunc, lParam);
}
BOOL WINAPI Hook_EnumChildWindows(HWND hWndParent, WNDENUMPROC lpEnumFunc, LPARAM lParam) {
	if (!OriginalEnumChildWindows) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalEnumChildWindows(hWndParent, lpEnumFunc, lParam);
	if (pSharememoryData->DisableCheckProcesses) return FALSE;
	return OriginalEnumChildWindows(hWndParent, lpEnumFunc, lParam);
}
HWND WINAPI Hook_GetWindow(HWND hWnd, UINT uCmd) {
	if (!OriginalGetWindow) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalGetWindow(hWnd, uCmd);
	if (pSharememoryData->DisableCheckProcesses) return NULL;
	return OriginalGetWindow(hWnd, uCmd);
}
HWND WINAPI Hook_GetTopWindow(HWND hWnd) {
	if (!OriginalGetTopWindow) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalGetTopWindow(hWnd);
	if (pSharememoryData->DisableCheckProcesses) return NULL;
	return OriginalGetTopWindow(hWnd);
}
NTSTATUS NTAPI Hook_NtQuerySystemInformation(SYSTEM_INFORMATION_CLASS SystemInformationClass, PVOID SystemInformation, ULONG SystemInformationLength, PULONG ReturnLength) {
	if (!OriginalNtQuerySystemInformation) return STATUS_ACCESS_DENIED;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalNtQuerySystemInformation(SystemInformationClass, SystemInformation, SystemInformationLength, ReturnLength);
	if (pSharememoryData->DisableCheckProcesses) 
		if (SystemInformationClass == SystemProcessInformation) return STATUS_ACCESS_DENIED;
	return OriginalNtQuerySystemInformation(SystemInformationClass, SystemInformation, SystemInformationLength, ReturnLength);
}
UINT WINAPI Hook_WinExec(LPCSTR lpCmdLine, UINT uCmdShow) {
	if (!OriginalWinExec) return 0;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalWinExec(lpCmdLine, uCmdShow);
	if (pSharememoryData->DisableRemoteRun) return 0;
	if (pSharememoryData->DisableRemoteShutdown) {
		std::wstring CmdName;
		win32::MBCSToUnicode(lpCmdLine, CmdName);
		if (!ExtractMiddleText(CmdName, 0, L"\"", L"\"")) return FALSE;
		std::wstring FileName;
		FilePathApartFileName(CmdName, FileName);
		LowerString(CmdName);
		if (CmdName != L"shutdown.exe") goto _Label_Finally;
		if (MessageBoxW(NULL, L"控制端软件试图关机、重启，是否允许继续操作？", L"提示", MB_ICONWARNING | MB_DEFBUTTON2 | MB_OKCANCEL) == IDCANCEL)
			return FALSE;
	}
_Label_Finally:
	return OriginalWinExec(lpCmdLine, uCmdShow);
}
HDC WINAPI Hook_CreateDCW(LPCWSTR pwszDriver, LPCWSTR pwszDevice, LPCWSTR pszPort, const DEVMODEW* pdm) {
	if (!OriginalCreateDCW) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalCreateDCW(pwszDriver, pwszDevice, pszPort, pdm);
	return OriginalCreateDCW(pwszDriver, pwszDevice, pszPort, pdm);
}
HMODULE WINAPI Hook_LoadLibraryW(LPCWSTR lpLibFileName) {
	if (!OriginalLoadLibraryW) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalLoadLibraryW(lpLibFileName);
	HMODULE hm = OriginalLoadLibraryW(lpLibFileName);
	if (hm) {

	}
	return hm;
}
HMODULE WINAPI Hook_LoadLibraryExW(LPCWSTR lpLibFileName, HANDLE hFile, DWORD dwFlags) {
	if (!OriginalLoadLibraryExW) return NULL;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalLoadLibraryExW(lpLibFileName, hFile, dwFlags);
	HMODULE hm = OriginalLoadLibraryExW(lpLibFileName, hFile, dwFlags);
	if (hm) {
		
	}
	return hm;
}
bool GetVideoSize(int* w, int* h) {
	if (!pSharememoryData || !pSharememoryData->EnableModifyVideoStream) return false;
	if (pSharememoryData->Width == 0 || pSharememoryData->Height == 0) return false;
	*w = pSharememoryData->Width;
	*h = pSharememoryData->Height;
	return true;
}
namespace Mythware_only {
UpdateRects* UpdateRect;

BOOL WINAPI Hook_TDMaster_LocalInputToRemoteHost() {
	if (!OriginalTDMaster_LocalInputToRemoteHost) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalTDMaster_LocalInputToRemoteHost();
	if (pSharememoryData->DisableBlockInput) return FALSE;
	return OriginalTDMaster_LocalInputToRemoteHost();
}
BOOL WINAPI Hook_TDMaster_LockLocalInput() {
	if (!OriginalTDMaster_LockLocalInput) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalTDMaster_LockLocalInput();
	if (pSharememoryData->DisableBlockInput) return FALSE;
	return OriginalTDMaster_LockLocalInput();
}
BOOL WINAPI Hook_BeginSimulate() {
	if (!OriginalTDMaster_BeginSimulate) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return OriginalTDMaster_BeginSimulate();
	if (pSharememoryData->DisableRemoteControl) return FALSE;
	return OriginalTDMaster_BeginSimulate();
}
BOOL __cdecl Hook_sub10020710(UpdateRects* update) {
	if (!Originalsub10020710) return FALSE;
	EXTERN_GUARD;
	if (!IS_LOADED) return Originalsub10020710(update);
	if (!update) return FALSE;
	UpdateRect = update;
	SetUpdateRectsToFull();
	return TRUE;
}
}
HBITMAP LoadBitmapFromShareMem(HDC hdc) {
	BITMAPINFO bmi = { 0 };
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = pSharememoryData->Width;
	bmi.bmiHeader.biHeight = -static_cast<long>(pSharememoryData->Height);
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 24;
	bmi.bmiHeader.biCompression = BI_RGB; // 无压缩
	bmi.bmiHeader.biSizeImage = 0; // 对于 BI_RGB 可以设为 0
	pPixelData = nullptr;
	return CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&pPixelData, SharedMemory.Get(), (sizeof(ShareMain) + 3) & ~3);
}

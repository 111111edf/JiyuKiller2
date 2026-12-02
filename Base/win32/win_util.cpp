/*
 *	Author		wrt(guangguang)
 *	Date		2011-06-14
 *	Copyright	Hangzhou, Netease Inc.
 *	Brief		Utilities for Windows applications
 */

#include "base/win32/win_util.h"
#if defined(OS_WIN)
#include <assert.h>
#include <stdlib.h>
#include "winntEx.h"
#include "platform_string_util.h"

namespace nbase
{
namespace win32
{

BASE_EXPORT HMODULE GetModuleHandleFromAddress(void* address)
{
	MEMORY_BASIC_INFORMATION mbi = {0};
	DWORD result = ::VirtualQuery(address, &mbi, sizeof(mbi));
	assert(result == sizeof(mbi));
	return static_cast<HMODULE>(mbi.AllocationBase);
}
BASE_EXPORT HMODULE GetCurrentModuleHandle()
{
	return GetModuleHandleFromAddress(GetCurrentModuleHandle);
}
BASE_EXPORT bool IsAddressInCurrentModule(void* address)
{
	return GetCurrentModuleHandle() == GetModuleHandleFromAddress(address);
}
BASE_EXPORT std::wstring GetHostName()
{
	std::wstring host_name;
	DWORD name_len = MAX_COMPUTERNAME_LENGTH + 1;
	host_name.resize(name_len);
	bool result = !!::GetComputerName(&host_name[0], &name_len);
	assert(result);
	host_name.resize(name_len);
	return host_name;
}
BASE_EXPORT bool IsModuleHandleValid(HMODULE module_handle)
{
	if (!module_handle)
		return true;
	return module_handle == GetModuleHandleFromAddress(module_handle);
}
BASE_EXPORT bool RunApp(const wchar_t *application, HANDLE *process)
{
	return RunAppWithRedirection(application, NULL, NULL, NULL, NULL, process);
}
BASE_EXPORT bool RunAppWithCommand(const wchar_t *application, const wchar_t *command, HANDLE *process)
{
	return RunAppWithRedirection(application, command, NULL, NULL, NULL, process);
}
BASE_EXPORT bool RunAppWithRedirection(
	const wchar_t *application,
	const wchar_t *command,
	HANDLE input,
	HANDLE output,
	HANDLE error,
	HANDLE *process
)
{
	PROCESS_INFORMATION pi;
	STARTUPINFOW si;

	memset(&si, 0, sizeof(si));

	if (!!input || !!output || !!error)
		si.dwFlags = STARTF_USESTDHANDLES;

	si.cb			= sizeof(si);
	si.hStdInput	= input ? input : ::GetStdHandle(STD_INPUT_HANDLE);
	si.hStdOutput	= output ? output : ::GetStdHandle(STD_OUTPUT_HANDLE);
	si.hStdError	= error ? error : ::GetStdHandle(STD_ERROR_HANDLE);

	wchar_t *command_dup = wcsdup(command);

	if (::CreateProcessW(application,
						 command_dup,
						 NULL,
						 NULL,
						 (si.dwFlags & STARTF_USESTDHANDLES) ? TRUE : FALSE,
						 CREATE_NO_WINDOW|CREATE_SUSPENDED,
						 NULL,
						 NULL,
						 &si,
						 &pi))
	{
		::CloseHandle(pi.hThread);
		if (process == NULL)
			::CloseHandle(pi.hProcess);
		else
			*process = pi.hProcess;
		free(command_dup);
		return true;
	}

	free(command_dup);
	return false;
}
BASE_EXPORT bool MinimizeProcessWorkingSize()
{
	OSVERSIONINFOW osvi;
	osvi.dwOSVersionInfoSize = sizeof(OSVERSIONINFO);

	::GetVersionExW(&osvi);
	if(osvi.dwPlatformId == VER_PLATFORM_WIN32_NT)
	{
		::SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
		return true;
	}

	return false;
}
BASE_EXPORT bool SingletonRun(const wchar_t *application)
{
	assert(application);
	if (application == NULL)
		return false;

	HANDLE hMutex = ::CreateMutexW(NULL, TRUE, application);

	if (hMutex == NULL)
		return false;

	if (::GetLastError() == ERROR_ALREADY_EXISTS)
	{
		::CloseHandle(hMutex);
		return false;
	}

	/* 从此这个互斥信号量就被不受控地打开了，直到进程退出 */
	return true;
}
BASE_EXPORT bool IsRunningOnVistaOrHigher()
{
	OSVERSIONINFO os_version = {0};
	os_version.dwOSVersionInfoSize = sizeof(os_version);
	GetVersionEx(&os_version);
	return os_version.dwMajorVersion >= 6;
}
BASE_EXPORT bool OpenResource(
	const wchar_t *resource,
	const wchar_t *type,
	void *&data,
	unsigned long &size,
	HMODULE module
)
{
	HRSRC resource_handle = ::FindResourceW(module,
											resource,
											type);
	if (resource_handle == NULL)
		return false;
	HGLOBAL data_handle = ::LoadResource(module, resource_handle);
	if (data_handle == NULL)
		return false;
	size = ::SizeofResource(module, resource_handle);
	if (size == 0)
		return false;
	data = ::LockResource(data_handle);
	if (data == NULL)
		return false;
	return true;
}
BASE_EXPORT DWORD GetWindowsVer() {
	RTL_OSVERSIONINFOW osvi = { sizeof(osvi) };
	if (!NT_SUCCESS(::RtlGetVersion(&osvi))) return NULL;
	return osvi.dwBuildNumber;
}
BASE_EXPORT wchar_t* C_GetLastErrorStringW() {
	DWORD errorCode = GetLastError();
	if (errorCode == 0) {
		return NULL;
	}

	LPWSTR messageBuffer = NULL;
	DWORD size = FormatMessageW(
		FORMAT_MESSAGE_ALLOCATE_BUFFER |
		FORMAT_MESSAGE_FROM_SYSTEM |
		FORMAT_MESSAGE_IGNORE_INSERTS,
		NULL,
		errorCode,
		MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
		(LPWSTR)&messageBuffer,
		0,
		NULL
	);

	wchar_t* result = NULL;

	if (size > 0 && messageBuffer) {
		// 去掉末尾的换行符（\r 和 \n）
		size_t len = size;
		while (len > 0 && (messageBuffer[len - 1] == L'\n' || messageBuffer[len - 1] == L'\r')) {
			len--;
		}

		result = (wchar_t*)malloc((len + 1) * sizeof(wchar_t));
		if (result) {
			// 使用实际分配的大小 (len + 1) 作为目标缓冲区大小
			wcsncpy_s(result, len + 1, messageBuffer, len);
			// wcsncpy_s 会自动添加终止符，下面这行可省略，但保留也无妨
			result[len] = L'\0';
		}

		LocalFree(messageBuffer);
	}
	else {
		wchar_t fallback[256];
		swprintf(fallback, 256, L"未知错误。(%lu)", errorCode);

		size_t len = wcslen(fallback);
		result = (wchar_t*)malloc((len + 1) * sizeof(wchar_t));
		if (result) {
			// 使用实际分配的大小 (len + 1)
			wcscpy_s(result, len + 1, fallback);
		}
	}

	return result;
}
BASE_EXPORT std::wstring GetLastErrorStringW() {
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
BASE_EXPORT std::string GetLastErrorString() {
	std::string result;
	win32::UnicodeToMBCS(GetLastErrorStringW(), result);
	return result;
}

} // namespace win32
} // namespace nbase

#endif // OS_WIN

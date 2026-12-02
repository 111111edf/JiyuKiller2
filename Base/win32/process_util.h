// utilities for process operation

#ifndef BASE_WIN32_PROCESS_UTIL_H_
#define BASE_WIN32_PROCESS_UTIL_H_
#include "base/base_config.h"
#if defined(OS_WIN)
#include "base/base_export.h"
#include <string>
#include <vector> // FindProcessIdByName
#include <winternl.h>
namespace nbase 
{
namespace win32 
{
enum class ProcessIdQueryFlags : DWORD {
    None = 0,
    IgnoreCase = 1 << 0,   // 忽略大小写
    FuzzyMatch = 1 << 1    // 模糊匹配
};
inline ProcessIdQueryFlags operator|(ProcessIdQueryFlags a, ProcessIdQueryFlags b) {
    return static_cast<ProcessIdQueryFlags>(
        static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}
inline ProcessIdQueryFlags operator&(ProcessIdQueryFlags a, ProcessIdQueryFlags b) {
    return static_cast<ProcessIdQueryFlags>(
        static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}
inline ProcessIdQueryFlags& operator|=(ProcessIdQueryFlags& a, ProcessIdQueryFlags b) {
    a = a | b;
    return a;
}
inline ProcessIdQueryFlags& operator&=(ProcessIdQueryFlags& a, ProcessIdQueryFlags b) {
    a = a & b;
    return a;
}
BASE_EXPORT bool NtPathToDosPath(std::wstring& ntPath);
BASE_EXPORT DWORD GetParentProcess(HANDLE hProcess);
BASE_EXPORT DWORD GetParentProcess(DWORD dwProcessID);
BASE_EXPORT std::wstring GetProcessPath(HANDLE hProcess);
BASE_EXPORT std::wstring GetProcessPath(DWORD dwProcessID);
BASE_EXPORT std::wstring GetProcessName(HANDLE hProcess);
BASE_EXPORT std::wstring GetProcessName(DWORD dwProcessID);
BASE_EXPORT std::wstring GetParentProcessName(HANDLE hProcess);
BASE_EXPORT std::wstring GetParentProcessName(DWORD dwProcessID);
BASE_EXPORT PWCHAR C_GetProcessPath(HANDLE hProcess);
BASE_EXPORT PWCHAR C_GetProcessPath(DWORD dwProcessID);
BASE_EXPORT PWCHAR C_GetProcessName(HANDLE hProcess);
BASE_EXPORT PWCHAR C_GetProcessName(DWORD dwProcessID);
BASE_EXPORT PWCHAR C_GetParentProcessName(HANDLE hProcess);
BASE_EXPORT PWCHAR C_GetParentProcessName(DWORD dwProcessID);
BASE_EXPORT bool TerminateProcessByProcessID(HANDLE hProcess);
BASE_EXPORT bool TerminateProcessByProcessID(DWORD pid);
BASE_EXPORT bool TerminateProcessByProcessID(const std::vector<DWORD> pids);
BASE_EXPORT bool NtTerminateProcessByProcessID(HANDLE hProcess);
BASE_EXPORT bool NtTerminateProcessByProcessID(DWORD pid);
BASE_EXPORT bool NtTerminateProcessByProcessID(const std::vector<DWORD> pids);
BASE_EXPORT bool IsProcessIDValid(DWORD pid);
BASE_EXPORT std::vector<DWORD> GetProcessIdByName(const std::wstring& processName, ProcessIdQueryFlags ProcessIdQueryFlags = ProcessIdQueryFlags::None);
BASE_EXPORT void GetProcessList(std::vector<PSYSTEM_PROCESS_INFORMATION>& ret);
BASE_EXPORT bool IsCriticalProcess(DWORD ProcessID, bool* Out);
BASE_EXPORT bool IsCriticalProcess(HANDLE hProcess, bool* Out);
BASE_EXPORT bool SetCriticalProcess(DWORD ProcessID, bool Val);
BASE_EXPORT bool SetCriticalProcess(HANDLE hProcess, bool Val);
}
}

#endif // OS_WIN
#endif // BASE_WIN32_PROCESS_UTIL_H_
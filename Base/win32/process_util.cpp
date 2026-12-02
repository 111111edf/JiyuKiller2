#include "base/win32/process_util.h"
#if defined(OS_WIN)
#include "base/file/file_util.h"
#include "base/util/string_util.h"
#include <psapi.h>
#include <TlHelp32.h> // CreateToolhelp32Snapshot
#include <algorithm>
#include "winntex.h"
#ifndef IS_HANDLE_VALID
#define IS_HANDLE_VALID(h) (h && h != INVALID_HANDLE_VALUE)
#endif // !IS_HANDLE_VALID
namespace nbase {
namespace win32 {
struct RHANDLE {
    HANDLE handle = INVALID_HANDLE_VALUE;
    ~RHANDLE() {
        reset();
    }
    RHANDLE(HANDLE h) { handle = h; };
    RHANDLE& operator=(RHANDLE&& other) noexcept {
        if (this != &other) {
            reset();
            handle = other.handle;
            other.handle = INVALID_HANDLE_VALUE;
        }
        return *this;
    }
    RHANDLE& operator=(HANDLE h) {
        if (handle != h) {
            reset();
            handle = h;
        }
        return *this;
    }
    void reset() {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
    }

    RHANDLE(const RHANDLE&) = delete;
    RHANDLE& operator=(const RHANDLE&) = delete;

    RHANDLE(RHANDLE&& other) noexcept : handle(other.handle) {
        other.handle = INVALID_HANDLE_VALUE;
    }
    operator HANDLE() const { return handle; }
    bool operator==(HANDLE h) const { return handle == h; }
    bool operator!=(HANDLE h) const { return handle != h; }
    bool operator==(const RHANDLE& o) const { return handle == o.handle; }
    bool operator!=(const RHANDLE& o) const { return handle != o.handle; }
};
BASE_EXPORT bool NtPathToDosPath(std::wstring& ntPath) {
    if (ntPath.size() < 2 || ntPath[0] != L'\\') return false;
    wchar_t target[MAX_PATH];
    wchar_t drive[3] = L"A:";
    for (wchar_t ch = L'A'; ch <= L'Z'; ++ch) {
        drive[0] = ch;
        if (QueryDosDeviceW(drive, target, MAX_PATH) == 0) continue; // 该盘符不存在
        const size_t len = wcslen(target);
        if (!(len > 0 && len < ntPath.size() && ntPath[len] == L'\\' && _wcsnicmp(ntPath.c_str(), target, len) == 0))
            continue;
        ntPath.replace(0, len, drive);
        return true;
    }
    return false;
}
BASE_EXPORT std::wstring GetProcessPath(HANDLE hProcess) {
    if (!IS_HANDLE_VALID(hProcess)) return std::wstring();
    std::wstring szProcessPath;
    szProcessPath.resize(MAX_PATH);
    // 返回值是写入的字符数（不含结尾 0）。不按它裁剪的话，调用方拿到的是
    // 一整个 MAX_PATH 长度的字符串（尾部全是 0），size()/== 比较都会出错。
    const DWORD length = ::GetProcessImageFileNameW(hProcess, &szProcessPath[0], MAX_PATH);
    if (length == 0) return std::wstring();
    szProcessPath.resize(length);
    NtPathToDosPath(szProcessPath);
    return szProcessPath;
}
BASE_EXPORT std::wstring GetProcessPath(DWORD dwProcessID) {
    if (!dwProcessID) return std::wstring();
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, dwProcessID);
    std::wstring ret = GetProcessPath(hProcess);
    if (hProcess) CloseHandle(hProcess);
    return ret;
}
BASE_EXPORT std::wstring GetProcessName(HANDLE hProcess) {
    if (!IS_HANDLE_VALID(hProcess)) return std::wstring();
    std::wstring szProcessPath = GetProcessPath(hProcess);
    std::wstring ret;
    if (FilePathApartFileName(szProcessPath, ret)) return ret;
    return std::wstring();
}
BASE_EXPORT std::wstring GetProcessName(DWORD dwProcessID) {
    std::wstring ret;
    if (FilePathApartFileName(GetProcessPath(dwProcessID), ret)) return ret;
    return std::wstring();
}
BASE_EXPORT DWORD GetParentProcess(HANDLE hProcess) {
    if (!IS_HANDLE_VALID(hProcess)) return 0;
    PROCESS_BASIC_INFORMATION pbi = { 0 };
    ULONG returnLength = 0;
    NTSTATUS status = NtQueryInformationProcess(hProcess, ProcessBasicInformation, &pbi, sizeof(pbi), &returnLength);
    if (!NT_SUCCESS(status)) return NULL;
    return (DWORD)pbi.Reserved3;
}
BASE_EXPORT DWORD GetParentProcess(DWORD dwProcessID) {
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, dwProcessID);
    DWORD ret = GetParentProcess(hProcess);
    if (hProcess) CloseHandle(hProcess);
    return ret;
}
BASE_EXPORT std::wstring GetParentProcessName(HANDLE hProcess) {
    return GetProcessName(GetParentProcess(hProcess));
}
BASE_EXPORT std::wstring GetParentProcessName(DWORD dwProcessID) {
    return GetProcessName(GetParentProcess(dwProcessID));
}
BASE_EXPORT PWCHAR C_GetProcessPath(HANDLE hProcess) {
    if (!IS_HANDLE_VALID(hProcess)) return nullptr;
    PWCHAR szProcessPath = (PWCHAR)malloc(MAX_PATH * sizeof(wchar_t));
    if (!szProcessPath) return nullptr;
    DWORD dwSize = MAX_PATH;
    if (!QueryFullProcessImageNameW(hProcess, 0, szProcessPath, &dwSize)) {
        free(szProcessPath);
        return nullptr;
    }
    return szProcessPath;
}
BASE_EXPORT PWCHAR C_GetProcessPath(DWORD dwProcessID) {
    if (!dwProcessID) return nullptr;
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, dwProcessID);
    if (!hProcess || hProcess == INVALID_HANDLE_VALUE) return nullptr;
    PWCHAR ret = C_GetProcessPath(hProcess);
    CloseHandle(hProcess);
    return ret;
}
BASE_EXPORT PWCHAR C_GetProcessName(HANDLE hProcess) {
    if (!IS_HANDLE_VALID(hProcess)) return nullptr;
    PWCHAR szProcessPath = C_GetProcessPath(hProcess);
    if (!szProcessPath) return nullptr;
    PWCHAR ret;
    if (FilePathApartFileName(szProcessPath, &ret)) return ret;
    return nullptr;
}
BASE_EXPORT PWCHAR C_GetProcessName(DWORD dwProcessID) {
    if (!dwProcessID) return nullptr;
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, dwProcessID);
    if (!hProcess) return nullptr;
    PWCHAR ret = C_GetProcessName(hProcess);
    CloseHandle(hProcess);
    return ret;
}
BASE_EXPORT PWCHAR C_GetParentProcessName(HANDLE hProcess) {
    if (!IS_HANDLE_VALID(hProcess)) return nullptr;
    return C_GetProcessName(GetParentProcess(hProcess));
}
BASE_EXPORT PWCHAR C_GetParentProcessName(DWORD dwProcessID) {
    return C_GetProcessName(GetParentProcess(dwProcessID));
}
BASE_EXPORT bool TerminateProcessByProcessID(HANDLE hProcess) {
    if (!hProcess || hProcess == INVALID_HANDLE_VALUE) return false;
    return ::TerminateProcess(hProcess, 0);
}
BASE_EXPORT bool TerminateProcessByProcessID(DWORD pid) {
    if (!pid) return false;
    HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hProcess || hProcess == INVALID_HANDLE_VALUE) return false;
    bool ret = TerminateProcessByProcessID(hProcess) == TRUE;
    CloseHandle(hProcess);
    return ret;
}
BASE_EXPORT bool TerminateProcessByProcessID(const std::vector<DWORD> pids) {
    bool ret = true;
    for (auto& pid : pids) if (!TerminateProcessByProcessID(pid)) ret = false;
    return ret;
}
BASE_EXPORT bool NtTerminateProcessByProcessID(HANDLE hProcess) {
    if (!IS_HANDLE_VALID(hProcess)) return false;
    return ::NtTerminateProcess(hProcess, 0);
}
BASE_EXPORT bool NtTerminateProcessByProcessID(DWORD pid) {
    if (!pid) return false;
    HANDLE hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hProcess || hProcess == INVALID_HANDLE_VALUE) return false;
    bool ret = NtTerminateProcessByProcessID(hProcess) == TRUE;
    CloseHandle(hProcess);
    return ret;
}
BASE_EXPORT bool NtTerminateProcessByProcessID(const std::vector<DWORD> pids) {
    bool ret = true;
    for (auto& pid : pids) if (!NtTerminateProcessByProcessID(pid)) ret = false;
    return ret;
}
BASE_EXPORT bool IsProcessIDValid(DWORD pid) {
    if (!pid) return FALSE;
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (hProcess) {
        CloseHandle(hProcess);
        return TRUE;
    }
    return FALSE;
}
BASE_EXPORT std::vector<DWORD> GetProcessIdByName(const std::wstring& processName, ProcessIdQueryFlags uFlags) {
    std::vector<DWORD> result;
    if (processName.empty()) return result;
    RHANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE) return result;
    PROCESSENTRY32W pe32 = { sizeof(PROCESSENTRY32W) };
    std::wstring inputprocessname = processName;
    if ((uFlags & ProcessIdQueryFlags::IgnoreCase) != ProcessIdQueryFlags::None) UpperString(inputprocessname);
    if (!Process32FirstW(hSnap, &pe32)) return result;
    do {
        pe32.dwSize = sizeof(PROCESSENTRY32W);
        if (pe32.th32ProcessID == 0 || pe32.th32ProcessID == 4) continue;
        std::wstring destprocessName = pe32.szExeFile;
        if ((uFlags & ProcessIdQueryFlags::IgnoreCase) != ProcessIdQueryFlags::None) UpperString(destprocessName);
        if (((uFlags & ProcessIdQueryFlags::FuzzyMatch) != ProcessIdQueryFlags::None) ?
            destprocessName.find(inputprocessname) != std::wstring::npos :
            destprocessName == inputprocessname) {
            try {
                result.push_back(pe32.th32ProcessID);
            }
            catch (const std::bad_alloc&) {
                goto __Finally;
            }
        }
    }
    while (Process32NextW(hSnap, &pe32));
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
__Finally:
    return result;
}
BASE_EXPORT void GetProcessList(std::vector<PSYSTEM_PROCESS_INFORMATION>& ret) {
    // 调用方把旧列表的所有权交回给我们，先释放，避免泄漏。
    for (auto* p : ret) ::free(p);
    ret.clear();

    // 第一次查询只为拿到所需缓冲区大小。
    ULONG bufferSize = 0;
    NTSTATUS status = NtQuerySystemInformation(SystemProcessInformation, nullptr, 0, &bufferSize);
    if (status != STATUS_INFO_LENGTH_MISMATCH || bufferSize == 0) return;

    // 两次查询之间可能有进程创建/退出，第二次仍返回 STATUS_INFO_LENGTH_MISMATCH。
    // 用新要求的大小重试几次，而不是直接交出空列表。
    PSYSTEM_PROCESS_INFORMATION pProcess = nullptr;
    ULONG usedSize = 0;
    for (int attempt = 0; attempt < 3; ++attempt) {
        pProcess = (PSYSTEM_PROCESS_INFORMATION)malloc(bufferSize);
        if (!pProcess) return;
        usedSize = 0;
        status = NtQuerySystemInformation(SystemProcessInformation, pProcess, bufferSize, &usedSize);
        if (NT_SUCCESS(status)) break;
        ::free(pProcess);
        pProcess = nullptr;
        if (status != STATUS_INFO_LENGTH_MISMATCH || usedSize <= bufferSize) return;
        bufferSize = usedSize;
    }
    if (!pProcess) return;

    const ULONG_PTR base = (ULONG_PTR)pProcess;
    // 成功时 ReturnLength 就是实际写入的字节数；超出或过小则退回整个分配大小。
    ULONG_PTR usedEnd = base + bufferSize;
    if (usedSize >= sizeof(SYSTEM_PROCESS_INFORMATION) && usedSize <= bufferSize) usedEnd = base + usedSize;

    std::vector<PSYSTEM_PROCESS_INFORMATION> list;
    for (ULONG_PTR p = base; p + sizeof(SYSTEM_PROCESS_INFORMATION) <= usedEnd;) {
        auto* entry = (PSYSTEM_PROCESS_INFORMATION)p;
        const ULONG_PTR remaining = usedEnd - p;
        // NextEntryOffset 即链表中下一项的起点；最后一项为 0，其数据延伸到缓冲区末尾。
        // 这样直接得到精确的条目长度，无需再用 sizeof(SYSTEM_PROCESS_INFORMATION)
        // 加线程数组去估算（估算值既小于真实值，也不等于 Threads[] 的真实偏移）。
        ULONG_PTR span = entry->NextEntryOffset ? entry->NextEntryOffset : remaining;
        if (span > remaining) span = remaining;

        // 内核线程(Idle/Registry 等)没有映像名，与旧实现一致，跳过。
        if (entry->ImageName.Buffer) {
            const ULONG_PTR nameOff = (ULONG_PTR)entry->ImageName.Buffer - p;
            const ULONG_PTR nameLen = entry->ImageName.Length & ~static_cast<ULONG_PTR>(1);

            // 多留一个 wchar_t 用于 NUL 结尾：ImageName 本身不带结尾 0，
            // 直接把 Buffer 当 C 字符串用的调用方会读越界。
            auto* pCopy = (PSYSTEM_PROCESS_INFORMATION)malloc(span + sizeof(wchar_t));
            if (!pCopy) break;
            memcpy(pCopy, entry, span);
            memset((PBYTE)pCopy + span, 0, sizeof(wchar_t));
            pCopy->NextEntryOffset = 0;

            // 名字必须完整落在条目跨度内，否则清空名字：
            // 既不能留下指向已释放缓冲区的悬空指针，也不能按截断的长度去读。
            if (nameOff <= span && nameLen <= span - nameOff && nameLen <= 0xFFFC) {
                pCopy->ImageName.Buffer = (PWSTR)((ULONG_PTR)pCopy + nameOff);
                pCopy->ImageName.Length = (USHORT)nameLen;
                pCopy->ImageName.MaximumLength = (USHORT)(nameLen + sizeof(wchar_t));
                pCopy->ImageName.Buffer[nameLen / sizeof(wchar_t)] = L'\0';
            }
            else {
                pCopy->ImageName.Buffer = nullptr;
                pCopy->ImageName.Length = 0;
                pCopy->ImageName.MaximumLength = 0;
            }
            try { list.push_back(pCopy); }
            catch (...) {
                ::free(pCopy);
                break;
            }
        }

        if (!entry->NextEntryOffset || span == remaining) break;
        p += span;
    }
    ::free(pProcess);
    ret.swap(list);
}
BASE_EXPORT bool IsCriticalProcess(DWORD ProcessID, bool* Out) {
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, ProcessID);
    if (!IS_HANDLE_VALID(hProcess)) return false;
    bool ret = IsCriticalProcess(hProcess, Out);
    CloseHandle(hProcess);
    return ret;
}
BASE_EXPORT bool IsCriticalProcess(HANDLE hProcess, bool* Out) {
    if (!IS_HANDLE_VALID(hProcess)) return false;
    BOOL result = FALSE;
    NTSTATUS ret = ZwQueryInformationProcess(hProcess, ProcessBreakOnTermination, &result, sizeof(&result), 0);
    if (Out) *Out = result == TRUE;
    return NT_SUCCESS(ret);
}
BASE_EXPORT bool SetCriticalProcess(DWORD ProcessID, bool Val) {
    HANDLE hProcess = OpenProcess(PROCESS_SET_INFORMATION, FALSE, ProcessID);
    if (!IS_HANDLE_VALID(hProcess)) return false;
    bool ret = SetCriticalProcess(hProcess, Val);
    CloseHandle(hProcess);
    return ret;
}
BASE_EXPORT bool SetCriticalProcess(HANDLE hProcess, bool Val) {
    if (!IS_HANDLE_VALID(hProcess)) return false;
    BOOL Val_ = Val ? TRUE : FALSE;
    NTSTATUS ret = NtSetInformationProcess(hProcess, ProcessBreakOnTermination, &Val_, sizeof(&Val_));
    return NT_SUCCESS(ret);
}

}
}
#endif
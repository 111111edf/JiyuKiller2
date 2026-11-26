#include "Core/main/ControleeCleanup.h"
#include "Base/win32/process_util.h"
#include "Base/win32/services_util.h"
#include "Core/utils/Tool.h"
#include <ShlObj.h>
#include <Shlwapi.h>
#include <TlHelp32.h>
using namespace nbase;

bool IsParentOfParentProgramFilesX86(const wchar_t* processPath) {
    if (!processPath || !*processPath) return false;

    // PathRemoveFileSpecW 会就地修改缓冲区，先复制一份
    if (wcslen(processPath) >= MAX_PATH) return false;
    wchar_t dirPath[MAX_PATH] = { 0 };
    wcscpy_s(dirPath, MAX_PATH, processPath);

    // 上跳两级：<exe 所在目录> -> <祖父目录>
    if (!PathRemoveFileSpecW(dirPath)) return false;
    if (!PathRemoveFileSpecW(dirPath)) return false;
    if (dirPath[0] == L'\0') return false;

    // 返回的缓冲区由调用方 free
    LPWSTR pfX86 = _GetKnownFolderPathAlloc(FOLDERID_ProgramFilesX86);
    if (!pfX86) return false;

    bool result = false;
    wchar_t normDir[MAX_PATH] = { 0 };
    wchar_t normPf[MAX_PATH] = { 0 };
    if (GetFullPathNameW(dirPath, MAX_PATH, normDir, NULL) &&
        GetFullPathNameW(pfX86, MAX_PATH, normPf, NULL))
        result = _wcsicmp(normDir, normPf) == 0;
    free(pfX86);
    return result;
}

bool KillSBZMjfglzs() {
    HANDLE Snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPALL, 0);
    if (Snapshot == INVALID_HANDLE_VALUE) return false;

    // 两类判定：
    //   1) 位于 Program Files (x86) 下、且“祖父目录名 4 字符 + 文件名 9 字符”的
    //      固定形态进程；
    //   2) 其他位置的进程按文件名关键字（jfglzs / przs）识别。
    PROCESSENTRY32W ProcInfo = { 0 };
    ProcInfo.dwSize = sizeof(PROCESSENTRY32W);
    const DWORD selfProcessId = GetCurrentProcessId();
    for (BOOL isExists = Process32FirstW(Snapshot, &ProcInfo);
         isExists;
         isExists = Process32NextW(Snapshot, &ProcInfo)) {
        // 返回的路径由 malloc 分配，需自行 free
        LPWSTR processPath = win32::C_GetProcessPath(ProcInfo.th32ProcessID);
        if (!processPath) continue;

        if (IsParentOfParentProgramFilesX86(processPath)) {
            if (wcslen(processPath) < MAX_PATH) {
                wchar_t dirPath[MAX_PATH] = { 0 };
                wcscpy_s(dirPath, MAX_PATH, processPath);
                if (PathRemoveFileSpecW(dirPath)) {
                    const LPCWSTR grandParentDirName = PathFindFileNameW(dirPath); // 祖父目录名
                    const LPCWSTR fileName = PathFindFileNameW(processPath);       // 可执行文件名
                    if (wcslen(grandParentDirName) == 4 && wcslen(fileName) == 9)
                        win32::TerminateProcessByProcessID(ProcInfo.th32ProcessID);
                }
            }
        }
        else {
            const LPCWSTR fileName = PathFindFileNameW(processPath);
            if ((wcsstr(fileName, L"jfglzs") != NULL || wcsstr(fileName, L"przs") != NULL) &&
                ProcInfo.th32ProcessID != selfProcessId)
                win32::TerminateProcessByProcessID(ProcInfo.th32ProcessID);
        }
        free(processPath);
    }
    CloseHandle(Snapshot);

    SC_HANDLE hSCM = win32::OpenServiceControlManager(SC_MANAGER_ALL_ACCESS);
    if (!hSCM) return false;
    win32::StopServiceByName(hSCM, L"zmserv");
    win32::SetServiceStartType(hSCM, L"zmserv", SERVICE_DISABLED);
    win32::DeleteServiceByName(hSCM, L"zmserv");
    CloseServiceHandle(hSCM);
    return true;
}

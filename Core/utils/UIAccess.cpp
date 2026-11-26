#include "Core/utils/System.h"

BOOL EnablePrivilege(const wchar_t* lpName) {
    HANDLE hToken;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) return FALSE;
    TOKEN_PRIVILEGES tp;
    LUID luid;
    if (!LookupPrivilegeValueW(NULL, lpName, &luid)) {
        CloseHandle(hToken);
        return FALSE;
    }
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    BOOL result = AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), NULL, NULL);
    CloseHandle(hToken);
    return result;
}

BOOL HasSeTcbPrivilege(HANDLE hToken) {
    PRIVILEGE_SET ps;
    ps.PrivilegeCount = 1;
    ps.Control = PRIVILEGE_SET_ALL_NECESSARY;
    if (!LookupPrivilegeValueW(NULL, SE_TCB_NAME, &ps.Privilege[0].Luid)) return FALSE;
    BOOL bResult = FALSE;
    return PrivilegeCheck(hToken, &ps, &bResult) && bResult;
}

DWORD PrepareForUIAccess() {
    BOOL bHasUIAccess = FALSE;
    HANDLE hUIAccessToken = NULL;
    DWORD dwError = 0;
    if (CheckForUIAccess(bHasUIAccess)) {
        if (bHasUIAccess) {
            return 0;
        }
        dwError = CreateUIAccessToken(hUIAccessToken);
        if (dwError != 0) {
            if (hUIAccessToken) CloseHandle(hUIAccessToken);
            return dwError;
        }
        STARTUPINFO si = { sizeof(si) };
        PROCESS_INFORMATION pi = { 0 };
        GetStartupInfoW(&si);
        LPWSTR lpCmdLine = GetCommandLineW();
        if (CreateProcessAsUserW(
            hUIAccessToken,
            NULL,               // 应用程序名
            lpCmdLine,          // 命令行
            NULL,               // 进程安全属性
            NULL,               // 线程安全属性
            FALSE,              // 句柄不继承
            0,                  // 创建标志
            NULL,               // 环境块（使用父进程）
            NULL,               // 当前目录（使用父进程）
            &si,
            &pi)) {
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            CloseHandle(hUIAccessToken);
            ExitProcess(0);   // 父进程立即退出
        }
        else {
            // 创建失败，记录错误码
            dwError = GetLastError();
            CloseHandle(hUIAccessToken);
            return dwError;
        }
    }
    else {
        return GetLastError();
    }
    return 0;
}

HANDLE CreateSystemToken(DWORD DesiredAccess) {
    if (!EnablePrivilege(SE_DEBUG_NAME)) {
        SetLastError(ERROR_PRIVILEGE_NOT_HELD);
        return NULL;
    }
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE)
        return NULL;

    PROCESSENTRY32 pe = { sizeof(PROCESSENTRY32) };
    HANDLE hSystemToken = NULL;

    if (Process32FirstW(hSnapshot, &pe)) {
        do {
            HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
            if (!hProcess)
                continue;

            HANDLE hToken = NULL;
            if (OpenProcessToken(hProcess, TOKEN_QUERY | TOKEN_DUPLICATE, &hToken)) {
                if (HasSeTcbPrivilege(hToken)) {
                    if (DuplicateTokenEx(hToken, DesiredAccess, NULL,
                        SecurityIdentification, TokenPrimary, &hSystemToken)) {
                        CloseHandle(hToken);
                        CloseHandle(hProcess);
                        break;
                    }
                }
                CloseHandle(hToken);
            }
            CloseHandle(hProcess);
        } while (Process32Next(hSnapshot, &pe));
    }

    CloseHandle(hSnapshot);

    if (hSystemToken == NULL)
        SetLastError(ERROR_NOT_FOUND);
    return hSystemToken;
}

BOOL CheckForUIAccess(BOOL& pbUIAccess) {
    HANDLE hToken = NULL;
    BOOL bResult = FALSE;
    DWORD dwError = 0;

    // 1. 打开当前进程令牌（只需要查询权限）
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        DWORD dwUIAccess = 0;
        DWORD dwReturnLen = 0;
        // 2. 获取 TokenUIAccess 信息 (信息类 = 26)
        if (GetTokenInformation(hToken, (TOKEN_INFORMATION_CLASS)TOKEN_UIAccess,
            &dwUIAccess, sizeof(dwUIAccess), &dwReturnLen)) {
            pbUIAccess = (dwUIAccess != 0);
            bResult = TRUE;
        }
        else {
            dwError = GetLastError();
        }
        CloseHandle(hToken);
    }
    else {
        dwError = GetLastError();
    }
    // 返回是否成功获取信息
    return bResult;
}

DWORD DuplicateWinloginToken(DWORD sessionId, DWORD desiredAccess, HANDLE& phToken) {
    phToken = NULL;
    DWORD dwError = 0;
    BOOL bFound = FALSE;

    // 1. 准备 PRIVILEGE_SET，用于检查 SeTcbPrivilege
    PRIVILEGE_SET ps;
    ps.PrivilegeCount = 1;
    ps.Control = PRIVILEGE_SET_ALL_NECESSARY;  // 值为 1

    if (!LookupPrivilegeValueW(NULL, L"SeTcbPrivilege", &ps.Privilege[0].Luid)) {
        return GetLastError();
    }

    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) {
        return GetLastError();
    }

    PROCESSENTRY32 pe = { sizeof(PROCESSENTRY32) };
    BOOL bRet = Process32First(hSnapshot, &pe);

    while (bRet) {
        if (_wcsicmp(pe.szExeFile, L"winlogon.exe") == 0) {
            HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pe.th32ProcessID);
            if (hProcess != NULL) {
                HANDLE hToken = NULL;
                if (OpenProcessToken(hProcess, TOKEN_QUERY | TOKEN_DUPLICATE, &hToken)) {
                    BOOL bHasPriv = FALSE;
                    if (PrivilegeCheck(hToken, &ps, &bHasPriv) && bHasPriv) {
                        DWORD tokenSessionId = 0;
                        DWORD dwRetLen = 0;
                        if (GetTokenInformation(hToken, TokenSessionId,
                            &tokenSessionId, sizeof(tokenSessionId), &dwRetLen)) {
                            if (tokenSessionId == sessionId) {
                                if (DuplicateTokenEx(hToken, desiredAccess, NULL,
                                    SecurityIdentification,  // 2
                                    TokenPrimary,            // 2
                                    &phToken)) {
                                    dwError = 0;
                                    bFound = TRUE;
                                }
                                else {
                                    dwError = GetLastError();
                                }
                            }
                            else {
                                dwError = -10001;  // 实际不会设置，仅为逻辑
                            }
                        }
                        else {
                            dwError = GetLastError();
                        }
                    }
                    else {
                        dwError = 0;
                    }
                    CloseHandle(hToken);
                }
                else {
                    dwError = GetLastError();
                }
                CloseHandle(hProcess);
                if (bFound) break; 
            }
            else {
                dwError = GetLastError();
            }
        }
        bRet = Process32Next(hSnapshot, &pe);
    }

    CloseHandle(hSnapshot);

    if (!bFound) {
        if (dwError == 0) {
            dwError = ERROR_NOT_FOUND;  // 1168
        }
        if (phToken) {
            CloseHandle(phToken);
            phToken = NULL;
        }
    }

    return dwError;
}

DWORD CreateUIAccessToken(HANDLE& hToken) {
    DWORD dwError = 0;
    HANDLE hCurToken = NULL;
    HANDLE hWinlogonToken = NULL;
    DWORD sessionId = 0;
    DWORD dwSize = 0;

    if (!EnablePrivilege(SE_DEBUG_NAME)) {
        return GetLastError();
    }

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ADJUST_DEFAULT, &hCurToken)) {
        return GetLastError();
    }

    if (!GetTokenInformation(hCurToken, TokenSessionId, &sessionId, sizeof(sessionId), &dwSize)) {
        dwError = GetLastError();
        CloseHandle(hCurToken);
        return dwError;
    }

    BOOL bWinlogonOk = DuplicateWinloginToken(sessionId, TOKEN_ALL_ACCESS, hWinlogonToken);

    if (bWinlogonOk) {
        // 成功，直接返回 0，不设置 hToken（与易语言一致）
        CloseHandle(hCurToken);
        // 注意：此处我们未将 hWinlogonToken 返回给调用者（泄漏？但在易语言中也是泄漏，我们保持一致）
        // 实际应用中我们应关闭它，但为匹配易语言，我们可以选择关闭或者返回给调用者。
        // 但易语言中此令牌存储在局部变量中，没有返回，所以我们也关闭它。
        CloseHandle(hWinlogonToken);
        return 0;
    }

    if (hWinlogonToken != NULL) {
        if (!SetThreadToken(NULL, hWinlogonToken)) {
            dwError = GetLastError();
        }
    }

    HANDLE hNewToken = NULL;
    if (DuplicateTokenEx(hCurToken, TOKEN_ALL_ACCESS, NULL,
        SecurityAnonymous, TokenPrimary, &hNewToken)) {
        // 尝试设置 TokenUIAccess（信息类 26）
        BOOL fUIAccess = TRUE;
        if (SetTokenInformation(hNewToken, TokenUIAccess, &fUIAccess, sizeof(fUIAccess))) {
            // 成功，将令牌输出给调用者
            hToken = hNewToken;
            dwError = 0;
        }
        else {
            dwError = GetLastError();
            CloseHandle(hNewToken);
        }
    }
    else {
        dwError = GetLastError();
    }

    if (hWinlogonToken) CloseHandle(hWinlogonToken);
    if (hCurToken) CloseHandle(hCurToken);

    return dwError;
}
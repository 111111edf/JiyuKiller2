#pragma once
#include "libInjecter/base_config.h"
#include "libInjecter/base_export.h"
#include <string>
#include <vector>
#if defined(OS_WIN)
#ifndef IS_HANDLE_VALID
#define IS_HANDLE_VALID(h) (h && h != INVALID_HANDLE_VALUE)
#endif // !IS_HANDLE_VALID
#define START_GET_HANDLE(dwProcessID, h, Failed_ret) HANDLE h = OpenProcess(PROCESS_ALL_ACCESS, FALSE, dwProcessID); if (!IS_HANDLE_VALID(hProcess)) return Failed_ret
#define END_GET_HANDLE CloseHandle
#define REMOTE_READ_CHUNK 256 * sizeof(void*)
#define va_create_and_start(args, argc) va_list args; va_start(args, argc)
namespace RemoteMemory {
struct RemoteCallCtx {
    void* func;     // 目标函数地址
    DWORD argc;     // 参数个数
    void* args[32]; // 整数/指针参数
    double fpargs[32]; // 整数/指针参数
    void* retval;   // 返回值
    ULONG_PTR fpMask;
};
enum REMOTE_COPY_RESULT {
    RCR_OK = 0,   // 成功读到终止符并完整复制
    RCR_TRUNCATED = 1,   // 本地缓冲不足，已截断（本地已 '\0' 结尾）
    RCR_READ_FAIL = 2,   // 远端读取失败（本地已 '\0' 结尾）
    RCR_NULL_REMOTE = 3,   // 远端地址为空
    RCR_NULL_LOCAL = 4,   // 本地缓冲为空
    RCR_BAD_HANDLE = 5,   // 句柄无效
};
#ifdef _WIN32
std::vector<BYTE> MakeStub32(const PBYTE argfmt, DWORD argc, size_t funcOff, size_t argsOff, size_t fpargsOff, size_t retvalOff);
#else
std::vector<BYTE> MakeStub64(const PBYTE argfmt, DWORD argc, size_t funcOff, size_t argsOff, size_t fpargsOff, size_t retvalOff);
#endif
/// <summary>
/// 在自身进程中将值写到指针
/// </summary>
/// <param name="lpAddress">目标指针</param>
/// <param name="lpBuffer">将要写到目标指针的数据</param>
/// <param name="dwSize">将要写到目标指针的数据的大小</param>
/// <param name="type">内存保护类型</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool LocalWriteMemory(void* lpAddress, const void* lpBuffer, SIZE_T dwSize, DWORD type = PAGE_READWRITE);

/// <summary>
/// 在自身进程中从指针读取值
/// </summary>
/// <param name="lpAddress">目标指针</param>
/// <param name="lpBuffer">用于接收读取数据的指针</param>
/// <param name="dwSize">数据的大小</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool LocalReadMemory(void* lpAddress, void* lpBuffer, SIZE_T dwSize);

/// <summary>
/// 判断指定 DLL 是否已加载到远程进程
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="dllName">要查询的 DLL 名称</param>
/// <returns>已加载则返回远程模块句柄，未加载或失败返回 NULL</returns>
BASE_EXPORT REMOTE HMODULE IsDllLoadedAtRemote(HANDLE hProcess, const std::wstring& dllName);

/// <summary>
/// 在远程进程中加载 DLL
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="szdllpath">要加载的 DLL 路径</param>
/// <param name="ret">输出远程模块句柄</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteLoadLibrary(HANDLE hProcess, bool wait, const std::wstring& szdllpath, void** ret);

/// <summary>
/// 在远程进程中加载 DLL
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="szdllpath">要加载的 DLL 路径</param>
/// <param name="ret">输出远程模块句柄</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteLoadLibrary(HANDLE hProcess, bool wait, const std::string& szdllpath, void** ret);

/// <summary>
/// 在远程进程中释放 DLL
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="hRemoteDLL">远程模块句柄</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteFreeLibrary(HANDLE hProcess, bool wait, HMODULE REMOTE hRemoteDLL);

/// <summary>
/// 获取远程进程中指定模块的地址
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="ret">输出远程模块地址</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteGetModuleAddress(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, void** ret);

/// <summary>
/// 获取远程进程中指定模块内函数的地址
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="lpModule">远程模块句柄或基址</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数地址</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::string& REMOTE Funcname, void** ret);

/// <summary>
/// 获取远程进程中指定模块内函数的地址
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数地址</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret);

/// <summary>
/// 获取远程进程中指定模块的地址
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="ret">输出远程模块地址</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteGetModuleAddress(HANDLE hProcess, bool wait, const std::string& REMOTE Modulename, void** ret);

/// <summary>
/// 获取远程进程中指定模块内函数的地址
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="lpModule">远程模块句柄或基址</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数地址</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::wstring& REMOTE Funcname, void** ret);

/// <summary>
/// 获取远程进程中指定模块内函数的地址
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数地址</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::wstring& REMOTE Funcname, void** ret);

/// <summary>
/// 获取远程进程中指定模块内函数的地址
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程操作完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数地址</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, const std::string& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret);

/// <summary>
/// 调用远程函数
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpFunction">远程函数地址</param>
/// <param name="arg">传递给远程函数的单个参数数据指针</param>
/// <param name="ret">输出远程函数返回的 DWORD 值</param>
/// <param name="wait">是否等待远程调用完成，默认 true</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, void* REMOTE lpFunction, void* arg, DWORD* ret, bool wait = true);

/// <summary>
/// 通过远程函数地址调用远程函数，支持可变参数列表
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="lpFunction">远程函数地址</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="args">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpFunction, void** ret, const PBYTE argfmt, DWORD argc, va_list args);

/// <summary>
/// 通过远程模块句柄和函数名调用远程函数，支持可变参数列表
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="lpModule">远程模块句柄或基址</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="args">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, va_list args);

/// <summary>
/// 通过远程模块名和函数名调用远程函数，支持可变参数列表
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="args">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, va_list args);

/// <summary>
/// 通过远程函数地址调用远程函数，支持可变参数
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="lpFunction">远程函数地址</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="...">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpFunction, void** ret, const PBYTE argfmt, DWORD argc, ...);

/// <summary>
/// 通过远程模块句柄和函数名调用远程函数，支持可变参数
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="lpModule">远程模块句柄或基址</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="...">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...);

/// <summary>
/// 通过远程模块名和函数名调用远程函数，支持可变参数
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="...">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...);

/// <summary>
/// 通过远程模块句柄和函数名调用远程函数，支持可变参数
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="lpModule">远程模块句柄或基址</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="...">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::wstring& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...);

/// <summary>
/// 通过远程模块名和函数名调用远程函数，支持可变参数
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="...">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::wstring& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...);

/// <summary>
/// 通过远程模块名和函数名调用远程函数，支持可变参数
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="wait">是否等待远程调用完成</param>
/// <param name="Modulename">远程模块名称</param>
/// <param name="Funcname">远程函数名称</param>
/// <param name="ret">输出远程函数返回值</param>
/// <param name="argfmt">参数格式描述</param>
/// <param name="argc">参数个数</param>
/// <param name="...">可变参数列表，需与 argfmt 匹配</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, const std::string& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...);

/// <summary>
/// 在远程进程中分配内存并写入本地缓冲区数据
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpBuffer">本地数据缓冲区</param>
/// <param name="size">要写入的数据大小</param>
/// <returns>成功返回远程内存地址，失败返回 nullptr</returns>
BASE_EXPORT void* AllocRemoteMemory(HANDLE hProcess, const void* LOCAL lpBuffer, SIZE_T LOCAL size);

/// <summary>
/// 在远程进程中分配内存并写入整数值
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="Data">要写入远程内存的本地整数值</param>
/// <returns>成功返回远程内存地址，失败返回 nullptr</returns>
BASE_EXPORT void* AllocRemoteMemory(HANDLE hProcess, const ULONG_PTR LOCAL Data);

/// <summary>
/// 在远程进程中分配内存并写入宽字符串
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="Data">要写入远程内存的本地宽字符串数据</param>
/// <returns>成功返回远程内存地址，失败返回 nullptr</returns>
BASE_EXPORT void* AllocRemoteMemory(HANDLE hProcess, const std::wstring& LOCAL Data);

/// <summary>
/// 在远程进程中分配内存并写入字符串
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="Data">要写入远程内存的本地字符串数据</param>
/// <returns>成功返回远程内存地址，失败返回 nullptr</returns>
BASE_EXPORT void* AllocRemoteMemory(HANDLE hProcess, const std::string& LOCAL Data);

/// <summary>
/// 取远程进程字符串长度
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpremotesz">远程字符串指针</param>
/// <returns>字符串长度</returns>
BASE_EXPORT ULONG_PTR RemoteStrlen(HANDLE hProcess, void* REMOTE lpremotesz);

/// <summary>
/// 取远程进程宽字符字符串长度
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpremotesz">远程宽字符字符串指针</param>
/// <returns>宽字符字符串长度</returns>
BASE_EXPORT ULONG_PTR RemotewcStrlen(HANDLE hProcess, void* REMOTE lpremotesz);

/// <summary>
/// 复制远程进程字符串到本地缓冲区
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpremotesz">远程字符串指针</param>
/// <param name="lpsz">本地字符串缓冲区</param>
/// <returns>字符串长度</returns>
BASE_EXPORT ULONG_PTR RemoteStrcpy(HANDLE hProcess, void* REMOTE lpremotesz, LPSTR LOCAL lpsz);

/// <summary>
/// 复制远程进程宽字符字符串到本地缓冲区
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpremotesz">远程宽字符字符串指针</param>
/// <param name="lpsz">本地宽字符字符串缓冲区</param>
/// <returns>宽字符字符串长度</returns>
BASE_EXPORT ULONG_PTR RemotewcStrcpy(HANDLE hProcess, void* REMOTE lpremotesz, LPWSTR LOCAL lpsz);

/// <summary>
/// 复制远程进程字符串到本地缓冲区
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpremotesz">远程字符串指针</param>
/// <param name="lpsz">本地字符串缓冲区</param>
/// <param name="dwLocalSize">本地字符串缓冲区长度</param>
/// <param name="pdwResult">执行结果</param>
/// <returns>字符串长度</returns>
BASE_EXPORT ULONG_PTR RemoteStrcpySafe(HANDLE hProcess, void* REMOTE lpremotesz, LPSTR LOCAL lpsz, ULONG_PTR dwLocalSize, REMOTE_COPY_RESULT* pdwResult);

/// <summary>
/// 复制远程进程宽字符字符串到本地缓冲区
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpremotesz">远程宽字符字符串指针</param>
/// <param name="lpsz">本地宽字符字符串缓冲区</param>
/// <param name="dwLocalSize">本地宽字符字符串缓冲区长度</param>
/// <param name="pdwResult">执行结果</param>
/// <returns>宽字符字符串长度</returns>
BASE_EXPORT ULONG_PTR RemotewcStrcpySafe(HANDLE hProcess, void* REMOTE lpremotesz, LPWSTR LOCAL lpsz, ULONG_PTR dwLocalSize, REMOTE_COPY_RESULT* pdwResult);

/// <summary>
/// 释放远程进程中分配的内存
/// </summary>
/// <param name="hProcess">目标进程句柄</param>
/// <param name="lpBlock">远程内存块地址</param>
/// <returns>true：成功，false：失败</returns>
BASE_EXPORT bool FreeRemoteMemory(HANDLE hProcess, void* REMOTE lpBlock);
}
#endif // OS_WIN
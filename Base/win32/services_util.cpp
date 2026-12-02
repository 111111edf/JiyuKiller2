#include "base/win32/services_util.h"
#if defined(OS_WIN)
#include <new>
#include <utility>

namespace nbase
{
namespace win32
{
namespace
{

// QueryServiceConfigW / QueryServiceConfig2W 文档规定 lpBuffer 最大 8K 字节；
// 实测传入更大的缓冲区会被 SCM 以 ERROR_INVALID_FORMAT(1783) 拒绝。因此查询
// 配置时固定使用该上限：需要的空间超过 8K 时按 API 返回的
// ERROR_INSUFFICIENT_BUFFER 失败，不再扩容。
constexpr DWORD kMaxServiceConfigBufferSize = 8 * 1024;

// 枚举服务时从 8K 起步，按 SCM 返回的所需大小扩容。
constexpr DWORD kInitialEnumServicesBufferSize = 8 * 1024;

// EnumServicesStatusExW 文档规定 lpServices 缓冲区最大 256K 字节。
constexpr DWORD kMaxEnumServicesBufferSize = 256 * 1024;

// SC_HANDLE 必须以 CloseServiceHandle 关闭，且无效值是 NULL；
// ScopedWinHandle 的无效值是 INVALID_HANDLE_VALUE，不能混用。
// 析构时恢复错误码，避免关闭句柄覆盖调用方刚取得的 GetLastError()。
class ScopedServiceHandle
{
public:
    explicit ScopedServiceHandle(SC_HANDLE handle = NULL) : handle_(handle) {}
    ~ScopedServiceHandle()
    {
        if (handle_ != NULL)
        {
            const DWORD error = ::GetLastError();
            ::CloseServiceHandle(handle_);
            ::SetLastError(error);
        }
    }

    bool valid() const { return handle_ != NULL; }
    SC_HANDLE get() const { return handle_; }
    operator SC_HANDLE() const { return handle_; }

private:
    SC_HANDLE handle_;

    ScopedServiceHandle(const ScopedServiceHandle&) = delete;
    ScopedServiceHandle& operator=(const ScopedServiceHandle&) = delete;
};

bool SetServiceSuccess()
{
    ::SetLastError(ERROR_SUCCESS);
    return true;
}

// 失败时保证 GetLastError() 非零，避免调用方把失败误判为“查询成功但答案为否”。
bool SetServiceFailure(DWORD error)
{
    ::SetLastError(error == ERROR_SUCCESS ? ERROR_GEN_FAILURE : error);
    return false;
}

bool IsValidStartType(DWORD start_type)
{
    switch (start_type)
    {
    case SERVICE_BOOT_START:
    case SERVICE_SYSTEM_START:
    case SERVICE_AUTO_START:
    case SERVICE_DEMAND_START:
    case SERVICE_DISABLED:
        return true;
    default:
        return false;
    }
}

void AssignString(const wchar_t* source, std::wstring* destination)
{
    if (source != NULL)
        destination->assign(source);
    else
        destination->clear();
}

bool QueryServiceStatusHandle(SC_HANDLE service, SERVICE_STATUS_PROCESS* status)
{
    SERVICE_STATUS_PROCESS value = {};
    DWORD bytes_needed = 0;
    if (!::QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
                                reinterpret_cast<LPBYTE>(&value),
                                sizeof(value), &bytes_needed))
        return SetServiceFailure(::GetLastError());
    *status = value;
    return SetServiceSuccess();
}

// 轮询服务状态直到进入 desired_state 或到达 deadline（GetTickCount64 时间）。
// 只接受一个已经打开的、具有 SERVICE_QUERY_STATUS 权限的服务句柄。
bool WaitForServiceStateHandle(SC_HANDLE service, DWORD desired_state, ULONGLONG deadline)
{
    for (;;)
    {
        SERVICE_STATUS_PROCESS status = {};
        if (!QueryServiceStatusHandle(service, &status))
            return false;
        if (status.dwCurrentState == desired_state)
            return SetServiceSuccess();

        // 服务已经停止，不可能自行进入运行/暂停状态，继续等只会白等到超时。
        if (status.dwCurrentState == SERVICE_STOPPED && desired_state != SERVICE_STOPPED)
            return SetServiceFailure(ERROR_SERVICE_NOT_ACTIVE);

        const ULONGLONG now = ::GetTickCount64();
        if (now >= deadline)
            return SetServiceFailure(ERROR_TIMEOUT);

        const ULONGLONG remaining64 = deadline - now;
        const DWORD remaining = remaining64 > 0xFFFFFFFFull
            ? 0xFFFFFFFFu
            : static_cast<DWORD>(remaining64);
        DWORD wait = 100;
        if (status.dwWaitHint >= 1000)
        {
            const DWORD hint = status.dwWaitHint / 10;
            wait = hint > 2000 ? 2000 : (hint > 100 ? hint : 100);
        }
        if (wait > remaining)
            wait = remaining;
        ::Sleep(wait);
    }
}

// 对已经打开的服务句柄发起停止并等待停止完成。服务本来未运行视为成功。
bool StopServiceHandle(SC_HANDLE service, DWORD timeout_ms)
{
    SERVICE_STATUS status = {};
    const BOOL control_ok = ::ControlService(service, SERVICE_CONTROL_STOP, &status);
    const DWORD control_error = control_ok ? ERROR_SUCCESS : ::GetLastError();
    // ControlService 自身可能因 SCM 繁忙而阻塞；等待预算从它返回后开始计算，
    // 这样 dwTimeoutMs 只约束状态迁移的等待时间。
    const ULONGLONG deadline = ::GetTickCount64() + timeout_ms;
    if (!control_ok)
    {
        if (control_error == ERROR_SERVICE_NOT_ACTIVE)
            return SetServiceSuccess();
        if (control_error != ERROR_SERVICE_CANNOT_ACCEPT_CTRL)
            return SetServiceFailure(control_error);

        // 服务正在启动或停止时不能接收控制码：先看清状态再决定是等待还是重试。
        SERVICE_STATUS_PROCESS current = {};
        if (!QueryServiceStatusHandle(service, &current))
            return false;

        switch (current.dwCurrentState)
        {
        case SERVICE_STOPPED:
            // ControlService 与状态查询之间服务已经停止。
            return SetServiceSuccess();

        case SERVICE_STOP_PENDING:
            return WaitForServiceStateHandle(service, SERVICE_STOPPED, deadline);

        case SERVICE_START_PENDING:
            if (!WaitForServiceStateHandle(service, SERVICE_RUNNING, deadline))
            {
                // 启动过程中直接进入停止状态也是可接受的停止结果。
                const DWORD wait_error = ::GetLastError();
                return wait_error == ERROR_SERVICE_NOT_ACTIVE
                    ? SetServiceSuccess()
                    : SetServiceFailure(wait_error);
            }
            if (!::ControlService(service, SERVICE_CONTROL_STOP, &status))
            {
                const DWORD retry_error = ::GetLastError();
                if (retry_error == ERROR_SERVICE_NOT_ACTIVE)
                    return SetServiceSuccess();
                return SetServiceFailure(retry_error);
            }
            break;

        default:
            return SetServiceFailure(control_error);
        }
    }
    return WaitForServiceStateHandle(service, SERVICE_STOPPED, deadline);
}

// 以 SCM 允许的最大缓冲区查询变长服务配置。query 的签名与
// QueryServiceConfigW / QueryServiceConfig2W 的查询部分一致：
// bool query(LPBYTE buffer, DWORD size, LPDWORD bytes_needed)。
// 需要的空间超过 8K 时保留 SCM 返回的 ERROR_INSUFFICIENT_BUFFER，
// 调用方据此可知该配置无法通过这两个 API 取出。
template <typename QueryFunction>
bool QueryServiceDataBuffer(QueryFunction query, std::vector<BYTE>* buffer)
{
    try
    {
        buffer->resize(kMaxServiceConfigBufferSize);
    }
    catch (const std::bad_alloc&)
    {
        return SetServiceFailure(ERROR_NOT_ENOUGH_MEMORY);
    }

    DWORD bytes_needed = 0;
    if (query(buffer->data(), static_cast<DWORD>(buffer->size()), &bytes_needed))
        return SetServiceSuccess();

    const DWORD error = ::GetLastError();
    // 超出 8K 上限时，32 位 SCM 可能返回 RPC_S_INVALID_BOUND 而不是
    // ERROR_INSUFFICIENT_BUFFER；统一成文档约定的错误码，避免调用方
    // 依赖不同架构下的 RPC 实现细节。
    if (error == RPC_S_INVALID_BOUND)
        return SetServiceFailure(ERROR_INSUFFICIENT_BUFFER);
    return SetServiceFailure(error);
}

} // namespace

SC_HANDLE OpenServiceControlManager(DWORD dwDesiredAccess)
{
    SC_HANDLE manager = ::OpenSCManagerW(NULL, NULL, dwDesiredAccess);
    if (manager != NULL)
        ::SetLastError(ERROR_SUCCESS);
    return manager;
}

bool InstallService(SC_HANDLE hSCM, const wchar_t* szServiceName, const wchar_t* szDisplayName, const wchar_t* szBinPath, DWORD dwStartType)
{
    if (hSCM == NULL || szServiceName == NULL || szBinPath == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);
    if (!IsValidStartType(dwStartType))
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::CreateServiceW(
        hSCM, szServiceName, szDisplayName,
        SERVICE_CHANGE_CONFIG | SERVICE_QUERY_STATUS | SERVICE_START | SERVICE_STOP | DELETE,
        SERVICE_WIN32_OWN_PROCESS,  // 服务类型
        dwStartType,                // 启动类型
        SERVICE_ERROR_NORMAL,
        szBinPath, NULL, NULL, NULL, NULL, NULL));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());
    return SetServiceSuccess();
}

bool StartServiceByName(SC_HANDLE hSCM, const wchar_t* szServiceName)
{
    if (hSCM == NULL || szServiceName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_START));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());

    if (!::StartServiceW(service, 0, NULL))
    {
        const DWORD error = ::GetLastError();
        // 已经处于运行状态时启动请求的目标已经达成。
        if (error == ERROR_SERVICE_ALREADY_RUNNING)
            return SetServiceSuccess();
        return SetServiceFailure(error);
    }
    return SetServiceSuccess();
}

bool StopServiceByName(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwTimeoutMs)
{
    if (hSCM == NULL || szServiceName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_STOP | SERVICE_QUERY_STATUS));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());
    return StopServiceHandle(service.get(), dwTimeoutMs);
}

bool SetServiceStartType(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwStartType)
{
    if (hSCM == NULL || szServiceName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);
    if (!IsValidStartType(dwStartType))
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_CHANGE_CONFIG));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());

    if (!::ChangeServiceConfigW(service, SERVICE_NO_CHANGE, dwStartType,
                                SERVICE_NO_CHANGE, NULL, NULL, NULL, NULL,
                                NULL, NULL, NULL))
        return SetServiceFailure(::GetLastError());
    return SetServiceSuccess();
}

bool DeleteServiceByName(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwTimeoutMs)
{
    if (hSCM == NULL || szServiceName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(
        hSCM, szServiceName, DELETE | SERVICE_STOP | SERVICE_QUERY_STATUS));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());

    // 先停止再标记删除：DeleteService 在服务运行期间不会真正移除数据库项。
    if (!StopServiceHandle(service, dwTimeoutMs))
        return false;

    if (!::DeleteService(service))
        return SetServiceFailure(::GetLastError());
    return SetServiceSuccess();
}

bool GetServiceStatus(SC_HANDLE hSCM, const wchar_t* szServiceName, SERVICE_STATUS_PROCESS* pStatus)
{
    if (hSCM == NULL || szServiceName == NULL || pStatus == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_QUERY_STATUS));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());
    return QueryServiceStatusHandle(service, pStatus);
}

bool GetServiceConfig(SC_HANDLE hSCM, const wchar_t* szServiceName, ServiceConfig* pConfig)
{
    if (hSCM == NULL || szServiceName == NULL || pConfig == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_QUERY_CONFIG));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());

    const SC_HANDLE handle = service;
    std::vector<BYTE> buffer;
    if (!QueryServiceDataBuffer(
            [handle](LPBYTE data, DWORD size, LPDWORD bytes_needed) {
                return ::QueryServiceConfigW(
                    handle, reinterpret_cast<LPQUERY_SERVICE_CONFIGW>(data),
                    size, bytes_needed);
            },
            &buffer))
        return false;

    const QUERY_SERVICE_CONFIGW* config =
        reinterpret_cast<const QUERY_SERVICE_CONFIGW*>(buffer.data());
    ServiceConfig value;
    try
    {
        value.service_type = config->dwServiceType;
        value.start_type = config->dwStartType;
        value.error_control = config->dwErrorControl;
        value.tag_id = config->dwTagId;
        AssignString(config->lpBinaryPathName, &value.binary_path);
        AssignString(config->lpLoadOrderGroup, &value.load_order_group);
        AssignString(config->lpServiceStartName, &value.service_start_name);
        AssignString(config->lpDisplayName, &value.display_name);

        const wchar_t* dependency = config->lpDependencies;
        if (dependency != NULL)
        {
            // MULTI_SZ：每个字符串以 L'\0' 结尾，整个列表以空字符串结尾。
            while (*dependency != L'\0')
            {
                value.dependencies.emplace_back(dependency);
                dependency += wcslen(dependency) + 1;
            }
        }
    }
    catch (const std::bad_alloc&)
    {
        return SetServiceFailure(ERROR_NOT_ENOUGH_MEMORY);
    }

    *pConfig = std::move(value);
    return SetServiceSuccess();
}

bool SetServiceDisplayName(SC_HANDLE hSCM, const wchar_t* szServiceName, const wchar_t* szDisplayName)
{
    if (hSCM == NULL || szServiceName == NULL || szDisplayName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_CHANGE_CONFIG));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());

    if (!::ChangeServiceConfigW(service, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE,
                                SERVICE_NO_CHANGE, NULL, NULL, NULL, NULL,
                                NULL, NULL, szDisplayName))
        return SetServiceFailure(::GetLastError());
    return SetServiceSuccess();
}

bool GetServiceDescription(SC_HANDLE hSCM, const wchar_t* szServiceName, std::wstring* description)
{
    if (hSCM == NULL || szServiceName == NULL || description == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_QUERY_CONFIG));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());

    const SC_HANDLE handle = service;
    std::vector<BYTE> buffer;
    if (!QueryServiceDataBuffer(
            [handle](LPBYTE data, DWORD size, LPDWORD bytes_needed) {
                return ::QueryServiceConfig2W(handle, SERVICE_CONFIG_DESCRIPTION,
                                              data, size, bytes_needed);
            },
            &buffer))
        return false;

    const SERVICE_DESCRIPTIONW* config =
        reinterpret_cast<const SERVICE_DESCRIPTIONW*>(buffer.data());
    try
    {
        AssignString(config->lpDescription, description);
    }
    catch (const std::bad_alloc&)
    {
        return SetServiceFailure(ERROR_NOT_ENOUGH_MEMORY);
    }
    return SetServiceSuccess();
}

bool SetServiceDescription(SC_HANDLE hSCM, const wchar_t* szServiceName, const wchar_t* szDescription)
{
    if (hSCM == NULL || szServiceName == NULL || szDescription == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    // 与查询侧的 8K 上限保持一致：写入一个无法被 QueryServiceConfig2W
    // 读回的描述只会给调用方留下不一致的状态，因此直接拒绝。
    const size_t description_bytes =
        (wcslen(szDescription) + 1) * sizeof(wchar_t) + sizeof(SERVICE_DESCRIPTIONW);
    if (description_bytes > kMaxServiceConfigBufferSize)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_CHANGE_CONFIG));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());

    SERVICE_DESCRIPTIONW description = {};
    description.lpDescription = const_cast<LPWSTR>(szDescription);
    if (!::ChangeServiceConfig2W(service, SERVICE_CONFIG_DESCRIPTION, &description))
        return SetServiceFailure(::GetLastError());
    return SetServiceSuccess();
}

bool IsServiceInstalled(SC_HANDLE hSCM, const wchar_t* szServiceName)
{
    if (hSCM == NULL || szServiceName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_QUERY_STATUS));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());
    return SetServiceSuccess();
}

bool IsServiceRunning(SC_HANDLE hSCM, const wchar_t* szServiceName)
{
    if (hSCM == NULL || szServiceName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    SERVICE_STATUS_PROCESS status = {};
    if (!GetServiceStatus(hSCM, szServiceName, &status))
        return false;
    if (status.dwCurrentState == SERVICE_RUNNING)
        return SetServiceSuccess();

    ::SetLastError(ERROR_SUCCESS);
    return false;
}

bool WaitForServiceState(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwDesiredState, DWORD dwTimeoutMs)
{
    if (hSCM == NULL || szServiceName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);
    if (dwDesiredState != SERVICE_STOPPED &&
        dwDesiredState != SERVICE_RUNNING &&
        dwDesiredState != SERVICE_PAUSED)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    ScopedServiceHandle service(::OpenServiceW(hSCM, szServiceName, SERVICE_QUERY_STATUS));
    if (!service.valid())
        return SetServiceFailure(::GetLastError());
    return WaitForServiceStateHandle(service, dwDesiredState,
                                     ::GetTickCount64() + dwTimeoutMs);
}

bool RestartService(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwTimeoutMs)
{
    if (hSCM == NULL || szServiceName == NULL)
        return SetServiceFailure(ERROR_INVALID_PARAMETER);

    if (!StopServiceByName(hSCM, szServiceName, dwTimeoutMs))
        return false;
    if (!StartServiceByName(hSCM, szServiceName))
        return false;
    return WaitForServiceState(hSCM, szServiceName, SERVICE_RUNNING, dwTimeoutMs);
}

bool EnumServices(SC_HANDLE hSCM, std::vector<ServiceInfo>& services, DWORD dwServiceType, DWORD dwServiceState)
{
    services.clear();
    if (hSCM == NULL)
        return SetServiceFailure(ERROR_INVALID_HANDLE);

    std::vector<BYTE> buffer;
    try
    {
        buffer.resize(kInitialEnumServicesBufferSize);
    }
    catch (const std::bad_alloc&)
    {
        return SetServiceFailure(ERROR_NOT_ENOUGH_MEMORY);
    }

    DWORD resume = 0;
    for (;;)
    {
        DWORD bytes_needed = 0;
        DWORD returned = 0;
        const BOOL ok = ::EnumServicesStatusExW(
            hSCM, SC_ENUM_PROCESS_INFO, dwServiceType, dwServiceState,
            buffer.data(), static_cast<DWORD>(buffer.size()),
            &bytes_needed, &returned, &resume, NULL);
        const DWORD error = ok ? ERROR_SUCCESS : ::GetLastError();
        if (!ok && error != ERROR_MORE_DATA)
        {
            services.clear();
            return SetServiceFailure(error);
        }

        // 缓冲区不足时 SCM 仍会写入已放得下的条目，并通过 resume 指向下一项；
        // 必须先收下这一批，否则带 resume 重试会跳过它们。
        if (returned > 0)
        {
            const ENUM_SERVICE_STATUS_PROCESSW* entries =
                reinterpret_cast<const ENUM_SERVICE_STATUS_PROCESSW*>(buffer.data());
            try
            {
                for (DWORD index = 0; index < returned; ++index)
                {
                    ServiceInfo info;
                    AssignString(entries[index].lpServiceName, &info.service_name);
                    AssignString(entries[index].lpDisplayName, &info.display_name);
                    info.status = entries[index].ServiceStatusProcess;
                    services.push_back(std::move(info));
                }
            }
            catch (const std::bad_alloc&)
            {
                services.clear();
                return SetServiceFailure(ERROR_NOT_ENOUGH_MEMORY);
            }
        }

        if (ok)
            return SetServiceSuccess();

        DWORD target_size = bytes_needed;
        if (target_size == 0)
            target_size = static_cast<DWORD>(buffer.size()) * 2;
        if (target_size > kMaxEnumServicesBufferSize)
            target_size = kMaxEnumServicesBufferSize;
        if (target_size > buffer.size())
        {
            try
            {
                buffer.resize(target_size);
            }
            catch (const std::bad_alloc&)
            {
                services.clear();
                return SetServiceFailure(ERROR_NOT_ENOUGH_MEMORY);
            }
        }
        else if (returned == 0)
        {
            // 已经是文档规定的最大缓冲区仍取不到任何条目，避免死循环。
            services.clear();
            return SetServiceFailure(ERROR_MORE_DATA);
        }
    }
}

}
}
#endif // OS_WIN

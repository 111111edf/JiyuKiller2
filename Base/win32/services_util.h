// utilities for services operation
//
// 通用约定：
//   * 所有函数在失败时返回 false，并在关闭任何句柄之前把 Win32 错误码保存在
//     GetLastError() 中；成功时返回 true，且 GetLastError() 为 ERROR_SUCCESS。
//     调用方可以在函数返回后直接读取 GetLastError()。
//   * 以 Is 开头的判断函数返回 false 时，GetLastError() == ERROR_SUCCESS 表示
//     “查询成功，答案是否定的”；只有非零错误码才表示查询本身失败。
//   * hSCM 必须由 OpenServiceControlManager 打开，并具备各函数注释中注明的权限。
//   * 所有函数都不持有跨调用的状态，可以在多线程中并发调用（同一服务的并发
//     启停仍由 SCM 串行化）。
//
// 本模块只封装服务控制管理器（SCM）接口，不负责服务自身的实现，也不直接
// 读写服务的注册表项或可执行文件。

#ifndef BASE_WIN32_SERVICES_UTIL_H_
#define BASE_WIN32_SERVICES_UTIL_H_

#include "base/base_config.h"

#if defined(OS_WIN)

#include "base/base_export.h"
#include <string>
#include <vector>

namespace nbase
{
namespace win32
{

// 停止/删除服务时等待状态迁移的默认超时时间（毫秒）。
constexpr DWORD kDefaultServiceTimeoutMs = 30 * 1000;

// 服务的静态配置，对应 QUERY_SERVICE_CONFIGW。
struct ServiceConfig
{
    DWORD service_type = 0;          // SERVICE_WIN32_OWN_PROCESS 等
    DWORD start_type = 0;            // SERVICE_AUTO_START / SERVICE_DISABLED 等
    DWORD error_control = 0;         // SERVICE_ERROR_NORMAL 等
    DWORD tag_id = 0;                // 负载顺序组内的标记
    std::wstring binary_path;        // 服务二进制路径（可能包含命令行参数）
    std::wstring load_order_group;   // 负载顺序组，空表示不属于任何组
    std::wstring service_start_name; // 运行服务的账户，例如 LocalSystem
    std::wstring display_name;       // 显示名
    std::vector<std::wstring> dependencies; // 依赖的服务或负载顺序组
};

// 服务枚举结果：服务名、显示名和当前状态。
struct ServiceInfo
{
    std::wstring service_name;
    std::wstring display_name;
    SERVICE_STATUS_PROCESS status = {};
};

// 打开服务控制管理器。成功时返回句柄（调用方负责 CloseServiceHandle），
// 失败时返回 NULL。默认请求 SC_MANAGER_ALL_ACCESS，需要管理员权限。
BASE_EXPORT SC_HANDLE OpenServiceControlManager(DWORD dwDesiredAccess = SC_MANAGER_ALL_ACCESS);

// 安装服务。hSCM 需要 SC_MANAGER_CREATE_SERVICE 权限。
// szDisplayName 可以为 NULL，此时 SCM 使用服务名作为显示名。
// 服务已存在时返回 false，GetLastError() == ERROR_SERVICE_EXISTS。
BASE_EXPORT bool InstallService(SC_HANDLE hSCM, const wchar_t* szServiceName, const wchar_t* szDisplayName, const wchar_t* szBinPath, DWORD dwStartType);

// 请求启动服务。服务已经是运行状态视为成功。
// 本函数只发起启动请求，不等待服务进入 SERVICE_RUNNING；需要等待时使用
// WaitForServiceState 或 RestartService。
BASE_EXPORT bool StartServiceByName(SC_HANDLE hSCM, const wchar_t* szServiceName);

// 请求停止服务，并等待其进入 SERVICE_STOPPED。服务本来就没有运行视为成功。
// dwTimeoutMs 只限制等待状态迁移的时间；ControlService 自身在 SCM 繁忙时
// 仍可能额外阻塞（Windows 文档给出的上限为 30 秒）。
BASE_EXPORT bool StopServiceByName(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwTimeoutMs = kDefaultServiceTimeoutMs);

// 修改服务的启动类型。dwStartType 必须是 SERVICE_BOOT_START、
// SERVICE_SYSTEM_START、SERVICE_AUTO_START、SERVICE_DEMAND_START 或
// SERVICE_DISABLED 之一。
BASE_EXPORT bool SetServiceStartType(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwStartType);

// 停止服务（若在运行）并标记为删除。hSCM 需要 SC_MANAGER_CONNECT 权限，
// 服务句柄需要 DELETE、SERVICE_STOP 和 SERVICE_QUERY_STATUS 权限。
//
// 注意：DeleteService 只是标记删除，数据库项要等到所有服务句柄关闭且服务
// 停止后才会移除；如果服务有正在运行的依赖服务，停止会失败并保留
// ERROR_DEPENDENT_SERVICES_RUNNING，调用方需要先处理依赖服务。
BASE_EXPORT bool DeleteServiceByName(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwTimeoutMs = kDefaultServiceTimeoutMs);

// 查询服务完整状态（SERVICE_STATUS_PROCESS），包含当前状态、可接受的控制码、
// 进程 ID、等待提示等。hSCM 需要 SC_MANAGER_CONNECT 权限，服务需要
// SERVICE_QUERY_STATUS 权限。失败时 pStatus 不被修改。
BASE_EXPORT bool GetServiceStatus(SC_HANDLE hSCM, const wchar_t* szServiceName, SERVICE_STATUS_PROCESS* pStatus);

// 查询服务的静态配置。hSCM 需要 SC_MANAGER_CONNECT 权限，服务需要
// SERVICE_QUERY_CONFIG 权限。失败时 pConfig 不被修改。
// Windows 规定 QueryServiceConfig 的缓冲区最大 8K 字节；配置序列化后超过
// 8K 时无法通过该 API 取出，函数返回 false 且
// GetLastError() == ERROR_INSUFFICIENT_BUFFER。
BASE_EXPORT bool GetServiceConfig(SC_HANDLE hSCM, const wchar_t* szServiceName, ServiceConfig* pConfig);

// 修改服务的显示名。传空字符串表示清空显示名；SCM 在显示时会回退到服务名。
BASE_EXPORT bool SetServiceDisplayName(SC_HANDLE hSCM, const wchar_t* szServiceName, const wchar_t* szDisplayName);

// 查询服务的描述。服务没有描述时返回 true，description 为空。
// 与 GetServiceConfig 相同，QueryServiceConfig2 的缓冲区上限为 8K 字节；
// 描述过长（含结尾 NUL 与 SERVICE_DESCRIPTIONW 结构超过 8K）时无法读回，
// 函数返回 false 且 GetLastError() == ERROR_INSUFFICIENT_BUFFER。
BASE_EXPORT bool GetServiceDescription(SC_HANDLE hSCM, const wchar_t* szServiceName, std::wstring* description);

// 修改服务的描述。传空字符串表示删除描述。
// 为保证写入后一定能通过 GetServiceDescription 读回，描述（含结尾 NUL 与
// SERVICE_DESCRIPTIONW 结构）超过 SCM 的 8K 配置缓冲区时返回 false 且
// GetLastError() == ERROR_INVALID_PARAMETER。
BASE_EXPORT bool SetServiceDescription(SC_HANDLE hSCM, const wchar_t* szServiceName, const wchar_t* szDescription);

// 判断服务是否已安装。未安装时返回 false 且 GetLastError() 为
// ERROR_SERVICE_DOES_NOT_EXIST；查询本身失败时保留对应错误码。
BASE_EXPORT bool IsServiceInstalled(SC_HANDLE hSCM, const wchar_t* szServiceName);

// 判断服务是否处于 SERVICE_RUNNING。暂停、启动中、停止中、已停止都返回 false，
// 此时 GetLastError() == ERROR_SUCCESS；查询失败时保留对应错误码。
BASE_EXPORT bool IsServiceRunning(SC_HANDLE hSCM, const wchar_t* szServiceName);

// 等待服务进入 dwDesiredState。dwDesiredState 只支持 SERVICE_STOPPED、
// SERVICE_RUNNING 和 SERVICE_PAUSED；等待超时返回 false 且
// GetLastError() == ERROR_TIMEOUT。如果等待运行/暂停时服务已经停止，
// 返回 false 且 GetLastError() == ERROR_SERVICE_NOT_ACTIVE。
BASE_EXPORT bool WaitForServiceState(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwDesiredState, DWORD dwTimeoutMs = kDefaultServiceTimeoutMs);

// 重启服务：停止（本来未运行则跳过）、启动，并等待进入 SERVICE_RUNNING。
// dwTimeoutMs 分别用于停止和启动两个等待阶段。
BASE_EXPORT bool RestartService(SC_HANDLE hSCM, const wchar_t* szServiceName, DWORD dwTimeoutMs = kDefaultServiceTimeoutMs);

// 枚举服务。hSCM 需要 SC_MANAGER_ENUMERATE_SERVICE 权限。
// dwServiceType 见 EnumServicesStatusEx；默认 SERVICE_WIN32（不含驱动）。
// dwServiceState 见 EnumServicesStatusEx；默认 SERVICE_STATE_ALL。
// 调用方对某个服务没有 SERVICE_QUERY_STATUS 权限时，SCM 会静默跳过该服务。
// 返回结果按 SCM 的枚举顺序排列，失败时 services 为空。
BASE_EXPORT bool EnumServices(SC_HANDLE hSCM, std::vector<ServiceInfo>& services, DWORD dwServiceType = SERVICE_WIN32, DWORD dwServiceState = SERVICE_STATE_ALL);

}
}
#endif // OS_WIN
#endif // BASE_WIN32_SERVICES_UTIL_H_

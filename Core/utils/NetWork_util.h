#pragma once

#include "Core/base_config.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>

// 网段 / IP 段的 ICMP 存活扫描。
//
// 约定：
// 1. IP 一律是主机字节序的 IPv4（192.168.1.10 -> 0xC0A8010A），与
//    nbase::InetStringToNumber（Base/network/network_util.h）的返回值一致；
//    本机地址与掩码可用 nbase::GetIpAddressListWithMask（同文件）成对取到；
// 2. 扫描在后台线程执行，函数立即返回；onHostAlive 可能被多个工作线程并发
//    调用，回调捕获的对象必须存活到 onComplete 被调用为止。参数无效、范围为空
//    或工作线程创建失败时，onComplete 可能在调用线程上同步触发，不要假设回调
//    所在的线程；
// 3. onComplete 对一次调用恰好触发一次：
//    true  = 扫描正常结束（范围内的地址都已处理完）；
//    false = 参数无效 / 范围为空（如 /31、/32）/ 被 cancelFlag 取消；
// 4. cancelFlag 置位后工作线程尽快停止，尚未开始的探测不再发出；
// 5. 回调允许为空，为空时跳过对应通知；
// 6. ICMP 探测不依赖 Winsock，本模块不做 WSAStartup / WSACleanup；进程级的
//    网络初始化统一由 nbase::EnsureNetworkInitialized（Base/network/network_util.h）
//    负责。

// 单个地址是否响应 ICMP Echo 请求（timeout 单位毫秒）。
bool IsHostAlive(uint32_t ip, DWORD timeout = 3000);

// 扫描 [startIP, endIP]（含两端）。threadCount == 0 表示按 CPU 核数自动选择，
// 上限 64；只扫 1 个地址时也只派生 1 个工作线程。
void ScanIPRangeParallel(uint32_t startIP, uint32_t endIP,
    const std::function<void(uint32_t ip)>& onHostAlive,
    const std::function<void(bool ok)>& onComplete,
    std::shared_ptr<std::atomic<bool>> cancelFlag = nullptr,
    unsigned int threadCount = 0);

// 扫描 ip/netmask 所在网段内可分配的主机地址（排除网络地址与广播地址）。
// ip 是该网段内任意一个地址；netmask 需为有效掩码，传 0.0.0.0/0 会扫描整个
// IPv4 空间。
void ScanSubnet(uint32_t ip, uint32_t netmask,
    const std::function<void(uint32_t ip)>& onHostAlive,
    const std::function<void(bool ok)>& onComplete,
    unsigned int threadCount = 0,
    std::shared_ptr<std::atomic<bool>> cancelFlag = nullptr);

// windows.h 的 min / max 宏会破坏 std::min（<algorithm>），本文件只用标准库版本。
#define NOMINMAX

#include "Core/utils/NetWork_util.h"

#include <winsock2.h>
#include <iphlpapi.h>
#include <IcmpAPI.h>

#include <algorithm>
#include <system_error>
#include <thread>
#include <vector>

namespace {

// IcmpSendEcho 要求 ReplyBuffer 至少为
// sizeof(ICMP_ECHO_REPLY) + 请求数据长度 + 8 字节（见 IcmpAPI.h 的 _In_range_ 约束）。
// 少算这 8 字节时 Windows 会以 ERROR_INSUFFICIENT_BUFFER 返回 0 个回复，
// 于是所有地址都会被判成“不在线”。
constexpr size_t kIcmpReplySlack = 8;

// 固定长度的探测负载。内容不参与判定，只用于让请求 / 回复长度可预期。
char g_ping_payload[32] = "JiyuKiller2";

// 扫描时单个地址的等待上限：局域网内 200ms 足够，超时按不在线处理。
constexpr DWORD kScanPingTimeoutMs = 200;

// 一次扫描最多派生的工作线程数。每个线程都要占用一个 ICMP 句柄和一份应答
// 缓冲，故对调用方传入的 threadCount 做上限保护。
constexpr unsigned int kMaxScanThreads = 64;

// 复用同一个 ICMP 句柄与应答缓冲的探测体。
// 扫描一个 /24 就是 254 次探测，若每次都 IcmpCreateFile + LocalAlloc + 释放，
// 系统调用与堆分配次数会随地址数线性增长，故工作线程内复用一个实例。
class IcmpPinger {
public:
    IcmpPinger();
    ~IcmpPinger();

    IcmpPinger(const IcmpPinger&) = delete;
    IcmpPinger& operator=(const IcmpPinger&) = delete;

    bool IsReady() const { return handle_ != nullptr && reply_ != nullptr; }

    // ip 为主机字节序；timeout_ms 单位毫秒。
    bool Ping(uint32_t ip, DWORD timeout_ms);

private:
    HANDLE handle_ = nullptr;
    LPVOID reply_ = nullptr;
    DWORD  reply_size_ = 0;
};

IcmpPinger::IcmpPinger()
    : reply_size_(static_cast<DWORD>(sizeof(ICMP_ECHO_REPLY) + sizeof(g_ping_payload) + kIcmpReplySlack)) {
    handle_ = ::IcmpCreateFile();
    if (handle_ == INVALID_HANDLE_VALUE) {
        handle_ = nullptr;
        return;
    }
    reply_ = ::LocalAlloc(LPTR, reply_size_);
    if (reply_ == nullptr) {
        ::IcmpCloseHandle(handle_);
        handle_ = nullptr;
    }
}

IcmpPinger::~IcmpPinger() {
    if (reply_ != nullptr) ::LocalFree(reply_);
    if (handle_ != nullptr) ::IcmpCloseHandle(handle_);
}

bool IcmpPinger::Ping(uint32_t ip, DWORD timeout_ms) {
    if (!IsReady()) return false;
    // DestinationAddress 要求网络字节序，而 ip 是主机字节序。
    const DWORD reply_count = ::IcmpSendEcho(handle_, htonl(ip), g_ping_payload,
        static_cast<WORD>(sizeof(g_ping_payload)), nullptr, reply_, reply_size_, timeout_ms);
    if (reply_count == 0) return false;   // 超时或发送失败
    return reinterpret_cast<const ICMP_ECHO_REPLY*>(reply_)->Status == IP_SUCCESS;
}

bool IsCancelled(const std::shared_ptr<std::atomic<bool>>& cancel_flag) {
    return cancel_flag && cancel_flag->load(std::memory_order_acquire);
}

struct ScanRange {
    uint32_t begin;
    uint32_t end;
};

// 扫描时实际使用的工作线程数：0 表示按 CPU 核数自动决定，最终夹在
// [1, min(kMaxScanThreads, 地址数量)] 内。
unsigned int ResolveWorkerCount(unsigned int thread_count, uint64_t address_count) {
    if (thread_count == 0) {
        const unsigned int hardware = std::thread::hardware_concurrency();
        thread_count = hardware == 0 ? 1u : hardware;
    }
    if (thread_count > kMaxScanThreads) thread_count = kMaxScanThreads;
    if (thread_count > address_count) thread_count = static_cast<unsigned int>(address_count);
    return thread_count;
}

// 把 [begin, end] 切成 worker_count 个连续且非空的段。
// 段边界全部用 64 位算完再转回 32 位：旧实现把 t * blockSize 直接加到 startIP 上，
// threadCount 大于地址数量时会产生 begin > end 的空段，startIP 接近 0xFFFFFFFF
// 时更会 32 位回绕到低地址，变成对无关地址（乃至整个 IPv4 空间）的扫描。
std::vector<ScanRange> SplitRange(uint32_t begin, uint32_t end, unsigned int worker_count) {
    const uint64_t total = static_cast<uint64_t>(end) - begin + 1;
    const uint64_t block_size = (total + worker_count - 1) / worker_count;

    std::vector<ScanRange> ranges;
    ranges.reserve(worker_count);
    for (uint64_t offset = 0; offset < total; offset += block_size) {
        const uint64_t last_offset = std::min(offset + block_size - 1, total - 1);
        ScanRange range;
        range.begin = static_cast<uint32_t>(begin + offset);
        range.end = static_cast<uint32_t>(begin + last_offset);
        ranges.push_back(range);
    }
    return ranges;
}

// 一个工作线程负责一段地址：顺序探测，结束时做“最后一个线程”的收尾。
void RunScanWorker(const ScanRange& range,
    const std::function<void(uint32_t)>& on_host_alive,
    const std::function<void(bool)>& on_complete,
    const std::shared_ptr<std::atomic<bool>>& cancel_flag,
    const std::shared_ptr<std::atomic<unsigned int>>& pending_workers) {
    IcmpPinger pinger;
    // 句柄创建失败（如句柄耗尽）时整段都无法探测，直接收尾，避免空转整个地址段。
    if (pinger.IsReady()) {
        for (uint32_t ip = range.begin;; ++ip) {
            if (IsCancelled(cancel_flag)) break;
            if (pinger.Ping(ip, kScanPingTimeoutMs) && on_host_alive) on_host_alive(ip);
            // 与 end 相等即退出：end 为 0xFFFFFFFF 时 ++ip 会回绕成 0，循环永不结束。
            if (ip == range.end) break;
        }
    }
    if (pending_workers->fetch_sub(1, std::memory_order_acq_rel) == 1) {
        if (on_complete) on_complete(!IsCancelled(cancel_flag));
    }
}

}  // namespace

void ScanIPRangeParallel(uint32_t startIP, uint32_t endIP,
    const std::function<void(uint32_t ip)>& onHostAlive,
    const std::function<void(bool)>& onComplete,
    std::shared_ptr<std::atomic<bool>> cancelFlag,
    unsigned int threadCount) {
    if (startIP > endIP) {
        if (onComplete) onComplete(false);
        return;
    }

    const uint64_t address_count = static_cast<uint64_t>(endIP) - startIP + 1;
    const unsigned int worker_count = ResolveWorkerCount(threadCount, address_count);
    const std::vector<ScanRange> ranges = SplitRange(startIP, endIP, worker_count);
    auto pending_workers =
        std::make_shared<std::atomic<unsigned int>>(static_cast<unsigned int>(ranges.size()));

    for (const ScanRange& range : ranges) {
        try {
            std::thread([range, onHostAlive, onComplete, cancelFlag, pending_workers]() {
                RunScanWorker(range, onHostAlive, onComplete, cancelFlag, pending_workers);
            }).detach();
        } catch (const std::system_error&) {
            // 极端情况下创建线程失败：退化为在当前线程里把这一段扫完，
            // 保证 pending_workers 仍会归零、onComplete 仍会触发一次。
            RunScanWorker(range, onHostAlive, onComplete, cancelFlag, pending_workers);
        }
    }
}

void ScanSubnet(uint32_t ip, uint32_t netmask,
    const std::function<void(uint32_t ip)>& onHostAlive,
    const std::function<void(bool)>& onComplete, unsigned int threadCount,
    std::shared_ptr<std::atomic<bool>> cancelFlag) {
    // 用 64 位算网络地址 / 广播地址：旧实现的 uint32_t 运算在 0.0.0.0/32 这类
    // 边界上会回绕，把 0.0.0.1 ~ 255.255.255.254 整个扫一遍。
    const uint64_t network = static_cast<uint64_t>(ip & netmask);
    const uint32_t host_mask = ~netmask;    // 主机位
    const uint64_t broadcast = network | static_cast<uint64_t>(host_mask);

    // broadcast <= network + 1 即 /31、/32 这类没有可分配主机地址的网段。
    if (broadcast < network + 2) {
        if (onComplete) onComplete(false);
        return;
    }
    ScanIPRangeParallel(static_cast<uint32_t>(network + 1), static_cast<uint32_t>(broadcast - 1),
        onHostAlive, onComplete, cancelFlag, threadCount);
}

bool IsHostAlive(uint32_t ip, DWORD timeout) {
    IcmpPinger pinger;
    return pinger.Ping(ip, timeout);
}

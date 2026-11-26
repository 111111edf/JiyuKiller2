#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <IcmpAPI.h>
#include <thread>
#include <vector>
#include <atomic>
#include <functional>
#include "Core/utils/NetWork.h"
#define _WINSOCK_DEPRECATED_NO_WARNINGS
bool WSAInit() {
    WSADATA wsaData;
    return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0;
}

void WSAUnInit() {
    WSACleanup();
}

void ScanSubnet(uint32_t ip, uint32_t netmask,
    const std::function<void(uint32_t ip)>& onHostAlive,
    const std::function<void(bool)>& onComplete, unsigned int threadCount,
    std::shared_ptr<std::atomic<bool>> cancelFlag
) {
    uint32_t network = ip & netmask;
    uint32_t broadcast = network | (~netmask);
    uint32_t startIP = network + 1;
    uint32_t endIP = broadcast - 1;
    if (startIP <= endIP) ScanIPRangeParallel(startIP, endIP, onHostAlive, onComplete, cancelFlag, threadCount);
}

void ScanIPRangeParallel(uint32_t startIP, uint32_t endIP,
    const std::function<void(uint32_t ip)>& onHostAlive,
    const std::function<void(bool)>& onComplete,
    std::shared_ptr<std::atomic<bool>> cancelFlag,
    unsigned int threadCount) {
    if (startIP > endIP) {
        if (onComplete) onComplete(false);
        return;
    }
    if (threadCount == 0) threadCount = max(1u, std::thread::hardware_concurrency());
    ULONG64 total = static_cast<ULONG64>(endIP) - static_cast<ULONG64>(startIP) + 1;
    if (total == 0) {
        if (onComplete) onComplete(false);
        return;
    }
    uint64_t blockSize = (total + threadCount - 1) / threadCount;
    auto counter = std::make_shared<std::atomic<int>>(threadCount);
    for (unsigned int t = 0; t < threadCount; ++t) {
        uint64_t startOffset = t * blockSize;
        uint64_t endOffset = min(startOffset + blockSize - 1, total - 1);
        uint32_t blockStart = static_cast<uint32_t>(startIP + startOffset);
        uint32_t blockEnd = static_cast<uint32_t>(startIP + endOffset);

        std::thread([blockStart, blockEnd, onHostAlive, onComplete, counter, cancelFlag]() {
            if (cancelFlag && cancelFlag->load(std::memory_order_acquire)) {
                if (--(*counter) == 0) {
                    if (onComplete) onComplete(false);
                }
                return;
            }

            for (uint32_t ip = blockStart; ip <= blockEnd; ++ip) {
                if (cancelFlag && cancelFlag->load(std::memory_order_acquire)) break;
                if (IsHostAlive(ip, 200)) {
                    onHostAlive(ip);
                }
            }
            if (--(*counter) == 0) {
                bool normalCompletion = !(cancelFlag && cancelFlag->load(std::memory_order_acquire));
                if (onComplete) onComplete(normalCompletion);
            }
            }).detach();
    }
}

bool IsHostAlive(uint32_t ip, DWORD timeout) {
    HANDLE hIcmpFile = IcmpCreateFile();
    if (hIcmpFile == INVALID_HANDLE_VALUE) return false;
    char SendData[32] = "Ping";
    DWORD ReplySize = sizeof(ICMP_ECHO_REPLY) + sizeof(SendData);
    LPVOID ReplyBuffer = (VOID*)LocalAlloc(LPTR, ReplySize);
    if (ReplyBuffer == NULL) {
        IcmpCloseHandle(hIcmpFile);
        return false;
    }
    DWORD dwRetVal = IcmpSendEcho(hIcmpFile, htonl(ip), SendData, sizeof(SendData), NULL, ReplyBuffer, ReplySize, timeout);
    bool isAlive = false;
    if (dwRetVal != 0) {
        PICMP_ECHO_REPLY pEchoReply = (PICMP_ECHO_REPLY)ReplyBuffer;
        if (pEchoReply->Status == IP_SUCCESS) isAlive = true;
    }
    LocalFree(ReplyBuffer);
    IcmpCloseHandle(hIcmpFile);
    return isAlive;
}


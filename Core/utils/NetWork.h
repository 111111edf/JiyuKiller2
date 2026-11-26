#pragma once
#include "Core/utils/Tool.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#define _INET_ADDRSTRLEN 22
bool WSAInit();
void WSAUnInit();
void ScanSubnet(uint32_t ip, uint32_t netmask,
    const std::function<void(uint32_t ip)>& onHostAlive,
    const std::function<void(bool)>& onComplete, unsigned int threadCount,
    std::shared_ptr<std::atomic<bool>> cancelFlag = nullptr
);
void ScanIPRangeParallel(uint32_t startIP, uint32_t endIP,
    const std::function<void(uint32_t ip)>& onHostAlive,
    const std::function<void(bool)>& onComplete,
    std::shared_ptr<std::atomic<bool>> cancelFlag = nullptr,
    unsigned int threadCount = 0);

bool IsHostAlive(uint32_t ip, DWORD timeout = 3000);
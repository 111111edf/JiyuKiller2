#include "Core/utils/Tool.h"
#include <stringapiset.h>
#include <chrono>
#include <cstdint>
#include <vector>
#include <random>

// 键代码取键名
std::wstring GetKeyNameByCode(uint32_t vkCode) {
    UINT scanCode = MapVirtualKeyA(vkCode, MAPVK_VK_TO_VSC);

    LONG lParam = (scanCode << 16);
    if (scanCode > 0xFF) lParam |= 0x01000000;

    wchar_t keyName[256] = { 0 };
    GetKeyNameTextW(lParam, keyName, 256);
    return std::wstring(keyName);
}

ULONG64 GetCurrentTimeUs() {
    auto now = std::chrono::high_resolution_clock::now(); // 或 system_clock
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
}

void CalcRect(const RECT& srcSize, const RECT& dstSize, int mode, RECT& outResult) {
    int srcW = srcSize.right;
    int srcH = srcSize.bottom;
    int dstW = dstSize.right;
    int dstH = dstSize.bottom;
    int dstLeft = dstSize.left;
    int dstTop = dstSize.top;

    if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) {
        outResult.left = outResult.top = outResult.right = outResult.bottom = 0;
        return;
    }

    switch (mode) {
        case 1: { // 拉伸缩放（完全填充目标区域）
            outResult.left = dstLeft;
            outResult.top = dstTop;
            outResult.right = dstLeft + dstW;
            outResult.bottom = dstTop + dstH;
            break;
        }
        case 2: { // 等比例缩放（保持宽高比，完全显示在目标内，居中）
            int resW, resH;
            // 通过交叉乘法比较宽高比，避免浮点
            if (srcW * dstH < dstW * srcH) { // 目标相对更宽 → 以高度为基准
                resH = dstH;
                resW = srcW * dstH / srcH;   // 按比例计算宽度
            }
            else {                         // 目标相对更高或相等 → 以宽度为基准
                resW = dstW;
                resH = srcH * dstW / srcW;
            }
            // 居中定位
            outResult.left = dstLeft + (dstW - resW) / 2;
            outResult.top = dstTop + (dstH - resH) / 2;
            outResult.right = outResult.left + resW;
            outResult.bottom = outResult.top + resH;
            break;
        }
        case 3: { // 不缩放，居中放置（原大小）
            outResult.left = dstLeft + (dstW - srcW) / 2;
            outResult.top = dstTop + (dstH - srcH) / 2;
            outResult.right = outResult.left + srcW;
            outResult.bottom = outResult.top + srcH;
            break;
        }
        default: { // 未知模式，置空
            outResult.left = outResult.top = outResult.right = outResult.bottom = 0;
            break;
        }
    }
}

std::wstring MakeHash(const std::wstring& Src, const std::wstring& Format) {
    std::size_t h = std::hash<std::wstring>{}(Src);
    wchar_t buf[64] = {};
    swprintf_s(buf, Format.c_str(), h);
    return buf;
}

std::wstring NormalizePath(const std::wstring& path) {
    if (path.empty()) return L"";
    wchar_t buf[MAX_PATH * 4] = {};
    DWORD n = GetFullPathNameW(path.c_str(), _countof(buf), buf, nullptr);
    if (n == 0 || n >= _countof(buf)) return path; // 失败时退回原路径
    std::wstring full(buf, n);
    ::CharLowerBuffW(&full[0], static_cast<DWORD>(full.size()));
    return full;
}

#pragma once
#include <Windows.h>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// 特征码：bytes 存期望字节（通配位填 0），mask 每个字节一个字符：
//   'x' 精确匹配
//   '?' 整字节通配
//   'h' 高半字节通配（低半字节仍需匹配）
//   'l' 低半字节通配（高半字节仍需匹配）
struct BytePattern {
    std::vector<BYTE> bytes;
    std::string       mask;

    bool   Empty() const { return mask.empty(); }
    size_t Size()  const { return mask.size(); }
    void   Clear() { bytes.clear(); mask.clear(); }
};

// 解析文本特征码。支持的输入格式见 Pattern.cpp 顶部说明。
// 成功返回 true；失败返回 false 且不修改 out（不再把非法输入静默解析成数据）。
bool ParsePattern(const std::string& text, BytePattern& out);

// 兼容旧接口：失败时返回空的 bytes/mask。
std::pair<std::vector<BYTE>, std::string> ParsePattern(const std::string& text);

// 在模块的指定节内查找首个匹配；sectionName 为空时使用 ".text"。
// 未找到返回 0。掩码语义同 BytePattern。
DWORD_PTR FindPattern(HMODULE module, const BytePattern& pattern, const char* sectionName = ".text");
// 兼容旧接口。
DWORD_PTR FindPattern(HMODULE module, const BYTE* bytes, const char* mask, const char* sectionName = ".text");

// 解析 → 查找 → 加偏移。未命中、解析失败或偏移越出模块映像时返回 nullptr（offset 允许为负）。
LPVOID GetPatternAddr(HMODULE module, const std::string& text, int offset, const char* sectionName = ".text");

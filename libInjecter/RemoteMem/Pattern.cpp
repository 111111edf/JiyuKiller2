#include "Pattern.h"

// 文本特征码支持的输入格式（大小写不敏感）：
//
//   48 8B ?? ??            空格/制表/换行分隔
//   48,8B,??,??            逗号（分号 ; 、连字符 - 、竖线 | 同义）
//   488B????               紧凑写法
//   48 8B ? ?              单个 ? / * 也当作整字节通配
//   48 8B ** **            * 与 ? 等价
//   48 8B ?A 4?             半字节通配：?A = 高半字节任意，4? = 低半字节任意
//   \x48\x8B\x??            C 转义写法
//   0x48, 0x8B, 0x??        C 数组写法
//   48h 8Bh 4h              MASM 的 h 后缀（单个十六进制位必须带 h）
//   48 8B ?? ?? // 注释      // 与 # 到行尾为注释
//
// 不接受的写法一律返回 false（不再把 "4"、"8G" 之类静默解析成 0x04/0x00）：
//   空串、单个无后缀十六进制位、非十六进制字符、截断的 \x 转义。

#include <cstring>

namespace {

const char kDefaultSection[] = ".text";

bool IsSeparator(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
           c == ',' || c == ';' || c == '-' || c == '|';
}

bool IsHex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

int HexValue(char c) {
    return (c <= '9') ? (c - '0') : ((c | 0x20) - 'a' + 10);
}

bool IsWildcard(char c) {
    return c == '?' || c == '*';
}

// 读取一个字节。i 前进到该字节之后；语法错误返回 false。
bool ReadByte(const std::string& s, size_t& i, BYTE& value, char& kind) {
    const size_t n = s.size();
    if (i >= n) return false;

    if (s[i] == '\\') {                          // \x 前缀
        if (i + 1 >= n || (s[i + 1] != 'x' && s[i + 1] != 'X')) return false;
        i += 2;
    } else if (s[i] == '0' && i + 1 < n && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        i += 2;                                  // 0x 前缀
    }

    char digit[2] = { 0, 0 };
    int  got = 0;
    while (i < n && got < 2 && (IsHex(s[i]) || IsWildcard(s[i]))) {
        digit[got++] = s[i++];
    }

    bool hasSuffix = false;                      // MASM 的 h 后缀
    if (got > 0 && i < n && (s[i] == 'h' || s[i] == 'H')) {
        hasSuffix = true;
        ++i;
    }

    if (got == 0) return false;
    if (got == 1) {
        if (IsWildcard(digit[0])) {              // 单个 ? / * = 整字节通配
            value = 0;
            kind = '?';
            return true;
        }
        if (!hasSuffix) return false;            // "4" 这种一位十六进制必须写成 4h
        value = static_cast<BYTE>(HexValue(digit[0]));
        kind = 'x';
        return true;
    }

    const bool wild[2] = { IsWildcard(digit[0]), IsWildcard(digit[1]) };
    if (wild[0] && wild[1]) {
        value = 0;
        kind = '?';
    } else if (wild[0]) {                        // ?A：高半字节任意
        value = static_cast<BYTE>(HexValue(digit[1]));
        kind = 'h';
    } else if (wild[1]) {                        // 4?：低半字节任意
        value = static_cast<BYTE>(HexValue(digit[0]) << 4);
        kind = 'l';
    } else {
        value = static_cast<BYTE>((HexValue(digit[0]) << 4) | HexValue(digit[1]));
        kind = 'x';
    }
    return true;
}

bool MatchAt(const BYTE* p, const BYTE* expected, const char* mask, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        switch (mask[i]) {
            case '?': break;                                       // 整字节通配
            case 'h': if ((p[i] & 0x0F) != (expected[i] & 0x0F)) return false; break;
            case 'l': if ((p[i] & 0xF0) != (expected[i] & 0xF0)) return false; break;
            default:  if (p[i] != expected[i]) return false; break;
        }
    }
    return true;
}

bool SectionNameEquals(const BYTE name[8], const char* wanted) {
    size_t len = 0;
    while (len < 8 && name[len] != 0) ++len;
    return strlen(wanted) == len && _strnicmp(reinterpret_cast<const char*>(name), wanted, len) == 0;
}

const char* ResolveSectionName(const char* sectionName) {
    return (sectionName && *sectionName) ? sectionName : kDefaultSection;
}

const IMAGE_NT_HEADERS* GetNTHeaders(HMODULE module) {
    if (!module) return nullptr;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const BYTE*>(module) + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE ? nt : nullptr;
}

size_t GetImageSize(HMODULE module) {
    const IMAGE_NT_HEADERS* nt = GetNTHeaders(module);
    return nt ? nt->OptionalHeader.SizeOfImage : 0;
}

} // namespace

bool ParsePattern(const std::string& text, BytePattern& out) {
    BytePattern parsed;
    const size_t n = text.size();
    size_t i = 0;
    while (i < n) {
        const char c = text[i];
        if (IsSeparator(c)) { ++i; continue; }
        if (c == '#' || (c == '/' && i + 1 < n && text[i + 1] == '/')) {   // 注释到行尾
            while (i < n && text[i] != '\n') ++i;
            continue;
        }
        BYTE value = 0;
        char kind = 'x';
        if (!ReadByte(text, i, value, kind)) return false;
        parsed.bytes.push_back(value);
        parsed.mask.push_back(kind);
    }
    if (parsed.mask.empty()) return false;
    out = std::move(parsed);
    return true;
}

std::pair<std::vector<BYTE>, std::string> ParsePattern(const std::string& text) {
    BytePattern parsed;
    if (!ParsePattern(text, parsed)) return {};
    return { std::move(parsed.bytes), std::move(parsed.mask) };
}

DWORD_PTR FindPattern(HMODULE module, const BytePattern& pattern, const char* sectionName) {
    if (!module || pattern.Empty() || pattern.bytes.size() != pattern.mask.size()) return 0;
    const IMAGE_NT_HEADERS* nt = GetNTHeaders(module);
    if (!nt) return 0;

    const char* wanted = ResolveSectionName(sectionName);
    const IMAGE_SECTION_HEADER* sections = IMAGE_FIRST_SECTION(nt);
    const BYTE* base = reinterpret_cast<const BYTE*>(module);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const IMAGE_SECTION_HEADER& section = sections[i];
        if (!SectionNameEquals(section.Name, wanted)) continue;
        const size_t sectionSize = section.Misc.VirtualSize ? section.Misc.VirtualSize : section.SizeOfRawData;
        const size_t length = pattern.Size();
        if (sectionSize < length) return 0;                 // 防止 size - length 下溢
        const BYTE* begin = base + section.VirtualAddress;
        const BYTE* last = begin + (sectionSize - length);  // 最后一个可能的起点（含）
        for (const BYTE* p = begin; p <= last; ++p) {
            if (MatchAt(p, pattern.bytes.data(), pattern.mask.c_str(), length)) return reinterpret_cast<DWORD_PTR>(p);
        }
        return 0;                                           // 与旧行为一致：只搜第一个同名节
    }
    return 0;
}

DWORD_PTR FindPattern(HMODULE module, const BYTE* bytes, const char* mask, const char* sectionName) {
    if (!bytes || !mask) return 0;
    BytePattern pattern;
    pattern.mask.assign(mask);
    pattern.bytes.assign(bytes, bytes + pattern.mask.size());
    return FindPattern(module, pattern, sectionName);
}

LPVOID GetPatternAddr(HMODULE module, const std::string& text, int offset, const char* sectionName) {
    BytePattern pattern;
    if (!ParsePattern(text, pattern)) return nullptr;
    const DWORD_PTR hit = FindPattern(module, pattern, sectionName);
    if (!hit) return nullptr;

    const size_t imageSize = GetImageSize(module);
    if (!imageSize) return nullptr;
    const INT_PTR imageBegin = reinterpret_cast<INT_PTR>(module);
    const INT_PTR target = static_cast<INT_PTR>(hit) + offset;
    if (target < imageBegin || target >= imageBegin + static_cast<INT_PTR>(imageSize)) return nullptr;
    return reinterpret_cast<LPVOID>(target);
}

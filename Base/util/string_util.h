#ifndef BASE_UTIL_STRING_UTIL_H_
#define BASE_UTIL_STRING_UTIL_H_

#include <cstdint>
#include <string>
#include <vector>
#include "base/base_export.h"
#include "base/base_types.h"
#include "base/util/unicode.h"

namespace nbase
{
// 正向取中间文本（wstring 版本）
bool ExtractMiddleText(std::wstring& szInput, size_t startPos, const std::wstring& prefix, const std::wstring& suffix);

// 正向取中间文本（string 版本）
bool ExtractMiddleText(std::string& szInput, size_t startPos, const std::string& prefix, const std::string& suffix);

// 倒着取中间文本（wstring 版本）
bool ExtractMiddleTextReverse(std::wstring& szInput, size_t startPos, const std::wstring& prefix, const std::wstring& suffix);

// 倒着取中间文本（string 版本）
bool ExtractMiddleTextReverse(std::string& szInput, size_t startPos, const std::string& prefix, const std::string& suffix);

// 格式化字符串

/// <summary>
/// 使用格式化字符串生成 std::string
/// </summary>
/// <param name="format">格式化字符串</param>
/// <param name="...">可变参数，需与 format 匹配</param>
/// <returns>格式化后的字符串</returns>
BASE_EXPORT std::string StringPrintf(const char* format, ...);

/// <summary>
/// 使用格式化字符串生成 std::wstring
/// </summary>
/// <param name="format">格式化宽字符串</param>
/// <param name="...">可变参数，需与 format 匹配</param>
/// <returns>格式化后的宽字符串</returns>
BASE_EXPORT std::wstring StringPrintf(const wchar_t* format, ...);

/// <summary>
/// 使用格式化字符串生成 std::string，并写入 output
/// </summary>
/// <param name="output">用于接收格式化结果的字符串</param>
/// <param name="format">格式化字符串</param>
/// <param name="...">可变参数，需与 format 匹配</param>
/// <returns>output 的引用</returns>
BASE_EXPORT const std::string& StringPrintf(std::string& output, const char* format, ...);

/// <summary>
/// 使用格式化宽字符串生成 std::wstring，并写入 output
/// </summary>
/// <param name="output">用于接收格式化结果的宽字符串</param>
/// <param name="format">格式化宽字符串</param>
/// <param name="...">可变参数，需与 format 匹配</param>
/// <returns>output 的引用</returns>
BASE_EXPORT const std::wstring& StringPrintf(std::wstring& output, const wchar_t* format, ...);

/// <summary>
/// 使用 va_list 格式化字符串并写入 output
/// </summary>
/// <param name="output">用于接收格式化结果的字符串</param>
/// <param name="format">格式化字符串</param>
/// <param name="ap">可变参数列表</param>
BASE_EXPORT void StringPrintfV(std::string& output, const char* format, va_list ap);

/// <summary>
/// 使用 va_list 格式化宽字符串并写入 output
/// </summary>
/// <param name="output">用于接收格式化结果的宽字符串</param>
/// <param name="format">格式化宽字符串</param>
/// <param name="ap">可变参数列表</param>
BASE_EXPORT void StringPrintfV(std::wstring& output, const wchar_t* format, va_list ap);

// 格式化字符串并将结果追加到已有字符串
/// <summary>
/// 使用格式化字符串生成结果并追加到 output
/// </summary>
/// <param name="output">要追加结果的字符串</param>
/// <param name="format">格式化字符串</param>
/// <param name="...">可变参数，需与 format 匹配</param>
BASE_EXPORT void StringAppendF(std::string& output, const char* format, ...);

/// <summary>
/// 使用格式化宽字符串生成结果并追加到 output
/// </summary>
/// <param name="output">要追加结果的宽字符串</param>
/// <param name="format">格式化宽字符串</param>
/// <param name="...">可变参数，需与 format 匹配</param>
BASE_EXPORT void StringAppendF(std::wstring& output, const wchar_t* format, ...);

/// <summary>
/// 使用 va_list 格式化字符串并将结果追加到 output
/// </summary>
/// <param name="output">要追加结果的字符串</param>
/// <param name="format">格式化字符串</param>
/// <param name="ap">可变参数列表</param>
BASE_EXPORT void StringAppendV(std::string& output, const char* format, va_list ap);

/// <summary>
/// 使用 va_list 格式化宽字符串并将结果追加到 output
/// </summary>
/// <param name="output">要追加结果的宽字符串</param>
/// <param name="format">格式化宽字符串</param>
/// <param name="ap">可变参数列表</param>
BASE_EXPORT void StringAppendV(std::wstring& output, const wchar_t* format, va_list ap);

// 按 delimitor 中的任意字符分割出所有 token
/// <summary>
/// 按分隔字符集合分割字符串，返回所有 token
/// </summary>
/// <param name="input">待分割的字符串</param>
/// <param name="delimitor">分隔字符集合，其中任意字符均可作为分隔符</param>
/// <returns>分割得到的 token 列表</returns>
BASE_EXPORT std::vector<std::string> StringTokenize(const char* input, const char* delimitor);

/// <summary>
/// 按分隔字符集合分割宽字符串，返回所有 token
/// </summary>
/// <param name="input">待分割的宽字符串</param>
/// <param name="delimitor">分隔字符集合，其中任意字符均可作为分隔符</param>
/// <returns>分割得到的 token 列表</returns>
BASE_EXPORT std::vector<std::wstring> StringTokenize(const wchar_t* input, const wchar_t* delimitor);

/// <summary>
/// 按分隔字符集合分割 std::string，返回所有 token
/// </summary>
BASE_EXPORT std::vector<std::string> StringTokenize(const std::string& input,
                                                   const std::string& delimitor);

/// <summary>
/// 按分隔字符集合分割字符串，并将 token 写入 output
/// </summary>
/// <param name="input">待分割的字符串</param>
/// <param name="delimitor">分隔字符集合，其中任意字符均可作为分隔符</param>
/// <param name="output">用于接收 token 的列表</param>
/// <returns>分割得到的 token 数量</returns>
BASE_EXPORT int StringTokenize(const std::string& input, const std::string& delimitor, std::vector<std::string>& output);

/// <summary>
/// 按分隔字符集合分割宽字符串，并将 token 写入 output
/// </summary>
/// <param name="input">待分割的宽字符串</param>
/// <param name="delimitor">分隔字符集合，其中任意字符均可作为分隔符</param>
/// <param name="output">用于接收 token 的列表</param>
/// <returns>分割得到的 token 数量</returns>
BASE_EXPORT int StringTokenize(const std::wstring& input, const std::wstring& delimitor, std::vector<std::wstring>& output);

// 将字符串中所有 find 替换为 replace
/// <summary>
/// 将 output 中所有 find 子串替换为 replace
/// </summary>
/// <param name="find">要查找的子串</param>
/// <param name="replace">用于替换的子串</param>
/// <param name="output">待处理并接收结果的字符串</param>
/// <returns>替换次数</returns>
BASE_EXPORT size_t StringReplaceAll(const std::string& find, const std::string& replace, std::string& output);

/// <summary>
/// 将 output 中所有 find 宽子串替换为 replace
/// </summary>
/// <param name="find">要查找的宽子串</param>
/// <param name="replace">用于替换的宽子串</param>
/// <param name="output">待处理并接收结果的宽字符串</param>
/// <returns>替换次数</returns>
BASE_EXPORT size_t StringReplaceAll(const std::wstring& find, const std::wstring& replace, std::wstring& output);

/// <summary>
/// 将 source 中所有 old_value 子串替换为 new_value，结果写入新分配的 C 字符串
///
/// 与 StringReplaceAll 的区别只在于接口形态：直接吃 / 吐 C 字符串，
/// 便于调用方把结果交给只认 char* / wchar_t* 的 Windows API。
/// </summary>
/// <param name="source">原字符串，不能为 nullptr</param>
/// <param name="old_value">被替换的子串；为空时不做替换，直接复制 source</param>
/// <param name="new_value">用于替换的子串</param>
/// <returns>malloc 分配的新字符串，调用方负责 free()；参数为空或分配失败返回 nullptr</returns>
BASE_EXPORT char* C_StringReplaceAll(const char* source, const char* old_value, const char* new_value);

/// <summary>
/// C_StringReplaceAll 的宽字符版本，语义与返回值所有权相同
/// </summary>
BASE_EXPORT wchar_t* C_StringReplaceAll(const wchar_t* source, const wchar_t* old_value, const wchar_t* new_value);

// 以可读的十六进制格式输出二进制数据
/// <summary>
/// 将二进制数据转换为十六进制字符串并写入 output
/// </summary>
/// <param name="binary">二进制数据缓冲区</param>
/// <param name="length">二进制数据长度，单位字节</param>
/// <param name="output">用于接收十六进制字符串的输出</param>
BASE_EXPORT void BinaryToHexString(const void* binary, size_t length, std::string& output);

/// <summary>
/// 将二进制数据转换为十六进制字符串
/// </summary>
/// <param name="binary">二进制数据缓冲区</param>
/// <param name="length">二进制数据长度，单位字节</param>
/// <returns>十六进制字符串</returns>
BASE_EXPORT std::string BinaryToHexString(const void* binary, size_t length);

/// <summary>
/// 将字符串中的二进制数据转换为十六进制字符串
/// </summary>
/// <param name="binary">包含二进制数据的字符串</param>
/// <returns>十六进制字符串</returns>
BASE_EXPORT std::string BinaryToHexString(const std::string& binary);

/// <summary>
/// 将字符串原地转换为小写
/// </summary>
/// <param name="str">待转换的字符串</param>
BASE_EXPORT void LowerString(std::string& str);

/// <summary>
/// 将宽字符串原地转换为小写
/// </summary>
/// <param name="str">待转换的宽字符串</param>
BASE_EXPORT void LowerString(std::wstring& str);

/// <summary>
/// 将字符串原地转换为大写
/// </summary>
/// <param name="str">待转换的字符串</param>
BASE_EXPORT void UpperString(std::string& str);

/// <summary>
/// 将宽字符串原地转换为大写
/// </summary>
/// <param name="str">待转换的宽字符串</param>
BASE_EXPORT void UpperString(std::wstring& str);

/// <summary>
/// 返回转换为小写后的新字符串
/// </summary>
/// <param name="src">源字符串</param>
/// <returns>小写字符串</returns>
BASE_EXPORT std::string MakeLowerString(const std::string& src);

/// <summary>
/// 返回转换为小写后的新宽字符串
/// </summary>
/// <param name="src">源宽字符串</param>
/// <returns>小写宽字符串</returns>
BASE_EXPORT std::wstring MakeLowerString(const std::wstring& src);

/// <summary>
/// 返回转换为大写后的新字符串
/// </summary>
/// <param name="src">源字符串</param>
/// <returns>大写字符串</returns>
BASE_EXPORT std::string MakeUpperString(const std::string& src);

/// <summary>
/// 返回转换为大写后的新宽字符串
/// </summary>
/// <param name="src">源宽字符串</param>
/// <returns>大写宽字符串</returns>
BASE_EXPORT std::wstring MakeUpperString(const std::wstring& src);

// ============================ 通用字符串工具 ============================
/// <summary>
/// ASCII 大小写不敏感比较（非 ASCII 字节按原值比较）
/// </summary>
BASE_EXPORT bool StringEqualsIgnoreCase(const std::string& left,
                                        const std::string& right);

/// <summary>
/// ASCII 大小写不敏感前缀判断（非 ASCII 字节按原值比较）
/// </summary>
BASE_EXPORT bool StringStartsWithNoCase(const std::string& value,
                                        const std::string& prefix);

/// <summary>
/// 返回去除首尾空白后的新字符串
/// </summary>
BASE_EXPORT std::string StringTrimCopy(const std::string& input);

/// <summary>
/// 解析无符号十进制 64 位整数；要求整个字符串均为数字
/// </summary>
BASE_EXPORT bool StringToUInt64(const std::string& text, uint64_t& value);

/// <summary>
/// 将无符号整数转换为小写十六进制字符串（无 0x 前缀）
/// </summary>
BASE_EXPORT std::string StringToHex(uint64_t value);

/// <summary>
/// 校验 std::string 是否为合法 UTF-8
/// </summary>
BASE_EXPORT bool StringIsValidUtf8(const std::string& input);

// 将十六进制字符串转换为二进制
// 函数会持续转换输入流中的字符，直到输入结束或发生错误
/// <summary>
/// 将十六进制字符序列转换为二进制数据并写入 output
/// </summary>
/// <param name="input">十六进制字符输入缓冲区</param>
/// <param name="length">输入字符长度</param>
/// <param name="output">用于接收二进制数据的输出</param>
/// <returns>实际转换并写入的字节数；遇到非法字符时停止转换</returns>
BASE_EXPORT int HexStringToBinary(const char* input, size_t length, std::string& output);

/// <summary>
/// 将十六进制字符串转换为二进制数据
/// </summary>
/// <param name="input">十六进制字符串</param>
/// <returns>转换得到的二进制数据字符串</returns>
BASE_EXPORT std::string HexStringToBinary(const std::string& input);

// 将十六进制字符转换为十进制 8 位有符号整数
// 如果 c 不是十六进制字符，则返回 -1
/// <summary>
/// 将单个十六进制字符转换为对应数值
/// </summary>
/// <param name="c">待转换的字符</param>
/// <returns>十六进制字符对应的 0~15 数值；非法字符返回 -1</returns>
BASE_EXPORT char HexCharToInt8(char c);

// 以下函数用于在 UTF-8、UTF-16 和 UTF-32 编码之间转换
/// <summary>
/// 将 UTF-8 字符串转换为 UTF-16 宽字符串
/// </summary>
/// <param name="utf8">UTF-8 字符缓冲区</param>
/// <param name="length">UTF-8 字符长度</param>
/// <returns>UTF-16 宽字符串</returns>
BASE_EXPORT std::wstring UTF8ToUTF16(const UTF8Char* utf8, size_t length);

/// <summary>
/// 将 UTF-16 宽字符串转换为 UTF-8 字符串
/// </summary>
/// <param name="utf16">UTF-16 字符缓冲区</param>
/// <param name="length">UTF-16 字符长度</param>
/// <returns>UTF-8 字符串</returns>
BASE_EXPORT std::string UTF16ToUTF8(const UTF16Char* utf16, size_t length);

/// <summary>
/// 将 UTF-8 字符串转换为 UTF-32 字符串
/// </summary>
/// <param name="utf8">UTF-8 字符缓冲区</param>
/// <param name="length">UTF-8 字符长度</param>
/// <returns>UTF-32 字符串</returns>
BASE_EXPORT std::basic_string<UTF32Char> UTF8ToUTF32(const UTF8Char* utf8, size_t length);

/// <summary>
/// 将 UTF-32 字符串转换为 UTF-8 字符串
/// </summary>
/// <param name="utf32">UTF-32 字符缓冲区</param>
/// <param name="length">UTF-32 字符长度</param>
/// <returns>UTF-8 字符串</returns>
BASE_EXPORT std::string UTF32ToUTF8(const UTF32Char* utf32, size_t length);

/// <summary>
/// 将 UTF-16 宽字符串转换为 UTF-32 字符串
/// </summary>
/// <param name="utf16">UTF-16 字符缓冲区</param>
/// <param name="length">UTF-16 字符长度</param>
/// <returns>UTF-32 字符串</returns>
BASE_EXPORT std::basic_string<UTF32Char> UTF16ToUTF32(const UTF16Char* utf16, size_t length);

/// <summary>
/// 将 UTF-32 字符串转换为 UTF-16 宽字符串
/// </summary>
/// <param name="utf32">UTF-32 字符缓冲区</param>
/// <param name="length">UTF-32 字符长度</param>
/// <returns>UTF-16 宽字符串</returns>
BASE_EXPORT std::wstring UTF32ToUTF16(const UTF32Char* utf32, size_t length);

/// <summary>
/// 将 UTF-8 字符串转换为 UTF-16 宽字符串
/// </summary>
/// <param name="utf8">UTF-8 字符串</param>
/// <returns>UTF-16 宽字符串</returns>
BASE_EXPORT std::wstring UTF8ToUTF16(const std::string& utf8);

/// <summary>
/// 将 UTF-16 宽字符串转换为 UTF-8 字符串
/// </summary>
/// <param name="utf16">UTF-16 宽字符串</param>
/// <returns>UTF-8 字符串</returns>
BASE_EXPORT std::string UTF16ToUTF8(const std::wstring& utf16);

/// <summary>
/// 将 UTF-8 字符串转换为 UTF-32 字符串
/// </summary>
/// <param name="utf8">UTF-8 字符串</param>
/// <returns>UTF-32 字符串</returns>
BASE_EXPORT std::basic_string<UTF32Char> UTF8ToUTF32(const std::string& utf8);

/// <summary>
/// 将 UTF-32 字符串转换为 UTF-8 字符串
/// </summary>
/// <param name="utf32">UTF-32 字符串</param>
/// <returns>UTF-8 字符串</returns>
BASE_EXPORT std::string UTF32ToUTF8(const std::basic_string<UTF32Char>& utf32);

/// <summary>
/// 将 UTF-16 宽字符串转换为 UTF-32 字符串
/// </summary>
/// <param name="utf16">UTF-16 宽字符串</param>
/// <returns>UTF-32 字符串</returns>
BASE_EXPORT std::basic_string<UTF32Char> UTF16ToUTF32(const std::wstring& utf16);

/// <summary>
/// 将 UTF-32 字符串转换为 UTF-16 宽字符串
/// </summary>
/// <param name="utf32">UTF-32 字符串</param>
/// <returns>UTF-16 宽字符串</returns>
BASE_EXPORT std::wstring UTF32ToUTF16(const std::basic_string<UTF32Char>& utf32);

// 以下函数用于校验编码流，例如 UTF-8、GBK、BIG5 等
/// <summary>
/// 创建 UTF-8 字符长度查找表
/// </summary>
/// <param name="table">用于接收 256 项 UTF-8 长度表的数组</param>
BASE_EXPORT void UTF8CreateLengthTable(unsigned table[256]);

/// <summary>
/// 校验缓冲区是否为合法的 UTF-8 流
/// </summary>
/// <param name="stream">待校验的数据流</param>
/// <param name="length">数据流长度，单位字节</param>
/// <returns>true：合法；false：非法</returns>
BASE_EXPORT bool ValidateUTF8Stream(const void* stream, unsigned length);

/// <summary>
/// 校验缓冲区是否为合法的 GB2312 流
/// </summary>
/// <param name="stream">待校验的数据流</param>
/// <param name="length">数据流长度，单位字节</param>
/// <returns>true：合法；false：非法</returns>
BASE_EXPORT bool ValidateGB2312Stream(const void* stream, unsigned length);

/// <summary>
/// 校验缓冲区是否为合法的 GBK 流
/// </summary>
/// <param name="stream">待校验的数据流</param>
/// <param name="length">数据流长度，单位字节</param>
/// <returns>true：合法；false：非法</returns>
BASE_EXPORT bool ValidateGBKStream(const void* stream, unsigned length);

/// <summary>
/// 校验缓冲区是否为合法的 BIG5 流
/// </summary>
/// <param name="stream">待校验的数据流</param>
/// <param name="length">数据流长度，单位字节</param>
/// <returns>true：合法；false：非法</returns>
BASE_EXPORT bool ValidateBIG5Stream(const void* stream, unsigned length);

// 去除首尾多余空白字符
/// <summary>
/// 返回去除左侧空白后的新字符串
/// </summary>
/// <param name="input">源字符串</param>
/// <returns>去除左侧空白后的字符串</returns>
BASE_EXPORT std::string StringTrimLeft(const char* input);

/// <summary>
/// 返回去除右侧空白后的新字符串
/// </summary>
/// <param name="input">源字符串</param>
/// <returns>去除右侧空白后的字符串</returns>
BASE_EXPORT std::string StringTrimRight(const char* input);

/// <summary>
/// 返回去除左右两侧空白后的新字符串
/// </summary>
/// <param name="input">源字符串</param>
/// <returns>去除左右两侧空白后的字符串</returns>
BASE_EXPORT std::string StringTrim(const char* input); /* both left and right */

/// <summary>
/// 原地去除字符串左侧空白，并返回其引用
/// </summary>
/// <param name="input">待处理的字符串</param>
/// <returns>input 的引用</returns>
BASE_EXPORT std::string& StringTrimLeft(std::string& input);

/// <summary>
/// 原地去除字符串右侧空白，并返回其引用
/// </summary>
/// <param name="input">待处理的字符串</param>
/// <returns>input 的引用</returns>
BASE_EXPORT std::string& StringTrimRight(std::string& input);

/// <summary>
/// 原地去除字符串左右两侧空白，并返回其引用
/// </summary>
/// <param name="input">待处理的字符串</param>
/// <returns>input 的引用</returns>
BASE_EXPORT std::string& StringTrim(std::string& input); /* both left and right */

/// <summary>
/// 返回去除左侧空白后的新宽字符串
/// </summary>
/// <param name="input">源宽字符串</param>
/// <returns>去除左侧空白后的宽字符串</returns>
BASE_EXPORT std::wstring StringTrimLeft(const wchar_t* input);

/// <summary>
/// 返回去除右侧空白后的新宽字符串
/// </summary>
/// <param name="input">源宽字符串</param>
/// <returns>去除右侧空白后的宽字符串</returns>
BASE_EXPORT std::wstring StringTrimRight(const wchar_t* input);

/// <summary>
/// 返回去除左右两侧空白后的新宽字符串
/// </summary>
/// <param name="input">源宽字符串</param>
/// <returns>去除左右两侧空白后的宽字符串</returns>
BASE_EXPORT std::wstring StringTrim(const wchar_t* input); /* both left and right */

/// <summary>
/// 原地去除宽字符串左侧空白，并返回其引用
/// </summary>
/// <param name="input">待处理的宽字符串</param>
/// <returns>input 的引用</returns>
BASE_EXPORT std::wstring& StringTrimLeft(std::wstring& input);

/// <summary>
/// 原地去除宽字符串右侧空白，并返回其引用
/// </summary>
/// <param name="input">待处理的宽字符串</param>
/// <returns>input 的引用</returns>
BASE_EXPORT std::wstring& StringTrimRight(std::wstring& input);

/// <summary>
/// 原地去除宽字符串左右两侧空白，并返回其引用
/// </summary>
/// <param name="input">待处理的宽字符串</param>
/// <returns>input 的引用</returns>
BASE_EXPORT std::wstring& StringTrim(std::wstring& input); /* both left and right */

BASE_EXPORT std::wstring GetRandomStringW(size_t len);

BASE_EXPORT std::string GetRandomString(size_t len);
}

#endif // BASE_UTIL_STRING_UTIL_H_

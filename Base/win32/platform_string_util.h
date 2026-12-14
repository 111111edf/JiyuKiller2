// Multi-byte strings and Unicode strings conversion, etc.

#ifndef BASE_PLATFORM_STRING_UTIL_H_
#define BASE_PLATFORM_STRING_UTIL_H_

#include "base/base_config.h"

#if defined(OS_WIN)

#include "base/base_export.h"
#include <string>

namespace nbase
{
namespace win32
{

// the following functions are used to convert encodings between MBCS and Unicode
BASE_EXPORT bool MBCSToUnicode(const char* input, std::wstring& output, int code_page = CP_UTF8);
BASE_EXPORT bool MBCSToUnicode(const std::string& input, std::wstring& output, int code_page = CP_UTF8);
BASE_EXPORT bool UnicodeToMBCS(const wchar_t* input, std::string& output, int code_page = CP_UTF8);
BASE_EXPORT bool UnicodeToMBCS(const std::wstring& input, std::string& output, int code_page = CP_UTF8);
BASE_EXPORT std::wstring MBCSToUnicode(const char* input, int code_page = CP_UTF8);
BASE_EXPORT std::string UnicodeToMBCS(const wchar_t* input, int code_page = CP_UTF8);
BASE_EXPORT std::wstring MBCSToUnicode(const std::string& input, int code_page = CP_UTF8);
BASE_EXPORT std::string UnicodeToMBCS(const std::wstring& input, int code_page = CP_UTF8);
} // namespace win32
} // namespace nbase

#endif // OS_WIN
#endif // BASE_PLATFORM_STRING_UTIL_H_

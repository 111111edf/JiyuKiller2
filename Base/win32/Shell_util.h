#ifndef BASE_WIN32_SHELL_UTIL_H_
#define BASE_WIN32_SHELL_UTIL_H_
#include "base/base_config.h"
#include <string>
#include <vector>
#ifdef OS_WIN
#include "base/base_export.h"
namespace nbase {
namespace win32 {
BASE_EXPORT bool OpenFolderAndSelectItems(const std::wstring& Dest, const std::vector<std::wstring>& Targets, DWORD Flag = NULL /* OFASI_* */ );
BASE_EXPORT bool OpenFolderAndSelectItem(const std::wstring& Target, DWORD Flag = NULL /* OFASI_* */ );
BASE_EXPORT std::wstring GetFileDescription(const std::wstring& filePath);

}
}
#endif // OS_WIN

#endif // BASE_WIN32_DISPLAY_UTIL_H_
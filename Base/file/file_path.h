#ifndef BASE_FILE_FILE_PATH_H_
#define BASE_FILE_FILE_PATH_H_

#include <string>

namespace nbase
{

#if defined(OS_POSIX)
typedef std::string PathString;
typedef char* CPathString;
typedef const char* CCPathString;
#define pathstrlen strlen
#define pathstrrchr strrchr
#define pathstrcpy strcpy_s
#elif defined(OS_WIN)
typedef std::wstring PathString;
typedef wchar_t* CPathString;
typedef const wchar_t* CCPathString;
#define pathstrlen wcslen
#define pathstrrchr wcsrchr
#define pathstrcpy wcscpy_s
#endif

typedef PathString::value_type PathChar;

} // namespace nbase

#endif // BASE_FILE_FILE_PATH_H_

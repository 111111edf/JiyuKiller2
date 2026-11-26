#include "Core/utils/Tool.h"
#include <ShlObj_core.h>
PWCHAR _GetKnownFolderPathAlloc(const GUID& rfid) {
    PWSTR pszPath = nullptr;
    HRESULT hr = SHGetKnownFolderPath(rfid, 0, NULL, &pszPath);
    if (FAILED(hr)) return nullptr;
    PWCHAR ret = nullptr;
    size_t length = wcslen(pszPath);
    if (!length) goto cleaner;
    ret = (PWCHAR)malloc((length + 1) * sizeof(wchar_t));
    if (!ret) goto cleaner;
    wcscpy_s(ret, length + 1, pszPath);
cleaner:
    CoTaskMemFree(pszPath);
    return ret;
}

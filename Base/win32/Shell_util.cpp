#include "Shell_util.h"
#ifdef OS_WIN
#include <ShlObj.h>
namespace nbase {
namespace win32 {
BASE_EXPORT bool OpenFolderAndSelectItems(const std::wstring& Dest, const std::vector<std::wstring>& Targets, DWORD Flag) {
	LPITEMIDLIST pidl = ::ILCreateFromPathW(Dest.c_str());
	if (!pidl) return false;
	std::vector<LPITEMIDLIST> apidl;
	for (auto& Target : Targets) {
		LPITEMIDLIST tid = ::ILCreateFromPathW(Target.c_str());
		if (!tid) continue;
		apidl.push_back(tid);
	}
	HRESULT hr = ::SHOpenFolderAndSelectItems(pidl, apidl.size(), (LPCITEMIDLIST*)apidl.data(), Flag);
	for (auto& apid : apidl) ILFree(apid);
	ILFree(pidl);
	return SUCCEEDED(hr);
}
BASE_EXPORT bool OpenFolderAndSelectItem(const std::wstring& Target, DWORD Flag) {
	LPITEMIDLIST pidl = ::ILCreateFromPathW(Target.c_str());
	if (!pidl) return false;
	HRESULT hr = ::SHOpenFolderAndSelectItems(pidl, NULL, NULL, Flag);
	ILFree(pidl);
	return SUCCEEDED(hr);
}
BASE_EXPORT std::wstring GetFileDescription(const std::wstring& filePath) {
	if (filePath.empty()) return std::wstring();
	DWORD dummy = 0;
	DWORD verSize = GetFileVersionInfoSizeW(filePath.c_str(), &dummy);
	if (!verSize) return std::wstring();

	PBYTE verData = (PBYTE)malloc(verSize);
	if (!verData) return L"";
	if (!GetFileVersionInfoW(filePath.c_str(), 0, verSize, verData)) {
		free(verData);
		return std::wstring();
	}

	struct LANGANDCODEPAGE { WORD wLanguage; WORD wCodePage; };
	LANGANDCODEPAGE* lpTranslate = nullptr;
	UINT cbTranslate = 0;

	if (!VerQueryValueW(verData, L"\\VarFileInfo\\Translation", (LPVOID*)(&lpTranslate), &cbTranslate) || cbTranslate < sizeof(LANGANDCODEPAGE) || !lpTranslate) {
		free(verData);
		return L"";
	}
	for (UINT i = 0; i < cbTranslate / sizeof(LANGANDCODEPAGE); ++i) {
		WCHAR subBlock[256];
		if (swprintf_s(subBlock, L"\\StringFileInfo\\%04x%04x\\FileDescription", lpTranslate[i].wLanguage, lpTranslate[i].wCodePage) < 0) continue;
		LPVOID lpBuffer = nullptr;
		UINT bufLen = 0;
		if (VerQueryValueW(verData, subBlock, &lpBuffer, &bufLen) && lpBuffer && bufLen > 1) {
			std::wstring ret = std::wstring((LPCWSTR)lpBuffer, bufLen - 1);
			free(verData);
			return ret;
		}
	}
	free(verData);
	return std::wstring();
}

}
}
#endif // OS_WIN

#include "ScriptCatalog.h"

#include <algorithm>
#include <windows.h>

namespace script {

bool ListScriptFiles(const std::wstring& scriptRoot, std::vector<ScriptFileInfo>* files, std::string* error) {
	if (!files) return false;
	files->clear();
	if (error) error->clear();
	if (scriptRoot.empty()) {
		if (error) *error = "脚本根目录为空";
		return false;
	}

	std::wstring root = scriptRoot;
	while (root.size() > 3 && (root.back() == L'\\' || root.back() == L'/')) root.pop_back();

	WIN32_FIND_DATAW data = {};
	const std::wstring pattern = root + L"\\*.lua";
	HANDLE handle = ::FindFirstFileW(pattern.c_str(), &data);
	if (handle == INVALID_HANDLE_VALUE) {
		const DWORD code = ::GetLastError();
		if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) return true;
		if (error) *error = "无法扫描脚本目录";
		return false;
	}

	do {
		if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
		ScriptFileInfo info;
		info.fileName = data.cFileName;
		info.fullPath = root + L"\\" + info.fileName;
		info.writeTime = (static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) |
						 static_cast<uint64_t>(data.ftLastWriteTime.dwLowDateTime);
		info.size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | static_cast<uint64_t>(data.nFileSizeLow);
		files->push_back(std::move(info));
	} while (::FindNextFileW(handle, &data));
	::FindClose(handle);

	std::sort(files->begin(), files->end(), [](const ScriptFileInfo& left, const ScriptFileInfo& right) {
		return left.fileName < right.fileName;
	});
	return true;
}

} // namespace script

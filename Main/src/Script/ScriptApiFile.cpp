#include "ScriptApiFile.h"

#include "ScriptApi.h"
#include "ScriptEngine.h"
#include "ScriptGuard.h"

#include "Base/file/file_util.h"
#include "Base/win32/platform_string_util.h"

#include <string>
#include <windows.h>

namespace script {
namespace {

constexpr int64_t kMaxFileBytes = 16 * 1024 * 1024;
constexpr int kMaxListEntries = 4096;

int FileRead(lua_State* L) {
	ScriptEngine* engine = Api::EngineOf(L);
	if (!engine) return Api::PushError(L, "脚本引擎不存在");
	std::string input;
	if (!Api::ReadString(L, 1, &input)) return Api::PushError(L, "read 的第一个参数必须是路径字符串");

	std::wstring path;
	std::string display;
	std::string key;
	std::string error;
	if (!Api::ResolvePath(*engine, input, &path, &display, &key, &error)) return Api::PushError(L, error);

	const std::string detail = "读取文件：" + display;
	if (!Api::Authorize(*engine, RiskKind::FileRead, key, detail, &error)) return Api::PushError(L, error);

	const int64_t size = nbase::GetFileSize(nbase::PathString(path));
	if (size < 0) return Api::PushError(L, "文件不存在或无法读取：" + display);
	if (size > kMaxFileBytes) return Api::PushError(L, "文件超过 16MB 读取上限：" + display);

	std::string content;
	if (!nbase::ReadFileToString(nbase::PathString(path), content)) {
		return Api::PushError(L, "读取文件失败：" + display);
	}
	lua_pushlstring(L, content.data(), content.size());
	return 1;
}

int FileWrite(lua_State* L) {
	ScriptEngine* engine = Api::EngineOf(L);
	if (!engine) return Api::PushError(L, "脚本引擎不存在");
	std::string input;
	std::string content;
	if (!Api::ReadString(L, 1, &input)) return Api::PushError(L, "write 的第一个参数必须是路径字符串");
	if (!Api::ReadString(L, 2, &content)) return Api::PushError(L, "write 的第二个参数必须是字符串");
	bool append = false;
	if (!lua_isnoneornil(L, 3)) {
		if (!Api::ReadBoolean(L, 3, &append)) return Api::PushError(L, "write 的第三个参数必须是布尔值");
	}
	if ((int64_t)content.size() > kMaxFileBytes) return Api::PushError(L, "写入内容超过 16MB 上限");

	std::wstring path;
	std::string display;
	std::string key;
	std::string error;
	if (!Api::ResolvePath(*engine, input, &path, &display, &key, &error)) return Api::PushError(L, error);

	const std::string detail = std::string(append ? "追加写入文件：" : "写入文件：") + display;
	if (!Api::Authorize(*engine, RiskKind::FileWrite, key, detail, &error)) return Api::PushError(L, error);

	if (append) {
		nbase::FileHandle handle;
		if (!handle.Open(nbase::PathString(path), nbase::FileOpenMode::kAppend)) {
			return Api::PushError(L, "无法打开文件：" + display);
		}
		if (!handle.WriteAll(content.data(), content.size())) {
			handle.Close();
			return Api::PushError(L, "写入文件失败：" + display);
		}
		handle.Close();
	}
	else if (nbase::WriteFile(nbase::PathString(path), content) < 0) {
		return Api::PushError(L, "写入文件失败：" + display);
	}

	lua_pushboolean(L, 1);
	return 1;
}

int FileExists(lua_State* L) {
	ScriptEngine* engine = Api::EngineOf(L);
	if (!engine) return Api::PushError(L, "脚本引擎不存在");
	std::string input;
	if (!Api::ReadString(L, 1, &input)) return Api::PushError(L, "exists 的第一个参数必须是路径字符串");

	std::wstring path;
	std::string display;
	std::string key;
	std::string error;
	if (!Api::ResolvePath(*engine, input, &path, &display, &key, &error)) return Api::PushError(L, error);

	const std::string detail = "检查路径是否存在：" + display;
	if (!Api::Authorize(*engine, RiskKind::FileRead, key, detail, &error)) return Api::PushError(L, error);

	const DWORD attributes = ::GetFileAttributesW(path.c_str());
	lua_pushboolean(L, attributes != INVALID_FILE_ATTRIBUTES ? 1 : 0);
	return 1;
}

int FileList(lua_State* L) {
	ScriptEngine* engine = Api::EngineOf(L);
	if (!engine) return Api::PushError(L, "脚本引擎不存在");
	std::string input;
	if (!Api::ReadString(L, 1, &input)) return Api::PushError(L, "list 的第一个参数必须是目录路径字符串");

	std::wstring path;
	std::string display;
	std::string key;
	std::string error;
	if (!Api::ResolvePath(*engine, input, &path, &display, &key, &error)) return Api::PushError(L, error);

	const std::string detail = "列出目录：" + display;
	if (!Api::Authorize(*engine, RiskKind::FileList, key, detail, &error)) return Api::PushError(L, error);

	std::wstring pattern = path;
	if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') pattern.push_back(L'\\');
	pattern += L'*';

	WIN32_FIND_DATAW data = {};
	HANDLE handle = ::FindFirstFileW(pattern.c_str(), &data);
	if (handle == INVALID_HANDLE_VALUE) {
		return Api::PushError(L, "无法列出目录：" + display);
	}

	lua_newtable(L);
	int index = 0;
	do {
		if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
		std::string name;
		if (!nbase::win32::UnicodeToMBCS(data.cFileName, name, CP_UTF8)) continue;
		lua_newtable(L);
		lua_pushlstring(L, name.data(), name.size());
		lua_setfield(L, -2, "name");
		lua_pushboolean(L, (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0);
		lua_setfield(L, -2, "is_dir");
		lua_rawseti(L, -2, ++index);
		if (index >= kMaxListEntries) break;
	} while (::FindNextFileW(handle, &data));
	::FindClose(handle);
	return 1;
}

} // namespace

bool RegisterFileApi(lua_State* L, ScriptEngine& engine, std::string* error) {
	(void)engine;
	lua_getglobal(L, "jk");
	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		if (error) *error = "jk 命名空间未创建";
		return false;
	}
	lua_newtable(L);
	Api::SetFunction(L, "read", FileRead);
	Api::SetFunction(L, "write", FileWrite);
	Api::SetFunction(L, "exists", FileExists);
	Api::SetFunction(L, "list", FileList);
	lua_setfield(L, -2, "file");
	lua_pop(L, 1);
	return true;
}

} // namespace script

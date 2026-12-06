#include "ScriptClasses.h"

#include "ScriptEngine.h"

#include "Base/win32/platform_string_util.h"
#include "Base/win32/process_util.h"
#include "lua/lua.hpp"
#include "luabridge/LuaBridge.h"

#include <cstdint>
#include <string>

namespace script {
namespace {

/// Lua 可见的 C++ 类示例与实用能力：jk.Process
class Process {
public:
	explicit Process(int64_t pid) : pid_(pid) {}

	int64_t GetPid() const { return pid_; }

	std::string GetName() const {
		if (pid_ <= 0 || pid_ > 0xFFFFFFFFLL) return std::string();
		const std::wstring name = nbase::win32::GetProcessName((DWORD)pid_);
		std::string utf8;
		if (!nbase::win32::UnicodeToMBCS(name, utf8, CP_UTF8)) return std::string();
		return utf8;
	}

	std::string GetPath() const {
		if (pid_ <= 0 || pid_ > 0xFFFFFFFFLL) return std::string();
		const std::wstring path = nbase::win32::GetProcessPath((DWORD)pid_);
		std::string utf8;
		if (!nbase::win32::UnicodeToMBCS(path, utf8, CP_UTF8)) return std::string();
		return utf8;
	}

	bool IsAlive() const {
		if (pid_ <= 0 || pid_ > 0xFFFFFFFFLL) return false;
		return nbase::win32::IsProcessIDValid((DWORD)pid_);
	}

private:
	int64_t pid_ = 0;
};

} // namespace

bool RegisterScriptClasses(lua_State* L, ScriptEngine& engine, std::string* error) {
	(void)engine;
	if (!L) {
		if (error) *error = "Lua 状态为空";
		return false;
	}
	try {
		luabridge::getGlobalNamespace(L)
			.beginNamespace("jk")
				.beginClass<Process>("Process")
					.addConstructor<void (*)(int64_t)>()
					.addFunction("pid", &Process::GetPid)
					.addFunction("name", &Process::GetName)
					.addFunction("path", &Process::GetPath)
					.addFunction("alive", &Process::IsAlive)
				.endClass()
			.endNamespace();
	}
	catch (const std::exception& ex) {
		if (error) *error = std::string("注册 C++ 类失败：") + ex.what();
		return false;
	}
	catch (...) {
		if (error) *error = "注册 C++ 类失败：未知异常";
		return false;
	}
	return true;
}

} // namespace script

#include "ScriptApi.h"

#include "Script/ScriptGuard.h"
#include "ScriptApiEvent.h"
#include "ScriptApiFile.h"
#include "ScriptApiHost.h"
#include "ScriptApiNet.h"
#include "ScriptApiTemplate.h"
#include "ScriptClasses.h"

#include "Base/win32/platform_string_util.h"
#include "logger/LiteLog.hpp"

#include <string>

namespace script {
namespace Api {
namespace {

int ApiPrint(lua_State* L) {
	std::string line;
	const int count = lua_gettop(L);
	for (int i = 1; i <= count; ++i) {
		size_t length = 0;
		const char* text = luaL_tolstring(L, i, &length);
		if (text) {
			if (i > 1) line += '\t';
			line.append(text, length);
		}
		lua_pop(L, 1);
	}
	LOG_INFO_T("SCRIPT", "%s", line.c_str());
	return 0;
}

bool EnsureNamespace(lua_State* L, const char* name, std::string* error) {
	lua_getglobal(L, name);
	if (lua_istable(L, -1)) {
		lua_pop(L, 1);
		return true;
	}
	lua_pop(L, 1);
	lua_newtable(L);
	lua_pushvalue(L, -1);
	lua_setglobal(L, name);
	lua_pop(L, 1);
	if (error) error->clear();
	return true;
}

bool IsAbsolutePath(const std::wstring& path) {
	if (path.size() >= 2 && path[1] == L':') return true;
	if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\') return true;
	if (!path.empty() && (path[0] == L'\\' || path[0] == L'/')) return true;
	return false;
}

} // namespace

ScriptEngine* EngineOf(lua_State* L) {
	if (!L) return nullptr;
	void* space = lua_getextraspace(L);
	return space ? *static_cast<ScriptEngine**>(space) : nullptr;
}

void SetFunction(lua_State* L, const char* name, lua_CFunction function) {
	lua_pushcfunction(L, function);
	lua_setfield(L, -2, name);
}

int PushError(lua_State* L, const std::string& message) {
	lua_pushnil(L);
	lua_pushlstring(L, message.data(), message.size());
	return 2;
}

bool ReadString(lua_State* L, int index, std::string* out) {
	if (!out || lua_type(L, index) != LUA_TSTRING) return false;
	size_t length = 0;
	const char* text = lua_tolstring(L, index, &length);
	if (!text) return false;
	out->assign(text, length);
	return true;
}

bool ReadInteger(lua_State* L, int index, int64_t* out) {
	if (!out || lua_type(L, index) != LUA_TNUMBER) return false;
	int isNumber = 0;
	const lua_Integer value = lua_tointegerx(L, index, &isNumber);
	if (!isNumber) return false;
	*out = (int64_t)value;
	return true;
}

bool ReadNumber(lua_State* L, int index, double* out) {
	if (!out || lua_type(L, index) != LUA_TNUMBER) return false;
	int isNumber = 0;
	const lua_Number value = lua_tonumberx(L, index, &isNumber);
	if (!isNumber) return false;
	*out = (double)value;
	return true;
}

bool ReadBoolean(lua_State* L, int index, bool* out) {
	if (!out || lua_type(L, index) != LUA_TBOOLEAN) return false;
	*out = lua_toboolean(L, index) != 0;
	return true;
}

bool ReadFieldString(lua_State* L, int tableIndex, const char* name, std::string* out, bool required,
					 std::string* error) {
	const int table = lua_absindex(L, tableIndex);
	lua_getfield(L, table, name);
	if (lua_isnil(L, -1)) {
		lua_pop(L, 1);
		if (required) {
			if (error) *error = std::string("缺少字段：") + name;
			return false;
		}
		return true;
	}
	if (!ReadString(L, -1, out)) {
		lua_pop(L, 1);
		if (error) *error = std::string("字段类型必须是字符串：") + name;
		return false;
	}
	lua_pop(L, 1);
	return true;
}

bool ReadFieldInteger(lua_State* L, int tableIndex, const char* name, int64_t* out, bool required,
					  std::string* error) {
	const int table = lua_absindex(L, tableIndex);
	lua_getfield(L, table, name);
	if (lua_isnil(L, -1)) {
		lua_pop(L, 1);
		if (required) {
			if (error) *error = std::string("缺少字段：") + name;
			return false;
		}
		return true;
	}
	if (!ReadInteger(L, -1, out)) {
		lua_pop(L, 1);
		if (error) *error = std::string("字段类型必须是整数：") + name;
		return false;
	}
	lua_pop(L, 1);
	return true;
}

bool ResolvePath(ScriptEngine& engine, const std::string& path, std::wstring* widePath, std::string* display,
				 std::string* key, std::string* error) {
	std::wstring given;
	if (!ScriptGuard::ToWidePath(path, &given)) {
		if (error) *error = "路径不是合法的 UTF-8 字符串";
		return false;
	}
	std::wstring full;
	if (IsAbsolutePath(given)) {
		full = given;
	}
	else {
		full = engine.ScriptRoot();
		if (!full.empty() && full.back() != L'\\' && full.back() != L'/') full.push_back(L'\\');
		full += given;
	}
	std::string fullUtf8;
	if (!nbase::win32::UnicodeToMBCS(full, fullUtf8, CP_UTF8)) {
		if (error) *error = "路径无法转换为 UTF-8";
		return false;
	}
	if (!ScriptGuard::NormalizePathKey(fullUtf8, key)) {
		if (error) *error = "无法规范化路径：" + fullUtf8;
		return false;
	}
	*widePath = std::move(full);
	*display = std::move(fullUtf8);
	return true;
}

bool Authorize(ScriptEngine& engine, RiskKind kind, const std::string& key, const std::string& detail,
			   std::string* error) {
	RiskRequest request;
	request.kind = kind;
	request.script = engine.CurrentScript();
	request.target = key;
	request.detail = detail;
	return engine.Guard().Authorize(request, error);
}

bool RegisterAll(ScriptEngine& engine, std::string* error) {
	if (error) error->clear();
	lua_State* L = engine.State();
	if (!L) {
		if (error) *error = "Lua 状态为空";
		return false;
	}
	if (!EnsureNamespace(L, "jk", error)) return false;

	lua_getglobal(L, "jk");
	lua_pushliteral(L, "1.0.0");
	lua_setfield(L, -2, "version");
	lua_pop(L, 1);

	// print 走宿主日志，避免写标准输出
	lua_pushcfunction(L, ApiPrint);
	lua_setglobal(L, "print");

	if (!RegisterHostApi(L, engine, error)) return false;
	if (!RegisterFileApi(L, engine, error)) return false;
	if (!engine.Net()->Register(L, error)) return false;
	if (!RegisterScriptClasses(L, engine, error)) return false;
	if (!RegisterEventApi(L, engine, error)) return false;

	// 事件类型扩展：在 ScriptEvents.cpp 的 [[事件扩展点]] 追加类型；事件模板见
	// ScriptEventTemplate.{h,cpp}，文档见 docs/12-script.md 第 8 节。

	// ======================= [[脚本 API 扩展点]] =======================
	// 新增 API 模块统一在这里注册；详细步骤见 ScriptApiTemplate.{h,cpp} 与 docs/12-script.md。
	//   1) 复制 ScriptApiTemplate.{h,cpp} 为 ScriptApiXxx.{h,cpp}，保持单领域；
	//   2) 把新 .h/.cpp 加入 Main.vcxproj 与 Main.vcxproj.filters；
	//   3) 在 ScriptApi.cpp 中包含新头文件；
	//   4) 在下方按顺序注册，失败必须 return false；
	//   5) 同步 docs/12-script.md 的 API 表，并保留函数上方的 `lua:` 参数标记。
	// 模板模块默认不注册；确认要启用时取消下一行注释：
	// if (!RegisterTemplateApi(L, engine, error)) return false;
	// ===================================================================
	return true;
}

} // namespace Api
} // namespace script

#include "ScriptSandbox.h"

#include "ScriptGuard.h"

#include "Base/file/file_util.h"
#include "Base/win32/platform_string_util.h"
#include "lua/lua.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace script {
namespace {

constexpr const char* kScriptRootKey = "jk.script.root";
constexpr size_t kMaxModuleBytes = 4 * 1024 * 1024;

void RemoveGlobal(lua_State* L, const char* name) {
	lua_pushnil(L);
	lua_setglobal(L, name);
}

void RemoveField(lua_State* L, int tableIndex, const char* name) {
	const int table = lua_absindex(L, tableIndex);
	lua_pushnil(L);
	lua_setfield(L, table, name);
}

bool IsSafeModuleName(const std::string& module) {
	if (module.empty() || module.size() > 256) return false;
	if (module.front() == '.' || module.back() == '.') return false;
	bool previousDot = false;
	for (const char ch : module) {
		const bool isAlpha = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
		const bool isDigit = (ch >= '0' && ch <= '9');
		if (ch == '.') {
			if (previousDot) return false;
			previousDot = true;
			continue;
		}
		previousDot = false;
		if (!isAlpha && !isDigit && ch != '_' && ch != '-') return false;
	}
	return true;
}

/// 受限 load：只接受字符串源码，强制文本模式，避免二进制 chunk 进入 VM
int RestrictedLoad(lua_State* L) {
	if (lua_type(L, 1) != LUA_TSTRING) {
		lua_pushnil(L);
		lua_pushliteral(L, "load 只接受字符串源码");
		return 2;
	}
	// 栈：chunk [, chunkname [, mode [, env]]] -> 只保留 chunk/chunkname
	lua_settop(L, 2);
	lua_pushvalue(L, lua_upvalueindex(1)); // chunk, chunkname, 原 load
	lua_insert(L, 1);                      // load, chunk, chunkname
	if (lua_isnoneornil(L, 3)) {
		lua_pop(L, 1);                     // load, chunk
		lua_pushliteral(L, "=(load)");     // load, chunk, chunkname
	}
	lua_pushliteral(L, "t");               // load, chunk, chunkname, mode
	lua_call(L, 3, 2);                     // 原 load 返回 function 或 nil, err
	return 2;
}

/// 把 package.loaded 表压栈（必要时创建）
void PushPackageLoaded(lua_State* L) {
	lua_getglobal(L, "package");
	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		lua_newtable(L);
		lua_pushvalue(L, -1);
		lua_setglobal(L, "package");
	}
	lua_getfield(L, -1, "loaded");
	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		lua_newtable(L);
		lua_pushvalue(L, -1);
		lua_setfield(L, -2, "loaded");
	}
	lua_remove(L, -2); // 只保留 loaded
}

/// 返回 false 时 error 为失败原因；此时栈状态由调用方恢复
bool DoRequire(lua_State* L, std::string* error) {
	if (lua_type(L, 1) != LUA_TSTRING) {
		*error = "require 的参数必须是模块名";
		return false;
	}
	size_t length = 0;
	const char* text = lua_tolstring(L, 1, &length);
	if (!text || length == 0) {
		*error = "require 的模块名为空";
		return false;
	}
	const std::string module(text, length);
	if (!IsSafeModuleName(module)) {
		*error = "非法的模块名：" + module + "（只允许字母、数字、下划线、连字符和点）";
		return false;
	}

	lua_getfield(L, LUA_REGISTRYINDEX, kScriptRootKey);
	if (!lua_isstring(L, -1)) {
		lua_pop(L, 1);
		*error = "脚本根目录未初始化";
		return false;
	}
	size_t rootLength = 0;
	const char* rootText = lua_tolstring(L, -1, &rootLength);
	const std::string root(rootText, rootLength);
	lua_pop(L, 1);

	std::wstring rootWide;
	if (!ScriptGuard::ToWidePath(root, &rootWide)) {
		*error = "脚本根目录不是合法的 UTF-8 路径";
		return false;
	}

	// 先查 package.loaded，避免重复执行
	PushPackageLoaded(L);
	lua_getfield(L, -1, module.c_str());
	if (!lua_isnil(L, -1)) {
		lua_remove(L, -2); // 移除 loaded
		return true;
	}
	lua_pop(L, 1); // 移除 nil

	std::string relative = module;
	for (char& ch : relative) {
		if (ch == '.') ch = '/';
	}
	relative += ".lua";
	const std::string full = root + "/" + relative;

	std::wstring fullWide;
	if (!ScriptGuard::ToWidePath(full, &fullWide)) {
		lua_pop(L, 1);
		*error = "模块路径不是合法的 UTF-8 路径";
		return false;
	}

	// 路径必须落在脚本根目录内（Normalize 后做前缀比较，避免 ../ 之类的穿越）
	std::string fullKey;
	std::string rootKey;
	if (!ScriptGuard::NormalizePathKey(full, &fullKey) || !ScriptGuard::NormalizePathKey(root, &rootKey)) {
		lua_pop(L, 1);
		*error = "无法规范化模块路径";
		return false;
	}
	const std::string rootPrefix = (!rootKey.empty() && rootKey.back() == '\\') ? rootKey : rootKey + "\\";
	if (fullKey != rootKey && fullKey.compare(0, rootPrefix.size(), rootPrefix) != 0) {
		lua_pop(L, 1);
		*error = "模块路径超出脚本根目录：" + full;
		return false;
	}

	std::string source;
	if (!nbase::ReadFileToString(nbase::PathString(fullWide), source)) {
		lua_pop(L, 1);
		*error = "无法读取模块文件：" + full;
		return false;
	}
	if (source.size() > kMaxModuleBytes) {
		lua_pop(L, 1);
		*error = "模块文件过大：" + full;
		return false;
	}

	lua_pop(L, 1); // 移除 loaded，稍后重新压入用于写缓存

	const std::string chunkName = "@" + full;
	if (luaL_loadbufferx(L, source.data(), source.size(), chunkName.c_str(), "t") != LUA_OK) {
		const char* message = lua_tostring(L, -1);
		*error = message ? message : "模块编译失败";
		lua_pop(L, 1);
		return false;
	}
	if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
		const char* message = lua_tostring(L, -1);
		*error = message ? message : "模块执行失败";
		lua_pop(L, 1);
		return false;
	}

	// 模块没有返回值时按 true 缓存
	if (lua_isnil(L, -1)) {
		lua_pop(L, 1);
		lua_pushboolean(L, 1);
	}

	PushPackageLoaded(L);      // loaded, result
	lua_pushvalue(L, -2);      // loaded, result, result
	lua_setfield(L, -2, module.c_str()); // loaded[module] = result
	lua_pop(L, 1);             // 移除 loaded，留下模块返回值
	return true;
}

int RestrictedRequire(lua_State* L) {
	const int top = lua_gettop(L);
	char message[1024] = { 0 };
	bool ok = false;
	{
		std::string error;
		ok = DoRequire(L, &error);
		if (!ok) {
			lua_settop(L, top);
			if (error.size() >= sizeof(message)) error.resize(sizeof(message) - 1);
			memcpy(message, error.data(), error.size());
			message[error.size()] = '\0';
		}
	}
	if (!ok) {
		lua_pushstring(L, message);
		return lua_error(L);
	}
	return 1;
}

} // namespace

bool ScriptSandbox::Apply(lua_State* L, std::string* error) {
	if (!L) {
		if (error) *error = "Lua 状态为空";
		return false;
	}

	// 直接触达宿主机文件/调试能力的库整体移除
	RemoveGlobal(L, "io");
	RemoveGlobal(L, "debug");
	RemoveGlobal(L, "loadfile");
	RemoveGlobal(L, "dofile");

	// os 只保留纯计算/时间函数
	lua_getglobal(L, "os");
	if (lua_istable(L, -1)) {
		const char* kRemoved[] = {
			"execute", "exit", "remove", "rename", "tmpname", "getenv", "setlocale"
		};
		for (const char* name : kRemoved) RemoveField(L, -1, name);
	}
	lua_pop(L, 1);

	// package：禁止加载本地动态库，清空搜索路径；
	// 同时清掉 package.loaded 里的 io/debug——只删全局表的话脚本仍能从这里取回引用
	lua_getglobal(L, "package");
	if (lua_istable(L, -1)) {
		RemoveField(L, -1, "loadlib");
		lua_pushliteral(L, "");
		lua_setfield(L, -2, "cpath");
		lua_pushliteral(L, "");
		lua_setfield(L, -2, "path");
		lua_newtable(L);
		lua_setfield(L, -2, "searchers");

		lua_getfield(L, -1, "loaded");
		if (lua_istable(L, -1)) {
			RemoveField(L, -1, "io");
			RemoveField(L, -1, "debug");
		}
		lua_pop(L, 1);
	}
	lua_pop(L, 1);

	// load：只允许文本 chunk
	lua_getglobal(L, "load");
	if (lua_isfunction(L, -1)) {
		lua_pushcclosure(L, RestrictedLoad, 1);
		lua_setglobal(L, "load");
	}
	else {
		lua_pop(L, 1);
		RemoveGlobal(L, "load");
	}

	return true;
}

bool ScriptSandbox::InstallRestrictedRequire(lua_State* L, const std::wstring& scriptRoot, std::string* error) {
	if (!L) {
		if (error) *error = "Lua 状态为空";
		return false;
	}
	std::string rootUtf8;
	if (!nbase::win32::UnicodeToMBCS(scriptRoot, rootUtf8, CP_UTF8) || rootUtf8.empty()) {
		if (error) *error = "脚本根目录无法转换为 UTF-8";
		return false;
	}
	lua_pushlstring(L, rootUtf8.data(), rootUtf8.size());
	lua_setfield(L, LUA_REGISTRYINDEX, kScriptRootKey);
	lua_pushcfunction(L, RestrictedRequire);
	lua_setglobal(L, "require");
	return true;
}

} // namespace script

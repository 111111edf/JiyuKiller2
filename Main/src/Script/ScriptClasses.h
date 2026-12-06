#pragma once

#include "lua/lua.hpp"

#include <string>

namespace script {

class ScriptEngine;

/// 注册 Lua 可见的 C++ 类：jk.Process
bool RegisterScriptClasses(lua_State* L, ScriptEngine& engine, std::string* error);

} // namespace script

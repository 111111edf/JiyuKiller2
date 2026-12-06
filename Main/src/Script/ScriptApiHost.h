#pragma once

#include "lua/lua.hpp"

#include <string>

namespace script {

class ScriptEngine;

/// jk.host：宿主能力（进程、注入、功能开关、远程命令）
bool RegisterHostApi(lua_State* L, ScriptEngine& engine, std::string* error);

} // namespace script

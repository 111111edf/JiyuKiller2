#pragma once

#include "lua/lua.hpp"

#include <string>

namespace script {

class ScriptEngine;

/// jk.file：受控文件访问，全部经过 ScriptGuard 授权
bool RegisterFileApi(lua_State* L, ScriptEngine& engine, std::string* error);

} // namespace script

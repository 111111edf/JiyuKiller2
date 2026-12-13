#pragma once

#include "lua/lua.hpp"

#include <string>

namespace script {

class ScriptEngine;

/// 固定的脚本事件 API：jk.event.register(eventType, callbackName) / jk.event.unregister(eventType)
/// 事件类型表与扩展方式见 ScriptEvents.{h,cpp}、ScriptEventTemplate.{h,cpp}、docs/12-script.md。
bool RegisterEventApi(lua_State* L, ScriptEngine& engine, std::string* error);

} // namespace script

#include "ScriptApiEvent.h"

#include "ScriptApi.h"
#include "ScriptEngine.h"
#include "ScriptEventBus.h"

namespace script {
namespace {

/// lua: jk.event.register(eventType: string, callbackName: string) -> boolean | nil, err:string
/// 参数：eventType（string，必须是 ScriptEvents.h 中已注册的事件类型）
///       callbackName（string，当前脚本模块表上的函数名，如 "OnMessage"）
/// 返回：true；失败返回 nil, err:string
int EventRegister(lua_State* L) {
	ScriptEngine* engine = Api::EngineOf(L);
	if (!engine) return Api::PushError(L, "脚本引擎不存在");

	std::string eventType;
	std::string callbackName;
	if (!Api::ReadString(L, 1, &eventType)) return Api::PushError(L, "register 的第一个参数必须是事件类型字符串");
	if (!Api::ReadString(L, 2, &callbackName)) return Api::PushError(L, "register 的第二个参数必须是回调函数名");

	std::string error;
	if (!engine->Events().Register(engine->CurrentScript(), eventType, callbackName, &error)) {
		return Api::PushError(L, error);
	}
	lua_pushboolean(L, 1);
	return 1;
}

/// lua: jk.event.unregister(eventType: string) -> boolean
/// 参数：eventType（string，已注册的事件类型）
/// 返回：true 表示确实删除了当前脚本的订阅；未注册返回 false
int EventUnregister(lua_State* L) {
	ScriptEngine* engine = Api::EngineOf(L);
	if (!engine) return Api::PushError(L, "脚本引擎不存在");

	std::string eventType;
	if (!Api::ReadString(L, 1, &eventType)) {
		return Api::PushError(L, "unregister 的参数必须是事件类型字符串");
	}
	lua_pushboolean(L, engine->Events().Unregister(engine->CurrentScript(), eventType) ? 1 : 0);
	return 1;
}

} // namespace

bool RegisterEventApi(lua_State* L, ScriptEngine& engine, std::string* error) {
	(void)engine;
	if (!L) {
		if (error) *error = "Lua 状态为空";
		return false;
	}
	lua_getglobal(L, "jk");
	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		if (error) *error = "jk 命名空间未创建";
		return false;
	}
	lua_newtable(L);
	Api::SetFunction(L, "register", EventRegister);
	Api::SetFunction(L, "unregister", EventUnregister);
	lua_setfield(L, -2, "event");
	lua_pop(L, 1);
	return true;
}

} // namespace script

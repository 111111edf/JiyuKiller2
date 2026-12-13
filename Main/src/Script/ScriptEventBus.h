#pragma once

#include "Script/ScriptTypes.h"

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace script {

class ScriptEngine;

/// <summary>
/// 脚本事件总线：维护“脚本 + 事件类型 -> 回调函数名”的订阅，
/// 并在 C++ 触发事件时调用对应脚本模块上的回调（点调用：function M.OnMessage(message, ...)）。
/// 每个脚本对每个事件类型最多一个回调；重复注册覆盖。
/// 非线程安全：所有调用必须在 UI 线程。
/// </summary>
class ScriptEventBus {
public:
	explicit ScriptEventBus(ScriptEngine& engine);

	ScriptEventBus(const ScriptEventBus&) = delete;
	ScriptEventBus& operator=(const ScriptEventBus&) = delete;

	/// 注册当前脚本对事件类型的回调；回调必须是当前模块表上的函数
	bool Register(const std::string& script, const std::string& eventType, const std::string& callback,
				  std::string* error);
	/// 取消当前脚本对事件类型的注册；未注册返回 false
	bool Unregister(const std::string& script, const std::string& eventType);
	/// 清理某个脚本的全部订阅（禁用/卸载脚本时调用）
	void ClearScript(const std::string& script);
	/// 清理全部订阅（引擎关闭时调用）
	void Clear();

	/// 触发事件：回调参数依次为 message、args...
	/// 事件类型未知返回 false；有回调执行失败返回 false 并写 error；0 个订阅视为成功。
	bool Emit(const std::string& eventType, const ScriptValue& message, const std::vector<ScriptValue>& args,
			  std::string* error);

	/// 当前事件类型的订阅快照：{脚本名, 回调名}
	std::vector<std::pair<std::string, std::string>> Subscriptions(const std::string& eventType) const;

private:
	ScriptEngine& engine_;
	// eventType -> (scriptName -> callbackName)
	std::map<std::string, std::map<std::string, std::string>> subscriptions_;
};

} // namespace script

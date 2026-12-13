#include "ScriptEventBus.h"

#include "ScriptEngine.h"
#include "ScriptEvents.h"

#include "logger/LiteLog.hpp"

#include <algorithm>

namespace script {

ScriptEventBus::ScriptEventBus(ScriptEngine& engine)
	: engine_(engine) {}

bool ScriptEventBus::Register(const std::string& script, const std::string& eventType, const std::string& callback,
							  std::string* error) {
	if (error) error->clear();
	if (!IsScriptEventTypeKnown(eventType)) {
		if (error) *error = "未知事件类型：" + eventType;
		return false;
	}
	if (!engine_.HasScript(script)) {
		if (error) *error = "脚本未加载：" + script;
		return false;
	}
	if (!engine_.HasModuleFunction(script, callback)) {
		if (error) *error = "脚本模块中没有回调函数：" + callback;
		return false;
	}
	subscriptions_[eventType][script] = callback;
	return true;
}

bool ScriptEventBus::Unregister(const std::string& script, const std::string& eventType) {
	auto it = subscriptions_.find(eventType);
	if (it == subscriptions_.end()) return false;
	const auto scriptIt = it->second.find(script);
	if (scriptIt == it->second.end()) return false;
	it->second.erase(scriptIt);
	if (it->second.empty()) subscriptions_.erase(it);
	return true;
}

void ScriptEventBus::ClearScript(const std::string& script) {
	for (auto it = subscriptions_.begin(); it != subscriptions_.end();) {
		it->second.erase(script);
		if (it->second.empty()) {
			it = subscriptions_.erase(it);
		}
		else {
			++it;
		}
	}
}

void ScriptEventBus::Clear() {
	subscriptions_.clear();
}

bool ScriptEventBus::Emit(const std::string& eventType, const ScriptValue& message,
						  const std::vector<ScriptValue>& args, std::string* error) {
	if (error) error->clear();
	if (!IsScriptEventTypeKnown(eventType)) {
		if (error) *error = "未知事件类型：" + eventType;
		return false;
	}

	std::vector<std::pair<std::string, std::string>> snapshot;
	auto it = subscriptions_.find(eventType);
	if (it != subscriptions_.end()) {
		for (const auto& entry : it->second) snapshot.emplace_back(entry.first, entry.second);
	}
	if (snapshot.empty()) return true;

	std::vector<ScriptValue> callArgs;
	callArgs.reserve(args.size() + 1);
	callArgs.push_back(message);
	for (const auto& arg : args) callArgs.push_back(arg);

	bool allOk = true;
	std::string firstError;
	for (const auto& entry : snapshot) {
		if (!engine_.HasScript(entry.first)) continue;
		std::string callError;
		if (!engine_.CallModule(entry.first, entry.second, callArgs, false, nullptr, &callError)) {
			LOG_WARN_T("SCRIPT", "event '%s' callback '%s' in '%s' failed: %s",
					   eventType.c_str(), entry.second.c_str(), entry.first.c_str(), callError.c_str());
			allOk = false;
			if (firstError.empty()) {
				firstError = "脚本 " + entry.first + " 的事件回调 " + entry.second + " 执行失败：" + callError;
			}
		}
	}
	if (!allOk && error) *error = firstError;
	return allOk;
}

std::vector<std::pair<std::string, std::string>> ScriptEventBus::Subscriptions(const std::string& eventType) const {
	std::vector<std::pair<std::string, std::string>> result;
	auto it = subscriptions_.find(eventType);
	if (it != subscriptions_.end()) {
		for (const auto& entry : it->second) result.emplace_back(entry.first, entry.second);
	}
	return result;
}

} // namespace script

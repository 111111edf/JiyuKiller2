#pragma once

#include <string>
#include <vector>

namespace script {

/// 脚本入口事件（模块表上的固定函数名，点调用：function M.OnEnable()）
inline constexpr const char* kScriptOnEnable = "OnEnable";
inline constexpr const char* kScriptOnDisable = "OnDisable";

/// 事件类型描述：name 是脚本注册时使用的字符串，description 供文档/日志
struct ScriptEventInfo {
	const char* name;
	const char* description;
};

/// 当前支持的事件类型（只读）
const std::vector<ScriptEventInfo>& GetScriptEventTypes();

/// 事件类型是否已注册（脚本 jk.event.register 会校验）
bool IsScriptEventTypeKnown(const std::string& type);

} // namespace script

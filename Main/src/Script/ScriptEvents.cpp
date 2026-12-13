#include "ScriptEvents.h"

#include <algorithm>

namespace script {

const std::vector<ScriptEventInfo>& GetScriptEventTypes() {
	static const std::vector<ScriptEventInfo> kTypes = {
		{ "message", "通用消息事件：EmitEvent(\"message\", message, args...)" },
		// ======================= [[事件扩展点]] =======================
		// 新增事件类型：
		//   1) 复制 ScriptEventTemplate.h/.cpp 为 ScriptEventXxx.h/.cpp；
		//   2) 把新事件类型名追加到本表（脚本 register 时用这个名字）；
		//   3) 在触发方调用 ScriptRuntime::EmitEvent("新类型", message, args...) 或
		//      模板里的 EmitXxxEvent；
		//   4) 同步 docs/12-script.md 的事件类型表。
		// 模板默认不启用；确认要启用时取消下一行注释：
		// { "template.event", "事件模板：复制 ScriptEventTemplate.h/.cpp 后启用" },
		// =============================================================
	};
	return kTypes;
}

bool IsScriptEventTypeKnown(const std::string& type) {
	const auto& types = GetScriptEventTypes();
	return std::any_of(types.begin(), types.end(), [&type](const ScriptEventInfo& info) {
		return type == info.name;
	});
}

} // namespace script

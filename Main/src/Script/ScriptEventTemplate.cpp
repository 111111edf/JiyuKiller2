// [[事件模板]] 复制本文件为新事件后改名/改事件类型，不要直接修改本文件。
// 详细步骤见 ScriptEventTemplate.h 与 docs/12-script.md 第 8 节。

#include "ScriptEventTemplate.h"

#include "ScriptEngine.h"

namespace script {

bool EmitTemplateEvent(ScriptEngine& engine, const ScriptValue& message, const std::vector<ScriptValue>& args) {
	return engine.EmitEvent(kTemplateEventType, message, args, nullptr);
}

} // namespace script

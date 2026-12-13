#pragma once

#include "Script/ScriptTypes.h"

#include <string>
#include <vector>

namespace script {

class ScriptEngine;

/// <summary>
/// [[事件模板]] 复制本文件为新事件，不要直接修改本文件。
///
/// 新增事件类型：
///   1. 复制 ScriptEventTemplate.{h,cpp} 为 ScriptEventXxx.{h,cpp}，改事件类型名；
///   2. 在 ScriptEvents.cpp 的 [[事件扩展点]] 表中追加事件类型名；
///   3. 在触发方调用 EmitXxxEvent（内部走 ScriptRuntime::EmitEvent / ScriptEngine::EmitEvent）；
///   4. 在 docs/12-script.md 的事件类型表新增一行。
///
/// 本模板默认不启用：事件类型没有登记在 ScriptEvents.cpp，Emit 会以“未知事件类型”拒绝。
/// 启用时取消 ScriptEvents.cpp 中对应行的注释，并在触发方调用 EmitTemplateEvent。
/// </summary>
inline constexpr const char* kTemplateEventType = "template.event";

/// 触发模板事件；默认因事件类型未注册而失败（用于演示扩展步骤）
bool EmitTemplateEvent(ScriptEngine& engine, const ScriptValue& message, const std::vector<ScriptValue>& args);

} // namespace script

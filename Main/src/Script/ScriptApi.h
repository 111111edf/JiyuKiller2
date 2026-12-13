#pragma once

#include "Script/ScriptEngine.h"

#include "lua/lua.hpp"

#include <string>

namespace script {

/// <summary>
/// 内置 API 的统一注册入口与注册期辅助函数。
/// 拆分：Host（宿主能力）、File（受控文件）、Net（受控网络）、Event（固定事件 API）、Classes（Lua 可见的 C++ 类）。
///
/// [[脚本 API 扩展点]]
///   新增模块：复制 ScriptApiTemplate.{h,cpp} -> 在 ScriptApi.cpp 的
///   [[脚本 API 扩展点]] 处注册 -> 同步 docs/12-script.md 的 API 表。
/// </summary>
namespace Api {

bool RegisterAll(ScriptEngine& engine, std::string* error);

/// 取创建该 VM 的引擎（存放在 Lua 的 extraspace）
ScriptEngine* EngineOf(lua_State* L);

/// 在栈顶表上设置函数
void SetFunction(lua_State* L, const char* name, lua_CFunction function);

/// 压入 nil + 错误信息，返回 2，便于 `return Api::PushError(...)`
int PushError(lua_State* L, const std::string& message);

bool ReadString(lua_State* L, int index, std::string* out);
bool ReadInteger(lua_State* L, int index, int64_t* out);
bool ReadNumber(lua_State* L, int index, double* out);
bool ReadBoolean(lua_State* L, int index, bool* out);

/// 读取表字段；返回 false 表示字段存在但类型不符（error 说明原因）
bool ReadFieldString(lua_State* L, int tableIndex, const char* name, std::string* out, bool required,
					 std::string* error);
bool ReadFieldInteger(lua_State* L, int tableIndex, const char* name, int64_t* out, bool required,
					  std::string* error);

/// 解析脚本给的 UTF-8 路径：相对路径基于 engine 的脚本根；输出绝对宽路径、展示文本、授权键
bool ResolvePath(ScriptEngine& engine, const std::string& path, std::wstring* widePath, std::string* display,
				 std::string* key, std::string* error);

/// 向 ScriptGuard 申请一次授权（脚本名取 engine 当前脚本）
bool Authorize(ScriptEngine& engine, RiskKind kind, const std::string& key, const std::string& detail,
			   std::string* error);

} // namespace Api
} // namespace script

#pragma once

#include "lua/lua.hpp"

#include <string>

namespace script {

class ScriptEngine;

/// <summary>
/// [[脚本 API 模板]] 复制本文件为 ScriptApiXxx.{h,cpp} 后使用，不要直接修改本文件。
///
/// 与 ScriptApiHost / ScriptApiFile / ScriptApiNet / ScriptClasses 并列：
///   - 一个模块只负责一个领域，注册函数统一为 RegisterXxxApi(L, engine, error)；
///   - 在 ScriptApi.cpp 的 [[脚本 API 扩展点]] 处注册；
///   - 在 docs/12-script.md 的 API 表与扩展章节同步 Lua 参数标记。
///
/// 本模板默认不注册（ScriptApi.cpp 中对应调用被注释），不会污染 jk 命名空间。
/// Lua 调用约定（参数标记见 .cpp 中每个函数上方的 `lua:` 注释）：
///   jk.template.hello(name)                  name:string            -> string
///   jk.template.sum(a, b)                    a,b:number             -> number
///   jk.template.echo(options)                options:table          -> table
///   jk.template.fail()                                              -> nil, err:string
///   jk.template.read_text(path)              path:string            -> string | nil, err:string
/// </summary>
bool RegisterTemplateApi(lua_State* L, ScriptEngine& engine, std::string* error);

} // namespace script

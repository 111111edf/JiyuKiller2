#pragma once

#include <string>

struct lua_State;

namespace script {

/// <summary>
/// 脚本沙箱：
///   1. 删除会直接触达宿主机文件/进程/调试能力的标准库；
///   2. 把 load 限制为只编译文本 chunk；
///   3. 用只允许脚本根目录的 require 替换标准实现。
/// 所有外部文件/网络访问必须走 C++ API 层（ScriptApiFile / ScriptApiNet），
/// 由 ScriptGuard 统一询问用户。
/// </summary>
class ScriptSandbox {
public:
	static bool Apply(lua_State* L, std::string* error);
	static bool InstallRestrictedRequire(lua_State* L, const std::wstring& scriptRoot, std::string* error);
};

} // namespace script

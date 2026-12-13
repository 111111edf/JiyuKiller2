// [[脚本 API 模板]] 复制本文件为 ScriptApiXxx.cpp 后改名/改域名，不要直接修改本文件。
//
// 新增 API 的固定步骤：
//   1. 复制 ScriptApiTemplate.{h,cpp} -> ScriptApiXxx.{h,cpp}，只保留一个领域；
//   2. 把新 .h/.cpp 加入 Main.vcxproj 与 Main.vcxproj.filters；
//   3. 在 ScriptApi.cpp 中包含新头文件；
//   4. 在 ScriptApi.cpp 的 [[脚本 API 扩展点]] 处调用 RegisterXxxApi；
//   5. 在 docs/12-script.md 的 API 表新增一行，并写同样的 `lua:` 参数标记。
//
// 参数读取统一走 ScriptApi.h 的 Api::ReadString / ReadInteger / ReadNumber /
// ReadBoolean / ReadFieldString / ReadFieldInteger；失败返回 Api::PushError(L, "...")。

#include "ScriptApiTemplate.h"

#include "ScriptApi.h"
#include "ScriptGuard.h"

#include "Base/file/file_util.h"
#include "Base/win32/platform_string_util.h"

#include <string>

namespace script {
namespace {

/// lua: jk.template.hello(name: string) -> string
/// 参数：name（string，必填，UTF-8）
/// 返回：string；参数错误返回 nil, err:string
int TemplateHello(lua_State* L) {
	std::string name;
	if (!Api::ReadString(L, 1, &name)) return Api::PushError(L, "hello 的第一个参数必须是字符串");
	const std::string message = "hello, " + name;
	lua_pushlstring(L, message.data(), message.size());
	return 1;
}

/// lua: jk.template.sum(a: number, b: number) -> number
/// 参数：a、b（number，必填；整数或浮点）
/// 返回：number；参数错误返回 nil, err:string
int TemplateSum(lua_State* L) {
	double a = 0.0;
	double b = 0.0;
	if (!Api::ReadNumber(L, 1, &a)) return Api::PushError(L, "sum 的第一个参数必须是数字");
	if (!Api::ReadNumber(L, 2, &b)) return Api::PushError(L, "sum 的第二个参数必须是数字");
	lua_pushnumber(L, (lua_Number)(a + b));
	return 1;
}

/// lua: jk.template.echo(options: table { name: string, count: integer? }) -> table
/// 参数：options（table，必填）
///   name  （string，必填）
///   count （integer，可选，缺省 0）
/// 返回：table { name: string, count: integer }；参数错误返回 nil, err:string
int TemplateEcho(lua_State* L) {
	if (lua_type(L, 1) != LUA_TTABLE) return Api::PushError(L, "echo 的参数必须是表");
	std::string error;
	std::string name;
	if (!Api::ReadFieldString(L, 1, "name", &name, true, &error)) return Api::PushError(L, error);
	int64_t count = 0;
	if (!Api::ReadFieldInteger(L, 1, "count", &count, false, &error)) return Api::PushError(L, error);

	lua_newtable(L);
	lua_pushlstring(L, name.data(), name.size());
	lua_setfield(L, -2, "name");
	lua_pushinteger(L, (lua_Integer)count);
	lua_setfield(L, -2, "count");
	return 1;
}

/// lua: jk.template.fail() -> nil, err:string
/// 返回：固定失败；用于演示 Api::PushError 的错误返回约定
int TemplateFail(lua_State* L) {
	return Api::PushError(L, "template.fail：这是一个错误返回示例");
}

/// lua: jk.template.read_text(path: string) -> string | nil, err:string
/// 参数：path（string，必填；相对路径基于脚本根目录，绝对路径按原样规范化）
/// 返回：文件内容（UTF-8 字节串）；失败或用户拒绝返回 nil, err:string
/// 高风险模板：外部文件访问必须先 Api::ResolvePath -> Api::Authorize(FileRead)
int TemplateReadText(lua_State* L) {
	ScriptEngine* engine = Api::EngineOf(L);
	if (!engine) return Api::PushError(L, "脚本引擎不存在");

	std::string input;
	if (!Api::ReadString(L, 1, &input)) return Api::PushError(L, "read_text 的第一个参数必须是路径字符串");

	std::wstring path;
	std::string display;
	std::string key;
	std::string error;
	if (!Api::ResolvePath(*engine, input, &path, &display, &key, &error)) return Api::PushError(L, error);
	if (!Api::Authorize(*engine, RiskKind::FileRead, key, "模板读取文件：" + display, &error)) {
		return Api::PushError(L, error);
	}

	const int64_t size = nbase::GetFileSize(nbase::PathString(path));
	if (size < 0 || size > 16 * 1024 * 1024) return Api::PushError(L, "文件不存在或超过 16MB：" + display);
	std::string content;
	if (!nbase::ReadFileToString(nbase::PathString(path), content)) {
		return Api::PushError(L, "读取文件失败：" + display);
	}
	lua_pushlstring(L, content.data(), content.size());
	return 1;
}

} // namespace

bool RegisterTemplateApi(lua_State* L, ScriptEngine& engine, std::string* error) {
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
	Api::SetFunction(L, "hello", TemplateHello);
	Api::SetFunction(L, "sum", TemplateSum);
	Api::SetFunction(L, "echo", TemplateEcho);
	Api::SetFunction(L, "fail", TemplateFail);
	Api::SetFunction(L, "read_text", TemplateReadText);
	lua_setfield(L, -2, "template");
	lua_pop(L, 1);
	return true;
}

} // namespace script

#include "ScriptEngine.h"

#include "ScriptApi.h"
#include "ScriptApiNet.h"
#include "ScriptEvents.h"
#include "ScriptSandbox.h"

#include "Base/file/file_util.h"
#include "Base/win32/path_util.h"
#include "Base/win32/platform_string_util.h"
#include "logger/LiteLog.hpp"
#include "lua/lua.hpp"

#include <algorithm>
#include <windows.h>

namespace script {
namespace {

constexpr size_t kMaxScriptBytes = 8 * 1024 * 1024;

bool NormalizeWidePath(const std::wstring& path, std::wstring* normalized) {
	if (!normalized || path.empty()) return false;
	const DWORD required = ::GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
	if (required == 0) return false;
	std::wstring buffer(required + 1, L'\0');
	const DWORD written = ::GetFullPathNameW(path.c_str(), (DWORD)buffer.size(), buffer.data(), nullptr);
	if (written == 0 || written >= buffer.size()) return false;
	buffer.resize(written);
	if (buffer.size() > 3 && (buffer.back() == L'\\' || buffer.back() == L'/')) {
		if (!(buffer.size() == 3 && buffer[1] == L':')) buffer.pop_back();
	}
	*normalized = std::move(buffer);
	return true;
}

bool IsValidModuleName(const std::string& name) {
	if (name.empty() || name.size() > 128) return false;
	for (const unsigned char ch : name) {
		if (ch < 0x20 || ch == 0x7F) return false;
	}
	return true;
}

} // namespace

class ScriptEngine::ScopedExecuting {
public:
	ScopedExecuting(ScriptEngine& engine, bool* entered) : engine_(engine) {
		if (engine_.executing_) {
			if (entered) *entered = false;
			return;
		}
		engine_.executing_ = true;
		entered_ = true;
		if (entered) *entered = true;
	}
	~ScopedExecuting() {
		if (entered_) engine_.executing_ = false;
	}

	ScopedExecuting(const ScopedExecuting&) = delete;
	ScopedExecuting& operator=(const ScopedExecuting&) = delete;

private:
	ScriptEngine& engine_;
	bool entered_ = false;
};

ScriptEngine::ScriptEngine()
	: events_(*this) {}
ScriptEngine::~ScriptEngine() {
	Shutdown();
}

bool ScriptEngine::NormalizeRoot(const std::wstring& root, std::wstring* normalized) {
	return NormalizeWidePath(root, normalized);
}

bool ScriptEngine::Initialize(ScriptGuard& guard, std::shared_ptr<IScriptDispatcher> dispatcher,
							  const Options& options, std::string* error) {
	if (error) error->clear();
	if (state_) {
		if (error) *error = "脚本引擎已经初始化";
		return false;
	}
	if (!dispatcher) {
		if (error) *error = "缺少主线程投递器";
		return false;
	}

	guard_ = &guard;
	dispatcher_ = std::move(dispatcher);
	options_ = options;

	std::wstring root = options.scriptRoot;
	if (root.empty()) {
		root = nbase::win32::GetCurrentModuleDirectory();
		if (root.empty()) root = L".";
		if (!root.empty() && root.back() != L'\\' && root.back() != L'/') root += L'\\';
		root += L"scripts";
	}
	if (!NormalizeRoot(root, &options_.scriptRoot)) {
		if (error) *error = "脚本根目录无效";
		return false;
	}

	state_ = luaL_newstate();
	if (!state_) {
		if (error) *error = "无法创建 Lua 虚拟机";
		return false;
	}
	*static_cast<ScriptEngine**>(lua_getextraspace(state_)) = this;
	luaL_openlibs(state_);

	if (options_.sandbox) {
		if (!ScriptSandbox::Apply(state_, error)) {
			Shutdown();
			return false;
		}
	}
	if (!ScriptSandbox::InstallRestrictedRequire(state_, options_.scriptRoot, error)) {
		Shutdown();
		return false;
	}

	net_ = std::make_unique<ScriptApiNet>(*this);
	if (!Api::RegisterAll(*this, error)) {
		Shutdown();
		return false;
	}

	const std::string rootUtf8 = nbase::win32::UnicodeToMBCS(options_.scriptRoot.c_str(), CP_UTF8);
	LOG_INFO_T("SCRIPT", "engine initialized, root=%s", rootUtf8.c_str());
	return true;
}

void ScriptEngine::Shutdown() {
	if (net_) {
		net_->Shutdown();
		net_.reset();
	}
	events_.Clear();
	if (state_) {
		for (const auto& item : modules_) {
			luaL_unref(state_, LUA_REGISTRYINDEX, item.second);
		}
		modules_.clear();
		lua_close(state_);
		state_ = nullptr;
	}
	guard_ = nullptr;
	dispatcher_ = nullptr;
	executing_ = false;
	currentScript_.clear();
	lastError_.clear();
}

std::string ScriptEngine::TakeErrorTraceback() {
	if (!state_) return "Lua 状态为空";
	const char* message = lua_tostring(state_, -1);
	std::string result = message ? message : "未知的 Lua 错误";
	if (message) {
		luaL_traceback(state_, state_, message, 1);
		const char* trace = lua_tostring(state_, -1);
		if (trace) result = trace;
		lua_pop(state_, 1);
	}
	lua_pop(state_, 1);
	return result;
}

bool ScriptEngine::LoadScript(const std::string& name, const std::wstring& path, std::string* error) {
	if (error) error->clear();
	if (!state_) {
		if (error) *error = "脚本引擎尚未初始化";
		return false;
	}
	if (!IsValidModuleName(name)) {
		if (error) *error = "非法的模块名";
		return false;
	}
	if (path.empty()) {
		if (error) *error = "脚本路径为空";
		return false;
	}
	const int64_t size = nbase::GetFileSize(nbase::PathString(path));
	if (size < 0) {
		if (error) *error = "脚本文件不存在或无法访问";
		return false;
	}
	if ((uint64_t)size > kMaxScriptBytes) {
		if (error) *error = "脚本文件超过 8MB 上限";
		return false;
	}
	std::string source;
	if (!nbase::ReadFileToString(nbase::PathString(path), source)) {
		if (error) *error = "读取脚本文件失败";
		return false;
	}
	std::string pathUtf8;
	if (!nbase::win32::UnicodeToMBCS(path, pathUtf8, CP_UTF8)) {
		if (error) *error = "脚本路径无法转换为 UTF-8";
		return false;
	}
	return LoadChunk(name, source.data(), source.size(), "@" + pathUtf8, error);
}

bool ScriptEngine::LoadScriptSource(const std::string& name, const std::string& source, std::string* error) {
	if (error) error->clear();
	if (!state_) {
		if (error) *error = "脚本引擎尚未初始化";
		return false;
	}
	if (!IsValidModuleName(name)) {
		if (error) *error = "非法的模块名";
		return false;
	}
	if (source.size() > kMaxScriptBytes) {
		if (error) *error = "脚本源码超过 8MB 上限";
		return false;
	}
	return LoadChunk(name, source.data(), source.size(), "=" + name, error);
}

bool ScriptEngine::LoadChunk(const std::string& name, const char* data, size_t size, const std::string& chunkName,
							 std::string* error) {
	bool entered = false;
	ScopedExecuting executing(*this, &entered);
	if (!entered) {
		if (error) *error = "脚本引擎正忙（不允许重入）";
		return false;
	}

	const std::string previousScript = currentScript_;
	currentScript_ = name;
	const int top = lua_gettop(state_);

	if (luaL_loadbufferx(state_, data, size, chunkName.c_str(), "t") != LUA_OK) {
		lastError_ = TakeErrorTraceback();
		if (error) *error = lastError_;
		lua_settop(state_, top);
		currentScript_ = previousScript;
		LogError(lastError_);
		return false;
	}
	if (lua_pcall(state_, 0, 1, 0) != LUA_OK) {
		lastError_ = TakeErrorTraceback();
		if (error) *error = lastError_;
		lua_settop(state_, top);
		currentScript_ = previousScript;
		LogError(lastError_);
		return false;
	}

	if (lua_isnil(state_, -1)) {
		lua_pop(state_, 1);
		lua_newtable(state_);
	}
	else if (!lua_istable(state_, -1)) {
		lua_settop(state_, top);
		currentScript_ = previousScript;
		if (error) *error = "脚本必须返回 table 或 nil";
		return false;
	}

	const int reference = luaL_ref(state_, LUA_REGISTRYINDEX);
	auto existing = modules_.find(name);
	if (existing != modules_.end()) {
		luaL_unref(state_, LUA_REGISTRYINDEX, existing->second);
		existing->second = reference;
	}
	else {
		modules_.emplace(name, reference);
	}

	lua_settop(state_, top);
	currentScript_ = previousScript;
	lastError_.clear();
	return true;
}

bool ScriptEngine::UnloadScript(const std::string& name, std::string* error) {
	if (error) error->clear();
	if (!state_) {
		if (error) *error = "脚本引擎尚未初始化";
		return false;
	}
	if (net_) net_->CancelScriptRequests(name);
	events_.ClearScript(name);
	auto it = modules_.find(name);
	if (it == modules_.end()) return true;
	luaL_unref(state_, LUA_REGISTRYINDEX, it->second);
	modules_.erase(it);
	if (currentScript_ == name) currentScript_.clear();
	return true;
}

bool ScriptEngine::HasScript(const std::string& name) const {
	return modules_.find(name) != modules_.end();
}

bool ScriptEngine::EnableScript(const std::wstring& filePath, std::string* error) {
	std::string ignored;
	std::string* err = error ? error : &ignored;
	err->clear();
	if (!state_) {
		*err = "脚本引擎尚未初始化";
		return false;
	}
	const std::string module = ModuleNameFromPath(filePath);
	if (module.empty()) {
		*err = "无法从文件名得到合法的模块名";
		return false;
	}
	if (HasScript(module)) {
		*err = "脚本已经启用：" + module;
		return false;
	}

	std::string loadError;
	if (!LoadScript(module, filePath, &loadError)) {
		*err = loadError;
		return false;
	}
	if (!HasModuleFunction(module, kScriptOnEnable)) {
		UnloadScript(module, nullptr);
		*err = "脚本缺少启用事件 OnEnable：" + module;
		return false;
	}
	std::string callError;
	if (!CallModule(module, kScriptOnEnable, {}, false, nullptr, &callError)) {
		UnloadScript(module, nullptr);
		*err = callError;
		return false;
	}
	return true;
}

bool ScriptEngine::DisableScript(const std::wstring& filePath, std::string* error) {
	std::string ignored;
	std::string* err = error ? error : &ignored;
	err->clear();
	if (!state_) {
		*err = "脚本引擎尚未初始化";
		return false;
	}
	const std::string module = ModuleNameFromPath(filePath);
	if (module.empty()) {
		*err = "无法从文件名得到合法的模块名";
		return false;
	}
	if (!HasScript(module)) {
		*err = "脚本未启用：" + module;
		return false;
	}

	bool ok = true;
	std::string firstError;
	if (HasModuleFunction(module, kScriptOnDisable)) {
		std::string disableError;
		if (!CallModule(module, kScriptOnDisable, {}, false, nullptr, &disableError)) {
			ok = false;
			firstError = disableError;
		}
	}
	events_.ClearScript(module);
	std::string unloadError;
	if (!UnloadScript(module, &unloadError)) {
		ok = false;
		if (firstError.empty()) firstError = unloadError;
	}
	if (!ok) *err = firstError;
	return ok;
}

bool ScriptEngine::EmitEvent(const std::string& eventType, const ScriptValue& message,
							 const std::vector<ScriptValue>& args, std::string* error) {
	if (!state_) {
		if (error) *error = "脚本引擎尚未初始化";
		return false;
	}
	return events_.Emit(eventType, message, args, error);
}

bool ScriptEngine::HasModuleFunction(const std::string& module, const std::string& function) const {
	if (!state_ || module.empty() || function.empty()) return false;
	const auto it = modules_.find(module);
	if (it == modules_.end()) return false;
	lua_rawgeti(state_, LUA_REGISTRYINDEX, it->second);
	lua_getfield(state_, -1, function.c_str());
	const bool found = lua_isfunction(state_, -1) != 0;
	lua_pop(state_, 2);
	return found;
}

std::string ScriptEngine::ModuleNameFromPath(const std::wstring& filePath) const {
	nbase::PathString fileName;
	if (!nbase::FilePathApartFileName(nbase::PathString(filePath), fileName)) return std::string();
	const size_t dot = fileName.find_last_of(L'.');
	if (dot != nbase::PathString::npos && dot != 0) fileName.resize(dot);
	std::string utf8;
	if (!nbase::win32::UnicodeToMBCS(fileName, utf8, CP_UTF8)) return std::string();
	if (utf8.empty() || !IsValidModuleName(utf8)) return std::string();
	return utf8;
}

bool ScriptEngine::CallGlobal(const std::string& function, const std::vector<ScriptValue>& args,
							  std::vector<ScriptValue>* results, std::string* error) {
	if (error) error->clear();
	if (!state_) {
		if (error) *error = "脚本引擎尚未初始化";
		return false;
	}
	if (function.empty()) {
		if (error) *error = "函数名为空";
		return false;
	}

	bool entered = false;
	ScopedExecuting executing(*this, &entered);
	if (!entered) {
		if (error) *error = "脚本引擎正忙（不允许重入）";
		return false;
	}

	const std::string previousScript = currentScript_;
	currentScript_ = "<host>";
	const int top = lua_gettop(state_);
	lua_getglobal(state_, function.c_str());
	if (!lua_isfunction(state_, -1)) {
		lua_settop(state_, top);
		currentScript_ = previousScript;
		if (error) *error = "找不到全局函数：" + function;
		return false;
	}
	for (const auto& arg : args) {
		if (!arg.Push(state_)) {
			lua_settop(state_, top);
			currentScript_ = previousScript;
			if (error) *error = "无法把参数压入 Lua 栈";
			return false;
		}
	}
	const bool ok = CallOnStack(top, (int)args.size(), results, error);
	currentScript_ = previousScript;
	return ok;
}

bool ScriptEngine::CallModule(const std::string& module, const std::string& function,
							  const std::vector<ScriptValue>& args, bool withSelf,
							  std::vector<ScriptValue>* results, std::string* error) {
	if (error) error->clear();
	if (!state_) {
		if (error) *error = "脚本引擎尚未初始化";
		return false;
	}
	auto it = modules_.find(module);
	if (it == modules_.end()) {
		if (error) *error = "模块未加载：" + module;
		return false;
	}
	if (function.empty()) {
		if (error) *error = "函数名为空";
		return false;
	}

	bool entered = false;
	ScopedExecuting executing(*this, &entered);
	if (!entered) {
		if (error) *error = "脚本引擎正忙（不允许重入）";
		return false;
	}

	const std::string previousScript = currentScript_;
	currentScript_ = module;
	const int top = lua_gettop(state_);
	lua_rawgeti(state_, LUA_REGISTRYINDEX, it->second); // module

	if (withSelf) {
		lua_pushvalue(state_, -1);                    // module, self
		lua_getfield(state_, -2, function.c_str());   // module, self, func
		if (!lua_isfunction(state_, -1)) {
			lua_settop(state_, top);
			currentScript_ = previousScript;
			if (error) *error = "模块中没有函数：" + function;
			return false;
		}
		lua_insert(state_, -3); // func, module, self
		lua_remove(state_, -2); // func, self
	}
	else {
		lua_getfield(state_, -1, function.c_str()); // module, func
		if (!lua_isfunction(state_, -1)) {
			lua_settop(state_, top);
			currentScript_ = previousScript;
			if (error) *error = "模块中没有函数：" + function;
			return false;
		}
		lua_remove(state_, -2); // func
	}

	for (const auto& arg : args) {
		if (!arg.Push(state_)) {
			lua_settop(state_, top);
			currentScript_ = previousScript;
			if (error) *error = "无法把参数压入 Lua 栈";
			return false;
		}
	}
	const bool ok = CallOnStack(top, (int)args.size() + (withSelf ? 1 : 0), results, error);
	currentScript_ = previousScript;
	return ok;
}

bool ScriptEngine::CallOnStack(int base, int argumentCount, std::vector<ScriptValue>* results, std::string* error) {
	if (lua_pcall(state_, argumentCount, LUA_MULTRET, 0) != LUA_OK) {
		lastError_ = TakeErrorTraceback();
		if (error) *error = lastError_;
		lua_settop(state_, base);
		LogError(lastError_);
		return false;
	}

	if (results) {
		results->clear();
		const int count = lua_gettop(state_) - base;
		results->reserve(count > 0 ? count : 0);
		for (int i = 1; i <= count; ++i) {
			ScriptValue value;
			std::string valueError;
			if (!ScriptValue::FromStack(state_, base + i, &value, &valueError)) {
				lua_settop(state_, base);
				if (error) *error = "返回值转换失败：" + valueError;
				return false;
			}
			results->push_back(std::move(value));
		}
	}
	lua_settop(state_, base);
	lastError_.clear();
	return true;
}

int ScriptEngine::RetainFunction(lua_State* L, int index) {
	if (!state_ || !L || !lua_isfunction(L, index)) return LUA_NOREF;
	lua_pushvalue(L, index);
	return luaL_ref(L, LUA_REGISTRYINDEX);
}

void ScriptEngine::ReleaseFunction(int reference) {
	if (!state_ || reference < 0) return;
	luaL_unref(state_, LUA_REGISTRYINDEX, reference);
}

bool ScriptEngine::RunFunction(int reference, const std::vector<ScriptValue>& args, std::string* error) {
	if (error) error->clear();
	if (!state_) {
		if (error) *error = "脚本引擎尚未初始化";
		return false;
	}
	if (reference < 0) {
		if (error) *error = "回调函数引用无效";
		return false;
	}

	bool entered = false;
	ScopedExecuting executing(*this, &entered);
	if (!entered) {
		if (error) *error = "脚本引擎正忙（不允许重入）";
		return false;
	}

	const int top = lua_gettop(state_);
	lua_rawgeti(state_, LUA_REGISTRYINDEX, reference);
	if (!lua_isfunction(state_, -1)) {
		lua_settop(state_, top);
		if (error) *error = "回调对象不是函数";
		return false;
	}
	for (const auto& arg : args) {
		if (!arg.Push(state_)) {
			lua_settop(state_, top);
			if (error) *error = "无法把回调参数压入 Lua 栈";
			return false;
		}
	}
	const bool ok = CallOnStack(top, (int)args.size(), nullptr, error);
	return ok;
}

void ScriptEngine::LogError(const std::string& message) {
	if (message.empty()) return;
	LOG_ERROR_T("SCRIPT", "%s", message.c_str());
}

} // namespace script

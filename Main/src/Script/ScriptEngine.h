#pragma once

#include "Script/ScriptGuard.h"
#include "Script/ScriptTypes.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace script {

class ScriptApiNet;

/// <summary>
/// Lua 虚拟机与执行门面：
///   - 生命周期：Initialize 建立 VM、沙箱、内置 API；Shutdown 逆序释放；
///   - C++ 载入脚本：LoadScript / LoadScriptSource / UnloadScript；
///   - C++ 调用 Lua：CallGlobal / CallModule（含类方法，withSelf=true）；
///   - 异步回调：RetainFunction / RunFunction / ReleaseFunction。
/// 非线程安全：所有方法必须在创建它的线程（UI 线程）调用。
/// </summary>
class ScriptEngine {
public:
	struct Options {
		std::wstring scriptRoot; // 脚本根目录；为空时使用 &lt;程序目录&gt;\scripts
		bool sandbox = true;     // 是否裁剪标准库
	};

	ScriptEngine();
	~ScriptEngine();

	ScriptEngine(const ScriptEngine&) = delete;
	ScriptEngine& operator=(const ScriptEngine&) = delete;

	bool Initialize(ScriptGuard& guard, std::shared_ptr<IScriptDispatcher> dispatcher, const Options& options,
					std::string* error);
	void Shutdown();
	bool IsInitialized() const { return state_ != nullptr; }
	lua_State* State() const { return state_; }

	/// 读取 UTF-8 源文件并以模块形式执行；模块必须返回 table 或 nil（nil 视为空表）
	bool LoadScript(const std::string& name, const std::wstring& path, std::string* error);
	bool LoadScriptSource(const std::string& name, const std::string& source, std::string* error);
	/// 卸载模块，并取消该模块发起的所有挂起网络请求
	bool UnloadScript(const std::string& name, std::string* error);
	bool HasScript(const std::string& name) const;
	/// 调用模块的 Start 函数（点调用：function M.Start()）
	bool RunStart(const std::string& name, std::string* error);

	bool CallGlobal(const std::string& function, const std::vector<ScriptValue>& args,
					std::vector<ScriptValue>* results, std::string* error);
	bool CallModule(const std::string& module, const std::string& function, const std::vector<ScriptValue>& args,
					bool withSelf, std::vector<ScriptValue>* results, std::string* error);

	/// 把栈上 index 处的函数保存为 registry 引用；失败返回 LUA_NOREF
	int RetainFunction(lua_State* L, int index);
	void ReleaseFunction(int reference);
	bool RunFunction(int reference, const std::vector<ScriptValue>& args, std::string* error);

	ScriptGuard& Guard() { return *guard_; }
	std::shared_ptr<IScriptDispatcher> Dispatcher() const { return dispatcher_; }
	ScriptApiNet* Net() const { return net_.get(); }
	const std::wstring& ScriptRoot() const { return options_.scriptRoot; }
	const std::string& CurrentScript() const { return currentScript_; }
	void SetCurrentScript(const std::string& name) { currentScript_ = name; }
	void LogError(const std::string& message);
	const std::string& LastError() const { return lastError_; }
	void ClearLastError() { lastError_.clear(); }

private:
	class ScopedExecuting;
	friend class ScopedExecuting;

	bool LoadChunk(const std::string& name, const char* data, size_t size, const std::string& chunkName, std::string* error);
	bool CallOnStack(int base, int argumentCount, std::vector<ScriptValue>* results, std::string* error);
	std::string TakeErrorTraceback();
	bool NormalizeRoot(const std::wstring& root, std::wstring* normalized);

	lua_State* state_ = nullptr;
	ScriptGuard* guard_ = nullptr;
	std::shared_ptr<IScriptDispatcher> dispatcher_;
	Options options_;
	std::map<std::string, int> modules_;
	std::unique_ptr<ScriptApiNet> net_;
	std::string currentScript_;
	std::string lastError_;
	bool executing_ = false;
};

} // namespace script

#pragma once

#include "Script/ScriptEventBus.h"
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
///   - 脚本入口：EnableScript / DisableScript（固定事件 OnEnable / OnDisable）；
///   - 事件：EmitEvent（jk.event.register/unregister 维护订阅）；
///   - 底层：LoadScript / UnloadScript、CallGlobal / CallModule、异步回调引用。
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

	/// 启用脚本：按文件名加载模块并调用固定事件 OnEnable（必须存在）；失败会回滚加载
	bool EnableScript(const std::wstring& filePath, std::string* error);
	/// 禁用脚本：调用固定事件 OnDisable（存在时）-> 清理事件订阅 -> 卸载模块
	bool DisableScript(const std::wstring& filePath, std::string* error);

	/// 触发脚本事件：回调参数依次为 message、args...
	bool EmitEvent(const std::string& eventType, const ScriptValue& message,
				   const std::vector<ScriptValue>& args, std::string* error);
	ScriptEventBus& Events() { return events_; }

	/// 读取 UTF-8 源文件并以模块形式执行；模块必须返回 table 或 nil（nil 视为空表）
	bool LoadScript(const std::string& name, const std::wstring& path, std::string* error);
	bool LoadScriptSource(const std::string& name, const std::string& source, std::string* error);
	/// 卸载模块，清理事件订阅，并取消该模块发起的所有挂起网络请求
	bool UnloadScript(const std::string& name, std::string* error);
	bool HasScript(const std::string& name) const;
	/// 模块表上是否存在指定函数
	bool HasModuleFunction(const std::string& module, const std::string& function) const;
	/// 文件主名（去扩展名）作为模块名；失败返回空（脚本列表与启用/禁用共用同一规则）
	static std::string ModuleNameFromPath(const std::wstring& filePath);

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
	ScriptEventBus events_;
	std::string currentScript_;
	std::string lastError_;
	bool executing_ = false;
};

} // namespace script

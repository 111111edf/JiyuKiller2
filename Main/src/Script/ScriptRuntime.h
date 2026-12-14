#pragma once

#include "Script/ScriptEngine.h"
#include "Script/ScriptGuard.h"

#include <memory>
#include <mutex>
#include <string>

namespace script {

/// <summary>
/// 进程级脚本运行时（组合根）：
///   - 由 MainWindow 在 InitWindow 创建、析构时关闭；
///   - 持有 ScriptGuard 与 ScriptEngine，保证确认界面、沙箱、API 的装配只有一处；
///   - 对外提供 C++ 启用/禁用/调用/事件入口。
/// 所有方法必须在 UI 线程调用；Engine 非线程安全。
/// </summary>
class ScriptRuntime {
public:
	static ScriptRuntime& Get();

	bool Initialize(std::shared_ptr<IScriptDispatcher> dispatcher, IConfirmSink* confirmSink,
					const ScriptEngine::Options& options, std::string* error);
	void Shutdown();
	bool IsReady() const;

	ScriptEngine* Engine();
	ScriptGuard* Guard();

	bool EnableScript(const std::wstring& filePath, std::string* error);
	bool DisableScript(const std::wstring& filePath, std::string* error);
	/// 脚本是否处于启用状态（按文件主名对应的模块是否已加载）
	bool IsScriptEnabled(const std::wstring& filePath);
	bool EmitEvent(const std::string& eventType, const ScriptValue& message,
				   const std::vector<ScriptValue>& args, std::string* error);

	bool LoadScript(const std::string& name, const std::wstring& path, std::string* error);
	bool LoadScriptSource(const std::string& name, const std::string& source, std::string* error);
	bool UnloadScript(const std::string& name, std::string* error);
	bool CallGlobal(const std::string& function, const std::vector<ScriptValue>& args,
					std::vector<ScriptValue>* results, std::string* error);
	bool CallModule(const std::string& module, const std::string& function, const std::vector<ScriptValue>& args,
					bool withSelf, std::vector<ScriptValue>* results, std::string* error);

private:
	ScriptRuntime() = default;
	~ScriptRuntime();
	ScriptRuntime(const ScriptRuntime&) = delete;
	ScriptRuntime& operator=(const ScriptRuntime&) = delete;

	mutable std::mutex mutex_;
	std::unique_ptr<ScriptEngine> engine_;
	ScriptGuard guard_;
	bool initialized_ = false;
};

} // namespace script

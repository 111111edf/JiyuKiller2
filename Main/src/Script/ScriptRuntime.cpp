#include "ScriptRuntime.h"

#include "logger/LiteLog.hpp"

namespace script {

ScriptRuntime& ScriptRuntime::Get() {
	static ScriptRuntime instance;
	return instance;
}

ScriptRuntime::~ScriptRuntime() {
	Shutdown();
}

bool ScriptRuntime::Initialize(std::shared_ptr<IScriptDispatcher> dispatcher, IConfirmSink* confirmSink,
							   const ScriptEngine::Options& options, std::string* error) {
	if (error) error->clear();
	std::lock_guard<std::mutex> lock(mutex_);
	if (initialized_) {
		if (error) *error = "脚本运行时已经初始化";
		return false;
	}
	guard_.SetSink(confirmSink);
	engine_ = std::make_unique<ScriptEngine>();
	if (!engine_->Initialize(guard_, std::move(dispatcher), options, error)) {
		engine_.reset();
		guard_.SetSink(nullptr);
		return false;
	}
	initialized_ = true;
	return true;
}

void ScriptRuntime::Shutdown() {
	std::lock_guard<std::mutex> lock(mutex_);
	if (engine_) {
		engine_->Shutdown();
		engine_.reset();
	}
	guard_.SetSink(nullptr);
	guard_.ClearSessionGrants();
	initialized_ = false;
}

bool ScriptRuntime::IsReady() const {
	std::lock_guard<std::mutex> lock(mutex_);
	return initialized_ && engine_ && engine_->IsInitialized();
}

ScriptEngine* ScriptRuntime::Engine() {
	std::lock_guard<std::mutex> lock(mutex_);
	return engine_.get();
}

ScriptGuard* ScriptRuntime::Guard() {
	std::lock_guard<std::mutex> lock(mutex_);
	return &guard_;
}

bool ScriptRuntime::EnableScript(const std::wstring& filePath, std::string* error) {
	ScriptEngine* engine = Engine();
	if (!engine) {
		if (error) *error = "脚本运行时尚未初始化";
		return false;
	}
	return engine->EnableScript(filePath, error);
}

bool ScriptRuntime::DisableScript(const std::wstring& filePath, std::string* error) {
	ScriptEngine* engine = Engine();
	if (!engine) {
		if (error) *error = "脚本运行时尚未初始化";
		return false;
	}
	return engine->DisableScript(filePath, error);
}

bool ScriptRuntime::IsScriptEnabled(const std::wstring& filePath) {
	ScriptEngine* engine = Engine();
	if (!engine) return false;
	const std::string module = ScriptEngine::ModuleNameFromPath(filePath);
	return !module.empty() && engine->HasScript(module);
}

bool ScriptRuntime::EmitEvent(const std::string& eventType, const ScriptValue& message,
							  const std::vector<ScriptValue>& args, std::string* error) {
	ScriptEngine* engine = Engine();
	if (!engine) {
		if (error) *error = "脚本运行时尚未初始化";
		return false;
	}
	return engine->EmitEvent(eventType, message, args, error);
}

bool ScriptRuntime::LoadScript(const std::string& name, const std::wstring& path, std::string* error) {
	ScriptEngine* engine = Engine();
	if (!engine) {
		if (error) *error = "脚本运行时尚未初始化";
		return false;
	}
	return engine->LoadScript(name, path, error);
}

bool ScriptRuntime::LoadScriptSource(const std::string& name, const std::string& source, std::string* error) {
	ScriptEngine* engine = Engine();
	if (!engine) {
		if (error) *error = "脚本运行时尚未初始化";
		return false;
	}
	return engine->LoadScriptSource(name, source, error);
}

bool ScriptRuntime::UnloadScript(const std::string& name, std::string* error) {
	ScriptEngine* engine = Engine();
	if (!engine) {
		if (error) *error = "脚本运行时尚未初始化";
		return false;
	}
	return engine->UnloadScript(name, error);
}

bool ScriptRuntime::CallGlobal(const std::string& function, const std::vector<ScriptValue>& args,
							   std::vector<ScriptValue>* results, std::string* error) {
	ScriptEngine* engine = Engine();
	if (!engine) {
		if (error) *error = "脚本运行时尚未初始化";
		return false;
	}
	return engine->CallGlobal(function, args, results, error);
}

bool ScriptRuntime::CallModule(const std::string& module, const std::string& function,
							   const std::vector<ScriptValue>& args, bool withSelf,
							   std::vector<ScriptValue>* results, std::string* error) {
	ScriptEngine* engine = Engine();
	if (!engine) {
		if (error) *error = "脚本运行时尚未初始化";
		return false;
	}
	return engine->CallModule(module, function, args, withSelf, results, error);
}

} // namespace script

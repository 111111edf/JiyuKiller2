#pragma once

#include "Script/ScriptTypes.h"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>

struct lua_State;

namespace script {

class ScriptEngine;

/// <summary>
/// 受控 HTTP(S) 客户端。
/// Lua 侧只登记请求并立即返回 id；真正的网络 I/O 在后台线程执行，
/// 完成后经 IScriptDispatcher 投递回 UI 线程调用 Lua 回调。
/// 每次请求前都要经过 ScriptGuard 授权（会话内可缓存“总是允许”）。
/// </summary>
class ScriptApiNet {
public:
	explicit ScriptApiNet(ScriptEngine& engine);
	~ScriptApiNet();

	ScriptApiNet(const ScriptApiNet&) = delete;
	ScriptApiNet& operator=(const ScriptApiNet&) = delete;

	bool Register(lua_State* L, std::string* error);

	/// 取消某个模块发起的全部请求（模块卸载时调用）
	void CancelScriptRequests(const std::string& scriptName);
	/// 取消全部请求并释放所有回调引用；在 lua_State 关闭前调用
	void Shutdown();
	/// 当前挂起请求数量
	size_t PendingCount() const;

private:
	struct Pending;
	struct JobResult;

	int StartRequest(const std::string& scriptName, const std::string& method, const std::string& url,
					 const std::map<std::string, std::string>& headers, const std::string& body, int timeoutMs,
					 int callbackRef);
	bool CancelRequest(int id);
	void OnJobFinished(int id, const std::shared_ptr<JobResult>& result);
	void RemovePending(int id);
	void RunCallback(int callbackRef, const std::string& scriptName, const std::shared_ptr<JobResult>& result);

	ScriptEngine& engine_;
	mutable std::mutex mutex_;
	std::map<int, std::shared_ptr<Pending>> pending_;
	int nextId_ = 1;
	bool shuttingDown_ = false;
	std::shared_ptr<std::atomic<bool>> alive_;
};

} // namespace script

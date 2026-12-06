#pragma once

#include <mutex>
#include <set>
#include <string>
#include <tuple>

namespace script {

/// 需要用户确认的高风险操作类型
enum class RiskKind {
	FileRead,
	FileWrite,
	FileList,
	Network,
};

struct RiskRequest {
	RiskKind kind = RiskKind::FileRead;
	std::string script; // 触发请求的脚本模块名
	std::string target; // 已规范化的目标：文件绝对路径（小写）或网络主机名（小写）
	std::string detail; // 展示给用户的原始描述（UTF-8）
};

enum class ConfirmDecision {
	Deny,
	AllowOnce,
	AllowAlways,
};

/// <summary>
/// 确认界面的抽象。实现方必须在脚本所属线程（UI 线程）同步返回结果。
/// </summary>
class IConfirmSink {
public:
	virtual ~IConfirmSink() = default;
	virtual ConfirmDecision Confirm(const RiskRequest& request) = 0;
};

/// <summary>
/// 高风险操作授权器：按（操作类型, 脚本, 目标）做会话内缓存。
/// 缓存只在本次运行有效；进程退出即失效，不落盘。
/// </summary>
class ScriptGuard {
public:
	ScriptGuard() = default;
	~ScriptGuard() = default;

	ScriptGuard(const ScriptGuard&) = delete;
	ScriptGuard& operator=(const ScriptGuard&) = delete;

	void SetSink(IConfirmSink* sink);
	void ClearSessionGrants();

	/// 返回 true 表示本次操作已被授权；否则 error 说明拒绝原因。
	bool Authorize(const RiskRequest& request, std::string* error);

	static const char* RiskKindName(RiskKind kind);

	/// UTF-8 -> UTF-16，不校验路径合法性
	static bool ToWidePath(const std::string& utf8Path, std::wstring* widePath);
	/// 规范化为绝对路径并转小写（Windows 路径不区分大小写），用于会话授权键
	static bool NormalizePathKey(const std::string& utf8Path, std::string* key);

private:
	struct GrantKey {
		RiskKind kind;
		std::string script;
		std::string target;

		bool operator<(const GrantKey& other) const {
			return std::tie(kind, script, target) < std::tie(other.kind, other.script, other.target);
		}
	};

	std::mutex mutex_;
	std::set<GrantKey> grants_;
	IConfirmSink* sink_ = nullptr;
};

} // namespace script

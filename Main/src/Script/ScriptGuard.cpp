#include "ScriptGuard.h"

#include "Base/win32/platform_string_util.h"

#include <algorithm>
#include <string>
#include <vector>
#include <windows.h>

namespace script {
namespace {

constexpr size_t kMaxTargetLength = 4096;

std::wstring ToLowerWide(std::wstring text) {
	if (text.empty()) return text;
	CharLowerBuffW(text.data(), (DWORD)text.size());
	return text;
}

/// 去掉尾部分隔符，但保留盘符根（C:\）与 UNC 根（\\server\share\）
std::wstring TrimTrailingSeparator(const std::wstring& path) {
	if (path.size() <= 3) return path;
	if (path.back() != L'\\' && path.back() != L'/') return path;
	std::wstring result = path;
	while (result.size() > 3 && (result.back() == L'\\' || result.back() == L'/')) {
		if (result.size() == 3 && result[1] == L':') break;
		result.pop_back();
	}
	return result;
}

} // namespace

void ScriptGuard::SetSink(IConfirmSink* sink) {
	std::lock_guard<std::mutex> lock(mutex_);
	sink_ = sink;
}

void ScriptGuard::ClearSessionGrants() {
	std::lock_guard<std::mutex> lock(mutex_);
	grants_.clear();
}

const char* ScriptGuard::RiskKindName(RiskKind kind) {
	switch (kind) {
		case RiskKind::FileRead: return "读取文件";
		case RiskKind::FileWrite: return "写入文件";
		case RiskKind::FileList: return "列出目录";
		case RiskKind::Network: return "访问网络";
	}
	return "未知操作";
}

bool ScriptGuard::ToWidePath(const std::string& utf8Path, std::wstring* widePath) {
	if (!widePath) return false;
	if (utf8Path.empty() || utf8Path.size() > 32767) return false;
	if (utf8Path.find('\0') != std::string::npos) return false;
	return nbase::win32::MBCSToUnicode(utf8Path, *widePath, CP_UTF8);
}

bool ScriptGuard::NormalizePathKey(const std::string& utf8Path, std::string* key) {
	if (!key) return false;
	std::wstring wide;
	if (!ToWidePath(utf8Path, &wide)) return false;

	const DWORD required = ::GetFullPathNameW(wide.c_str(), 0, nullptr, nullptr);
	if (required == 0) return false;
	std::vector<wchar_t> buffer(required + 1, L'\0');
	const DWORD written = ::GetFullPathNameW(wide.c_str(), (DWORD)buffer.size(), buffer.data(), nullptr);
	if (written == 0 || written >= buffer.size()) return false;

	std::wstring full(buffer.data(), written);
	full = TrimTrailingSeparator(full);
	full = ToLowerWide(std::move(full));
	if (!nbase::win32::UnicodeToMBCS(full, *key, CP_UTF8)) return false;
	return !key->empty();
}

bool ScriptGuard::Authorize(const RiskRequest& request, std::string* error) {
	if (error) error->clear();
	if (request.target.empty()) {
		if (error) *error = "授权目标为空";
		return false;
	}
	if (request.target.size() > kMaxTargetLength) {
		if (error) *error = "授权目标过长";
		return false;
	}

	const GrantKey key{ request.kind, request.script, request.target };
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (grants_.find(key) != grants_.end()) return true;
	}

	IConfirmSink* sink = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		sink = sink_;
	}
	if (!sink) {
		if (error) *error = "没有可用的确认界面，操作已拒绝";
		return false;
	}

	const ConfirmDecision decision = sink->Confirm(request);
	if (decision == ConfirmDecision::Deny) {
		if (error) *error = "用户拒绝了该操作";
		return false;
	}
	if (decision == ConfirmDecision::AllowAlways) {
		std::lock_guard<std::mutex> lock(mutex_);
		grants_.insert(key);
	}
	return true;
}

} // namespace script

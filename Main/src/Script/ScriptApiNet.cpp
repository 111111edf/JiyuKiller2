#include "ScriptApiNet.h"

#include "ScriptApi.h"
#include "ScriptEngine.h"
#include "ScriptGuard.h"

#include "Base/network/http_util.h"
#include "logger/LiteLog.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <thread>
#include <utility>
#include <vector>

namespace script {
namespace {

constexpr size_t kMaxPendingRequests = 8;
constexpr int kMaxHeaderCount = 64;
constexpr int kDefaultTimeoutMs = 10000;
constexpr int kMinTimeoutMs = 1000;
constexpr int kMaxTimeoutMs = 120000;
constexpr size_t kMaxUrlLength = 4096;

std::string ToLowerAscii(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(),
				   [](unsigned char ch) { return (char)std::tolower(ch); });
	return text;
}

std::string ToUpperAscii(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(),
				   [](unsigned char ch) { return (char)std::toupper(ch); });
	return text;
}

} // namespace

struct ScriptApiNet::Pending {
	int id = 0;
	std::string scriptName;
	int callbackRef = -1;
	bool cancelled = false;
};

struct ScriptApiNet::JobResult {
	bool ok = false;
	int statusCode = 0;
	std::string reason;
	std::string body;
	std::string error;
	std::vector<std::pair<std::string, std::string>> headers;
};

ScriptApiNet::ScriptApiNet(ScriptEngine& engine)
	: engine_(engine), alive_(std::make_shared<std::atomic<bool>>(true)) {}

ScriptApiNet::~ScriptApiNet() {
	Shutdown();
}

bool ScriptApiNet::Register(lua_State* L, std::string* error) {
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
	Api::SetFunction(L, "http", +[](lua_State* state) -> int {
		ScriptEngine* engine = Api::EngineOf(state);
		if (!engine || !engine->Net()) return Api::PushError(state, "网络模块不可用");
		ScriptApiNet* net = engine->Net();

		if (lua_type(state, 1) != LUA_TTABLE) {
			return Api::PushError(state, "http 的第一个参数必须是选项表");
		}
		if (!lua_isfunction(state, 2)) {
			return Api::PushError(state, "http 的第二个参数必须是回调函数");
		}

		std::string url;
		std::string method = "GET";
		std::string body;
		int64_t timeoutMs = kDefaultTimeoutMs;
		std::string parseError;
		if (!Api::ReadFieldString(state, 1, "url", &url, true, &parseError)) {
			return Api::PushError(state, "选项表缺少 url：" + parseError);
		}
		if (url.size() > kMaxUrlLength) return Api::PushError(state, "URL 过长");
		if (!Api::ReadFieldString(state, 1, "method", &method, false, &parseError)) {
			return Api::PushError(state, parseError);
		}
		if (!Api::ReadFieldString(state, 1, "body", &body, false, &parseError)) {
			return Api::PushError(state, parseError);
		}
		if (!Api::ReadFieldInteger(state, 1, "timeout_ms", &timeoutMs, false, &parseError)) {
			return Api::PushError(state, parseError);
		}
		if (timeoutMs < kMinTimeoutMs || timeoutMs > kMaxTimeoutMs) {
			return Api::PushError(state, "timeout_ms 必须在 1000~120000 之间");
		}

		std::map<std::string, std::string> headers;
		lua_getfield(state, 1, "headers");
		if (lua_istable(state, -1)) {
			lua_pushnil(state);
			while (lua_next(state, -2) != 0) {
				if (lua_type(state, -2) == LUA_TSTRING && lua_type(state, -1) == LUA_TSTRING) {
					if ((int)headers.size() >= kMaxHeaderCount) {
						lua_pop(state, 3);
						return Api::PushError(state, "请求头数量超过上限");
					}
					size_t keyLength = 0;
					size_t valueLength = 0;
					const char* key = lua_tolstring(state, -2, &keyLength);
					const char* value = lua_tolstring(state, -1, &valueLength);
					if (key && value) headers.emplace(std::string(key, keyLength), std::string(value, valueLength));
				}
				lua_pop(state, 1);
			}
		}
		lua_pop(state, 1);

		method = ToUpperAscii(std::move(method));
		if (method.empty() || method.size() > 16) {
			return Api::PushError(state, "HTTP 方法不合法");
		}

		nbase::HttpUrl parsed;
		if (!nbase::ParseHttpUrl(url, parsed)) {
			return Api::PushError(state, "URL 格式不正确：" + url);
		}
		const std::string scheme = ToLowerAscii(parsed.scheme);
		if (scheme != "http" && scheme != "https") {
			return Api::PushError(state, "只允许 http/https 协议：" + parsed.scheme);
		}
		const std::string host = ToLowerAscii(parsed.host);
		if (host.empty()) return Api::PushError(state, "URL 缺少主机名");

		RiskRequest request;
		request.kind = RiskKind::Network;
		request.script = engine->CurrentScript();
		request.target = host;
		request.detail = "HTTP " + method + " " + url;
		std::string guardError;
		if (!engine->Guard().Authorize(request, &guardError)) {
			return Api::PushError(state, guardError);
		}

		const int callbackRef = engine->RetainFunction(state, 2);
		if (callbackRef < 0) return Api::PushError(state, "无法保存回调函数");

		const int id = net->StartRequest(engine->CurrentScript(), method, url, headers, body, (int)timeoutMs,
										 callbackRef);
		if (id < 0) {
			engine->ReleaseFunction(callbackRef);
			return Api::PushError(state, "请求数量已达上限，请稍后再试");
		}
		lua_pushinteger(state, (lua_Integer)id);
		return 1;
	});

	Api::SetFunction(L, "cancel", +[](lua_State* state) -> int {
		ScriptEngine* engine = Api::EngineOf(state);
		if (!engine || !engine->Net()) return Api::PushError(state, "网络模块不可用");
		int64_t id = 0;
		if (!Api::ReadInteger(state, 1, &id) || id <= 0 || id > 0x7FFFFFFF) {
			return Api::PushError(state, "请求 id 不合法");
		}
		lua_pushboolean(state, engine->Net()->CancelRequest((int)id) ? 1 : 0);
		return 1;
	});
	lua_setfield(L, -2, "net");
	lua_pop(L, 1);
	return true;
}

int ScriptApiNet::StartRequest(const std::string& scriptName, const std::string& method, const std::string& url,
							   const std::map<std::string, std::string>& headers, const std::string& body,
							   int timeoutMs, int callbackRef) {
	std::shared_ptr<IScriptDispatcher> dispatcher = engine_.Dispatcher();
	if (!dispatcher) return -1;

	int id = 0;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (shuttingDown_ || pending_.size() >= kMaxPendingRequests) return -1;
		id = nextId_++;
		auto pending = std::make_shared<Pending>();
		pending->id = id;
		pending->scriptName = scriptName;
		pending->callbackRef = callbackRef;
		pending_.emplace(id, std::move(pending));
	}

	std::thread([this, id, scriptName, method, url, headers, body, timeoutMs, dispatcher]() {
		auto result = std::make_shared<JobResult>();
		try {
			nbase::HttpRequest request;
			request.method = method;
			request.url = url;
			request.body = body;
			request.timeoutMs = timeoutMs;
			request.followRedirects = true;
			for (const auto& header : headers) request.headers.Set(header.first, header.second);

			nbase::HttpConnection connection;
			nbase::HttpResponse response;
			const bool executed = connection.Execute(request, response);
			result->statusCode = response.statusCode;
			result->reason = response.reason;
			result->body = response.body;
			result->error = response.error;
			result->ok = executed && response.error.empty() && response.statusCode > 0;
			for (const auto& header : response.headers.Items()) {
				result->headers.push_back(header);
			}
		}
		catch (const std::exception& ex) {
			result->ok = false;
			result->error = std::string("网络请求异常：") + ex.what();
		}
		catch (...) {
			result->ok = false;
			result->error = "网络请求发生未知异常";
		}

		auto alive = alive_;
		const bool posted = dispatcher->PostToMainThread([this, id, result, alive]() {
			if (!alive || !alive->load(std::memory_order_acquire)) return;
			OnJobFinished(id, result);
		});
		if (!posted) {
			LOG_WARN_T("SCRIPT", "http result dropped: main thread unavailable (request %d)", id);
		}
	}).detach();
	return id;
}

bool ScriptApiNet::CancelRequest(int id) {
	std::shared_ptr<Pending> pending;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		auto it = pending_.find(id);
		if (it == pending_.end()) return false;
		pending = it->second;
		pending->cancelled = true;
		pending_.erase(it);
	}
	if (pending && pending->callbackRef >= 0) engine_.ReleaseFunction(pending->callbackRef);
	return true;
}

void ScriptApiNet::CancelScriptRequests(const std::string& scriptName) {
	std::vector<std::shared_ptr<Pending>> removed;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		for (auto it = pending_.begin(); it != pending_.end();) {
			if (it->second->scriptName == scriptName) {
				it->second->cancelled = true;
				removed.push_back(it->second);
				it = pending_.erase(it);
			}
			else {
				++it;
			}
		}
	}
	for (const auto& pending : removed) {
		if (pending->callbackRef >= 0) engine_.ReleaseFunction(pending->callbackRef);
	}
}

void ScriptApiNet::Shutdown() {
	if (!alive_->exchange(false, std::memory_order_acq_rel)) return;
	std::vector<std::shared_ptr<Pending>> removed;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		shuttingDown_ = true;
		for (auto& item : pending_) {
			item.second->cancelled = true;
			removed.push_back(item.second);
		}
		pending_.clear();
	}
	for (const auto& pending : removed) {
		if (pending->callbackRef >= 0) engine_.ReleaseFunction(pending->callbackRef);
	}
}

size_t ScriptApiNet::PendingCount() const {
	std::lock_guard<std::mutex> lock(mutex_);
	return pending_.size();
}

void ScriptApiNet::OnJobFinished(int id, const std::shared_ptr<JobResult>& result) {
	std::shared_ptr<Pending> pending;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		auto it = pending_.find(id);
		if (it == pending_.end()) return;
		pending = it->second;
		pending_.erase(it);
	}
	if (!pending || pending->cancelled) return;

	const int callbackRef = pending->callbackRef;
	RunCallback(callbackRef, pending->scriptName, result);
	engine_.ReleaseFunction(callbackRef);
}

void ScriptApiNet::RunCallback(int callbackRef, const std::string& scriptName,
							   const std::shared_ptr<JobResult>& result) {
	const std::string previousScript = engine_.CurrentScript();
	engine_.SetCurrentScript(scriptName);

	auto table = std::make_shared<ScriptValue::Table>();
	table->items.emplace_back(ScriptValue("ok"), ScriptValue(result->ok));
	table->items.emplace_back(ScriptValue("status"), ScriptValue((int64_t)result->statusCode));
	table->items.emplace_back(ScriptValue("reason"), ScriptValue(result->reason));
	table->items.emplace_back(ScriptValue("body"), ScriptValue(result->body));
	table->items.emplace_back(ScriptValue("error"), ScriptValue(result->error));

	auto headerTable = std::make_shared<ScriptValue::Table>();
	for (const auto& header : result->headers) {
		headerTable->items.emplace_back(ScriptValue(header.first), ScriptValue(header.second));
	}
	table->items.emplace_back(ScriptValue("headers"), ScriptValue::MakeTable(std::move(headerTable)));

	std::vector<ScriptValue> args;
	args.emplace_back(ScriptValue(result->ok));
	args.emplace_back(ScriptValue::MakeTable(std::move(table)));

	std::string error;
	if (!engine_.RunFunction(callbackRef, args, &error)) {
		engine_.LogError("HTTP 回调执行失败：" + error);
	}
	engine_.SetCurrentScript(previousScript);
}

} // namespace script

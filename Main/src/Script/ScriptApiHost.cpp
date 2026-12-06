// Core/main/main.h 先于其它头包含：它内部的 <windows.h> 需要完整模式（含 objidl），
// 否则某些 Base 头定义 WIN32_LEAN_AND_MEAN 后会让 <gdiplus.h> 缺少 IStream/PROPID。
#include "Core/main/main.h"

#include "ScriptApiHost.h"

#include "ScriptApi.h"
#include "ScriptEngine.h"
#include "ScriptGuard.h"

#include "Base/network/network_util.h"
#include "Base/win32/platform_string_util.h"
#include "Base/win32/process_util.h"
#include "logger/LiteLog.hpp"

#include <string>
#include <vector>

namespace script {
namespace {

bool ReadIp(lua_State* L, int index, uint32_t* ip, std::string* error) {
	std::string text;
	if (!Api::ReadString(L, index, &text)) {
		if (error) *error = "IP 必须是字符串";
		return false;
	}
	if (!nbase::IsIPv4Valid(text)) {
		if (error) *error = "IP 格式不正确：" + text;
		return false;
	}
	*ip = nbase::InetStringToNumber(text);
	return true;
}

bool ReadWideString(lua_State* L, int index, std::wstring* out) {
	std::string text;
	if (!Api::ReadString(L, index, &text)) return false;
	return ScriptGuard::ToWidePath(text, out);
}

int HostTargetPid(lua_State* L) {
	lua_pushinteger(L, (lua_Integer)Main::TargetPID);
	return 1;
}

int HostSetTargetPid(lua_State* L) {
	int64_t pid = 0;
	if (!Api::ReadInteger(L, 1, &pid) || pid <= 0 || pid > 0xFFFFFFFFLL) {
		return Api::PushError(L, "参数必须是有效的进程 ID");
	}
	lua_pushboolean(L, Main::SetTargetPID((DWORD)pid) ? 1 : 0);
	return 1;
}

int HostFindProcess(lua_State* L) {
	std::wstring name;
	if (!ReadWideString(L, 1, &name)) return Api::PushError(L, "进程名必须是字符串");
	const std::vector<DWORD> pids = win32::GetProcessIdByName(name);
	if (pids.empty()) {
		lua_pushnil(L);
		return 1;
	}
	lua_pushinteger(L, (lua_Integer)pids.front());
	return 1;
}

int HostIsInjected(lua_State* L) {
	lua_pushboolean(L, Main::Injected ? 1 : 0);
	return 1;
}

int HostStartInject(lua_State* L) {
	lua_pushboolean(L, Main::StartInjectControler() ? 1 : 0);
	return 1;
}

int HostEndInject(lua_State* L) {
	lua_pushboolean(L, Main::EndInjectControler() ? 1 : 0);
	return 1;
}

int HostSetFeature(lua_State* L) {
	std::string name;
	if (!Api::ReadString(L, 1, &name)) return Api::PushError(L, "功能名必须是字符串");
	bool enabled = false;
	if (!Api::ReadBoolean(L, 2, &enabled)) return Api::PushError(L, "功能开关必须是布尔值");

	struct Entry { const char* name; Main::FeatureType type; };
	static const Entry kEntries[] = {
		{ "disable_remote_control", Main::FeatureType::DisableRemoteControl },
		{ "disable_block_input", Main::FeatureType::DisableBlockInput },
		{ "disable_controler_topmost", Main::FeatureType::DisableControlerTopmost },
		{ "disable_remote_shutdown", Main::FeatureType::DisableRemoteShutdown },
		{ "disable_remote_run", Main::FeatureType::DisableRemoteRun },
		{ "disable_close_program", Main::FeatureType::DisableCloseProgram },
	};
	for (const auto& entry : kEntries) {
		if (name == entry.name) {
			lua_pushboolean(L, Main::SetFeatureofControler(entry.type, enabled) ? 1 : 0);
			return 1;
		}
	}
	return Api::PushError(L, "未知功能名：" + name);
}

int HostSetPause(lua_State* L) {
	bool paused = false;
	if (!Api::ReadBoolean(L, 1, &paused)) return Api::PushError(L, "参数必须是布尔值");
	lua_pushboolean(L, Main::SetPauseControler(paused) ? 1 : 0);
	return 1;
}

int HostIsPaused(lua_State* L) {
	lua_pushboolean(L, Main::Paused ? 1 : 0);
	return 1;
}

int HostSetAllowTop(lua_State* L) {
	bool enabled = false;
	if (!Api::ReadBoolean(L, 1, &enabled)) return Api::PushError(L, "参数必须是布尔值");
	lua_pushboolean(L, Main::SetSelfAllowTop(enabled) ? 1 : 0);
	return 1;
}

int HostSetDontCapture(lua_State* L) {
	bool enabled = false;
	if (!Api::ReadBoolean(L, 1, &enabled)) return Api::PushError(L, "参数必须是布尔值");
	lua_pushboolean(L, Main::SetDontCapture(enabled) ? 1 : 0);
	return 1;
}

int HostSetFullscreenAction(lua_State* L) {
	std::string name;
	if (!Api::ReadString(L, 1, &name)) return Api::PushError(L, "动作名必须是字符串");
	struct Entry { const char* name; Main::efswinshow action; };
	static const Entry kEntries[] = {
		{ "none", Main::efswinshow::None },
		{ "windowed", Main::efswinshow::Windowed },
		{ "hide_window", Main::efswinshow::HideWindow },
		{ "pause_controler", Main::efswinshow::PauseControler },
		{ "kill_controler", Main::efswinshow::KillControler },
	};
	for (const auto& entry : kEntries) {
		if (name == entry.name) {
			lua_pushboolean(L, Main::SetOnFullScreenWindowShow(entry.action) ? 1 : 0);
			return 1;
		}
	}
	return Api::PushError(L, "未知动作名：" + name);
}

int HostOpenVideo(lua_State* L) {
	ScriptEngine* engine = Api::EngineOf(L);
	if (!engine) return Api::PushError(L, "脚本引擎不存在");
	std::string input;
	if (!Api::ReadString(L, 1, &input)) return Api::PushError(L, "视频路径必须是字符串");

	std::wstring path;
	std::string display;
	std::string key;
	std::string error;
	if (!Api::ResolvePath(*engine, input, &path, &display, &key, &error)) return Api::PushError(L, error);

	if (!Api::Authorize(*engine, RiskKind::FileRead, key, "打开视频文件：" + display, &error)) {
		return Api::PushError(L, error);
	}
	lua_pushboolean(L, Main::SetModifyVideoStreamVideoFromFile(path) ? 1 : 0);
	return 1;
}

int HostSendShutdown(lua_State* L) {
	uint32_t ip = 0;
	std::string error;
	if (!ReadIp(L, 1, &ip, &error)) return Api::PushError(L, error);
	std::string action;
	if (!Api::ReadString(L, 2, &action)) return Api::PushError(L, "操作类型必须是字符串");

	DWORD type = 0;
	if (action == "shutdown") type = Main::Mythware::ShutDown;
	else if (action == "reboot") type = Main::Mythware::Reboot;
	else if (action == "close_window") type = Main::Mythware::CloseWindow;
	else return Api::PushError(L, "未知操作类型：" + action);

	std::wstring content;
	if (!lua_isnoneornil(L, 3)) {
		if (!ReadWideString(L, 3, &content)) return Api::PushError(L, "提示文本必须是字符串");
	}
	DWORD delay = 0;
	if (!lua_isnoneornil(L, 4)) {
		int64_t value = 0;
		if (!Api::ReadInteger(L, 4, &value) || value < 0 || value > 86400) {
			return Api::PushError(L, "倒计时必须是 0~86400 之间的整数");
		}
		delay = (DWORD)value;
	}
	if (content.empty() && delay == 0) {
		lua_pushboolean(L, Main::SendRemoteShutdown(ip, type) ? 1 : 0);
		return 1;
	}
	lua_pushboolean(L, Main::SendRemoteShutdown(ip, type, content, delay) ? 1 : 0);
	return 1;
}

int HostSendChat(lua_State* L) {
	uint32_t ip = 0;
	std::string error;
	if (!ReadIp(L, 1, &ip, &error)) return Api::PushError(L, error);
	std::wstring content;
	if (!ReadWideString(L, 2, &content)) return Api::PushError(L, "消息内容必须是字符串");
	lua_pushboolean(L, Main::SendCOMDChat(ip, content) ? 1 : 0);
	return 1;
}

int HostSendOpenUrl(lua_State* L) {
	uint32_t ip = 0;
	std::string error;
	if (!ReadIp(L, 1, &ip, &error)) return Api::PushError(L, error);
	std::wstring url;
	if (!ReadWideString(L, 2, &url)) return Api::PushError(L, "网址必须是字符串");
	lua_pushboolean(L, Main::SendCOMDOpenUrl(ip, url) ? 1 : 0);
	return 1;
}

int HostSendOpenProgram(lua_State* L) {
	uint32_t ip = 0;
	std::string error;
	if (!ReadIp(L, 1, &ip, &error)) return Api::PushError(L, error);
	std::wstring path;
	std::wstring args;
	if (!ReadWideString(L, 2, &path)) return Api::PushError(L, "程序路径必须是字符串");
	if (!lua_isnoneornil(L, 3)) {
		if (!ReadWideString(L, 3, &args)) return Api::PushError(L, "命令行参数必须是字符串");
	}
	DWORD show = 0;
	if (!lua_isnoneornil(L, 4)) {
		int64_t value = 0;
		if (!Api::ReadInteger(L, 4, &value) || value < 0 || value > 2) {
			return Api::PushError(L, "显示方式必须是 0~2");
		}
		show = (DWORD)value;
	}
	BOOL fallback = 1;
	if (!lua_isnoneornil(L, 5)) {
		bool value = false;
		if (!Api::ReadBoolean(L, 5, &value)) return Api::PushError(L, "fallback 必须是布尔值");
		fallback = value ? 1 : 0;
	}
	lua_pushboolean(L, Main::SendCOMDOpenProgram(ip, path, args, show, fallback) ? 1 : 0);
	return 1;
}

int HostSendLockInput(lua_State* L) {
	uint32_t ip = 0;
	std::string error;
	if (!ReadIp(L, 1, &ip, &error)) return Api::PushError(L, error);
	bool lock = false;
	bool timer = false;
	if (!Api::ReadBoolean(L, 2, &lock)) return Api::PushError(L, "lock 必须是布尔值");
	if (!lua_isnoneornil(L, 3)) {
		if (!Api::ReadBoolean(L, 3, &timer)) return Api::PushError(L, "timer 必须是布尔值");
	}
	DWORD timeout = 0;
	if (!lua_isnoneornil(L, 4)) {
		int64_t value = 0;
		if (!Api::ReadInteger(L, 4, &value) || value < 0 || value > 86400) {
			return Api::PushError(L, "超时必须是 0~86400 之间的整数");
		}
		timeout = (DWORD)value;
	}
	lua_pushboolean(L, Main::SendCOMDLockInput(ip, lock, timer, timeout) ? 1 : 0);
	return 1;
}

int HostSendBlackscreen(lua_State* L) {
	uint32_t ip = 0;
	std::string error;
	if (!ReadIp(L, 1, &ip, &error)) return Api::PushError(L, error);
	BOOL lock = 0;
	if (!lua_isnoneornil(L, 2)) {
		bool value = false;
		if (!Api::ReadBoolean(L, 2, &value)) return Api::PushError(L, "lock 必须是布尔值");
		lock = value ? 1 : 0;
	}
	DWORD timeout = 10;
	if (!lua_isnoneornil(L, 3)) {
		int64_t value = 0;
		if (!Api::ReadInteger(L, 3, &value) || value < 0 || value > 86400) {
			return Api::PushError(L, "超时必须是 0~86400 之间的整数");
		}
		timeout = (DWORD)value;
	}
	lua_pushboolean(L, Main::SendRemoteBlackscreen(ip, lock, timeout) ? 1 : 0);
	return 1;
}

int HostSendUnlockBlackscreen(lua_State* L) {
	uint32_t ip = 0;
	std::string error;
	if (!ReadIp(L, 1, &ip, &error)) return Api::PushError(L, error);
	lua_pushboolean(L, Main::SendRemoteUnlockBlackscreen(ip) ? 1 : 0);
	return 1;
}

int HostStatus(lua_State* L) {
	lua_newtable(L);
	auto setInteger = [L](const char* name, int64_t value) {
		lua_pushinteger(L, (lua_Integer)value);
		lua_setfield(L, -2, name);
	};
	auto setBoolean = [L](const char* name, bool value) {
		lua_pushboolean(L, value ? 1 : 0);
		lua_setfield(L, -2, name);
	};
	setInteger("target_pid", (int64_t)Main::TargetPID);
	setBoolean("injected", Main::Injected);
	setBoolean("paused", Main::Paused);
	setBoolean("allow_top", Main::AllowTop);
	setBoolean("dont_capture", Main::DontCapture);
	setBoolean("modify_video", Main::EnableModifyVideoStream);
	setBoolean("socket_inited", Main::IsInitedSocket);
	return 1;
}

int HostLog(lua_State* L) {
	std::string message;
	if (!Api::ReadString(L, 1, &message)) return Api::PushError(L, "log 的参数必须是字符串");
	LOG_INFO_T("SCRIPT", "%s", message.c_str());
	return 0;
}

} // namespace

bool RegisterHostApi(lua_State* L, ScriptEngine& engine, std::string* error) {
	(void)engine;
	lua_getglobal(L, "jk");
	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		if (error) *error = "jk 命名空间未创建";
		return false;
	}
	lua_newtable(L);
	Api::SetFunction(L, "target_pid", HostTargetPid);
	Api::SetFunction(L, "set_target_pid", HostSetTargetPid);
	Api::SetFunction(L, "find_process", HostFindProcess);
	Api::SetFunction(L, "injected", HostIsInjected);
	Api::SetFunction(L, "start_inject", HostStartInject);
	Api::SetFunction(L, "end_inject", HostEndInject);
	Api::SetFunction(L, "set_feature", HostSetFeature);
	Api::SetFunction(L, "set_pause", HostSetPause);
	Api::SetFunction(L, "paused", HostIsPaused);
	Api::SetFunction(L, "set_allow_top", HostSetAllowTop);
	Api::SetFunction(L, "set_dont_capture", HostSetDontCapture);
	Api::SetFunction(L, "set_fullscreen_action", HostSetFullscreenAction);
	Api::SetFunction(L, "open_video", HostOpenVideo);
	Api::SetFunction(L, "send_shutdown", HostSendShutdown);
	Api::SetFunction(L, "send_chat", HostSendChat);
	Api::SetFunction(L, "send_open_url", HostSendOpenUrl);
	Api::SetFunction(L, "send_open_program", HostSendOpenProgram);
	Api::SetFunction(L, "send_lock_input", HostSendLockInput);
	Api::SetFunction(L, "send_blackscreen", HostSendBlackscreen);
	Api::SetFunction(L, "send_unlock_blackscreen", HostSendUnlockBlackscreen);
	Api::SetFunction(L, "status", HostStatus);
	Api::SetFunction(L, "log", HostLog);
	lua_setfield(L, -2, "host");
	lua_pop(L, 1);
	return true;
}

} // namespace script

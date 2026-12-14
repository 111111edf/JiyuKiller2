#include "Logger.h"
#include "logger/LiteLog.hpp"
#include "Duilib/UIlib.h"

#include <deque>
#include <mutex>
#include <string>
#include "Base/win32/platform_string_util.h"

namespace {
using namespace nbase;
// 日志输入框未就绪或 UI 线程暂时无暇处理时最多缓存的日志行数，超出丢弃最旧的
constexpr size_t kMaxPendingLogLines = 4096;

std::mutex g_logUiMutex;
HWND g_logWindow = nullptr;
ui::RichEdit* g_logEdit = nullptr;
std::deque<std::wstring> g_pendingLogLines;
bool g_logMessagePosted = false;

// 日志库回调：在写日志的线程上执行，只负责转码、入队并唤醒 UI 线程。
// 不能在回调里直接操作 RichEdit，也不能在回调里再次写日志（会递归）。
void OnLog(const std::string& entry) {
	std::wstring line = win32::MBCSToUnicode(entry);
	if (line.empty()) return;

	std::lock_guard<std::mutex> lock(g_logUiMutex);
	if (g_pendingLogLines.size() >= kMaxPendingLogLines) g_pendingLogLines.pop_front();
	g_pendingLogLines.push_back(std::move(line));

	// 队列里已有待处理消息时不重复投递；UI 线程取走队列后会重新允许投递
	if (g_logWindow && g_logEdit && !g_logMessagePosted) {
		g_logMessagePosted = ::PostMessageW(g_logWindow, _Logger::kLogAppendMessage, 0, 0) != FALSE;
	}
}
}

namespace _Logger {
std::string MakeLogFilePath(const std::string& baseName) {
	SYSTEMTIME st;
	GetLocalTime(&st);
	char name[512];
	_snprintf_s(name, sizeof(name), _TRUNCATE, "%s_%04d-%02d-%02d_%02d-%02d-%02d.log",
				baseName.c_str(),
				st.wYear, st.wMonth, st.wDay,
				st.wHour, st.wMinute, st.wSecond);
	return std::string(name);
}
void InitLogger() {
	HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
	DWORD mode = 0;
	if (GetConsoleMode(hOut, &mode)) {
		SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
	}
	SetConsoleOutputCP(65001);
	SetConsoleCP(65001); // 如果不需要从控制台读取中文，可省略
	Logger::instance().setLogFile(MakeLogFilePath("log").c_str());
	Logger::instance().setLocationMode(LocationDisplayMode::NONE);
	Logger::instance().setLevel(LogLevel::Debug);
	Logger::instance().enableTimestamp(false);
	Logger::instance().setTimestampPrecision(TimestampPrecision::SECONDS);
	Logger::instance().enableTags(true);
	Logger::instance().configureTag("INITIAL", ansi::yellow, ansi::bold);
	// 注册日志库回调；窗口尚未创建时日志先进入队列，AttachLogEdit 后再显示
	Logger::instance().setLogCallback(OnLog);
}

void AttachLogEdit(HWND window, ui::RichEdit* log) {
	std::lock_guard<std::mutex> lock(g_logUiMutex);
	g_logWindow = window;
	g_logEdit = log;
	g_logMessagePosted = false;
	if (g_logWindow && g_logEdit && !g_pendingLogLines.empty()) {
		g_logMessagePosted = ::PostMessageW(g_logWindow, kLogAppendMessage, 0, 0) != FALSE;
	}
}

void DetachLogEdit() {
	std::lock_guard<std::mutex> lock(g_logUiMutex);
	g_logWindow = nullptr;
	g_logEdit = nullptr;
	g_logMessagePosted = false;
	g_pendingLogLines.clear();
}

void FlushLogToEdit() {
	std::wstring batch;
	ui::RichEdit* log = nullptr;
	{
		std::lock_guard<std::mutex> lock(g_logUiMutex);
		g_logMessagePosted = false;
		log = g_logEdit;
		if (g_pendingLogLines.empty()) return;
		for (const auto& line : g_pendingLogLines) {
			batch += line;
			batch += L"\r\n";
		}
		g_pendingLogLines.clear();
	}
	// 仅在 UI 线程调用；批量追加避免逐行触发 RichEdit 的文本读取
	if (log && !batch.empty()) {
		log->AppendText(batch);
		log->EndDown();
	}
}
}

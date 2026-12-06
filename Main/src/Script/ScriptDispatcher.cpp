#include "ScriptDispatcher.h"

namespace script {

ScriptDispatcher::ScriptDispatcher(HWND window)
	: window_(window) {}

void ScriptDispatcher::SetWindow(HWND window) {
	std::lock_guard<std::mutex> lock(mutex_);
	window_ = window;
}

bool ScriptDispatcher::PostToMainThread(std::function<void()> task) {
	if (!task) return false;

	HWND window = nullptr;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		window = window_;
		if (!window) return false;
		auto entry = std::make_shared<Task>();
		entry->function = std::move(task);
		tasks_.push_back(std::move(entry));
	}

	if (!::PostMessageW(window, kScriptTaskMessage, 0, 0)) {
		// 窗口已不可用：任务不会被取出，随本对象析构释放
		return false;
	}
	return true;
}

void ScriptDispatcher::TakeTasks(std::vector<std::function<void()>>& tasks) {
	std::vector<std::shared_ptr<Task>> pending;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		pending.swap(tasks_);
	}
	tasks.reserve(tasks.size() + pending.size());
	for (auto& entry : pending) {
		if (entry && entry->function) tasks.push_back(std::move(entry->function));
	}
}

void ScriptDispatcher::Clear() {
	std::lock_guard<std::mutex> lock(mutex_);
	tasks_.clear();
}

} // namespace script

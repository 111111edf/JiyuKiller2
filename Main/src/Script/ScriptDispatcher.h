#pragma once

#include "Script/ScriptTypes.h"

#include <functional>
#include <memory>
#include <mutex>
#include <vector>
#include <windows.h>

namespace script {

/// 脚本后台结果投递使用的窗口消息；MainWindow 负责在该消息里执行队列任务
constexpr UINT kScriptTaskMessage = WM_USER + 0x200;

/// <summary>
/// 把后台线程的任务投递到主窗口线程。
/// 任务只保存在本对象里，窗口消息仅作唤醒；窗口销毁后队列由本对象析构清空。
/// </summary>
class ScriptDispatcher : public IScriptDispatcher {
public:
	explicit ScriptDispatcher(HWND window);
	~ScriptDispatcher() override = default;

	void SetWindow(HWND window);
	bool PostToMainThread(std::function<void()> task) override;

	/// 取出全部待执行任务（由窗口线程调用）
	void TakeTasks(std::vector<std::function<void()>>& tasks);
	void Clear();

private:
	struct Task {
		std::function<void()> function;
	};

	std::mutex mutex_;
	std::vector<std::shared_ptr<Task>> tasks_;
	HWND window_ = nullptr;
};

} // namespace script

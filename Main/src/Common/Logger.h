#pragma once

#include <Windows.h>

namespace ui {
class RichEdit;
}

namespace _Logger {
/// 日志队列有新内容时投递给主窗口的消息（由主窗口在 UI 线程取出并写入日志输入框）
constexpr UINT kLogAppendMessage = WM_USER + 0x201;

void InitLogger();

/// <summary>
/// 绑定日志输入框。日志库回调只入队并投递消息，控件写入始终在 UI 线程完成。
/// </summary>
void AttachLogEdit(HWND window, ui::RichEdit* log);

/// <summary>
/// 解除绑定并清空尚未写入输入框的日志（窗口销毁前调用，避免悬空指针）。
/// </summary>
void DetachLogEdit();

/// <summary>
/// 在 UI 线程把队列中的日志写入已绑定的日志输入框（主窗口收到 kLogAppendMessage 时调用）。
/// </summary>
void FlushLogToEdit();
}

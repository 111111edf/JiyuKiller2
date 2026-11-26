#pragma once
#include <windows.h>

// ============================================================================
// 错误码 / 异常码 -> 面向用户的中文文案
//
// 职责只有一条：把 Core 的 CORE_* 错误码和 Windows 异常码翻译成文案。
// 这里不做任何判断、不修改全局状态、不依赖控制端是否已注入，因此可以随时调用。
//
// 说明：这两个函数保持全局命名空间，与 Main 项目现有调用方式
// （MainWindow.cpp 中直接写 GetErrorMessage(Main::Lasterr)）一致；
// 改名或挪进 Main 命名空间会破坏该调用点。
// ============================================================================

// CORE_* 错误码（见 Core/build/defines.h）-> 提示文案；未知码返回空串
LPCWSTR GetErrorMessage(DWORD errCode);

// Windows 结构体异常码 -> 提示文案；未知码返回 L"未知异常"
LPCWSTR GetExceptionReason(DWORD dwExceptionCode);

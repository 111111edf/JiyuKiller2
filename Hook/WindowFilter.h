#pragma once
#include <Windows.h>

// 拦截本进程所有顶层窗口的 WM_DISPLAYCHANGE。
//
//   Install()        给当前已存在的顶层窗口挂过滤过程；之后创建的窗口由 CreateWindowEx* 的 Hook 补挂
//   Uninstall()      还原仍在过滤的窗口过程
//   OnWindowCreated() 新窗口创建后调用（只处理顶层窗口）
//   OnSetWindowProc() SetWindowLong(GWL_WNDPROC) 的转交：已过滤的窗口保持过滤，返回 true 表示已处理
//
// 只处理顶层窗口：WM_DISPLAYCHANGE 由系统广播给顶层窗口，子窗口不会直接收到；
// 顶层窗口（含带 WS_POPUP 的对话框）用 GetWindowLong(GWL_STYLE) & WS_CHILD == 0 判定。
namespace WindowFilter {

bool Install();
void Uninstall();

void OnWindowCreated(HWND hwnd);
bool OnSetWindowProc(HWND hwnd, LONG_PTR newProc);

} // namespace WindowFilter

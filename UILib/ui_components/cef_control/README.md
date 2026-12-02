# cef_control 模块

CEF 离屏渲染控件，按职责分四层：

```
app/        ClientApp、JS 桥（CefJSBridge / CefJSHandler）、进程间消息
handler/    BrowserHandler（CefClient 及各 Handler 实现）、拖拽（OSR drag&drop）
control/    CefControl（离屏渲染 + 输入转发）、CefNativeControl（有窗模式）
manager/    CefManager（初始化、消息循环、DropTarget 管理）
```

## 输入事件转发

`CefControl::MessageHandler` 是宿主窗口的消息过滤器，把窗口消息转换为 CEF 的输入事件：

| 输入 | 入口 | 说明 |
| --- | --- | --- |
| 鼠标 | `SendButtonDown/Up/DoubleDown`、`SendMouseMove/Wheel/Leave` | 坐标按滚动偏移和 `m_rcItem` 换算到离屏视图 |
| 键盘 | `SendKeyEvent` | 仅当控件拥有焦点时转发 |
| 触摸（第 1 套） | `SendTouchEvent`（`WM_TOUCH`） | Windows 7 起的触摸模型，读取 `HTOUCHINPUT` |
| 触摸（第 2 套） | `SendPointerEvent`（`WM_POINTER*`） | Windows 8+ 的指针模型，读取 `POINTER_TOUCH_INFO` / `POINTER_PEN_INFO` |

两套触摸模型的关系：

- `WM_POINTER*` 由 duilib 的 `ApiWrapper` 动态加载（`ui::GetPointerTypeWrapper` 等），
  在 Windows 7 上取不到函数时直接返回，触摸由 `WM_TOUCH` 承接，因此两套可以并存；
- 两者都只接管**落在控件 `m_rcItem` 内**的 `DOWN`，并按触点/指针 id 跟踪后续 `MOVE`/`UP`；
  不是从本控件开始的输入不消费（`bHandled=false`），交给 duilib 的其他控件处理；
- 接管时 `SetFocus` 并持有捕获，`UP`/取消时释放；取消事件用最近一次的控件内坐标兜底；
- 坐标统一换算为「屏幕 → 宿主客户区 → 控件内容区（含滚动偏移）」，CEF 得到的是相对离屏视图的坐标；
- `WM_TOUCH` 的 `HTOUCHINPUT` 句柄：接管时由 `SendTouchEvent` 关闭并标记 `bHandled`，
  未接管时保持未关闭状态，由 `ui::Window::OnTouch` 负责关闭，避免双重关闭；
- `WM_POINTER*` 没有句柄，接管时直接 `bHandled=true` 阻止 duilib 再把同一指针转成 `WM_TOUCH`。

已知限制：同一条 `WM_TOUCH` 消息里如果同时包含落在不同控件上的多个触点，
本控件只转发自己的触点，但整条消息仍会被消费，其余触点的 duilib 处理会被跳过。

## 构建与内核版本

依赖 `UILib/third_party/cef_wrapper` 中的 CEF 109 封装层与运行时，
构建、链接契约和内核升级步骤见 `UILib/third_party/cef_wrapper/README.md`。

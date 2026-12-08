# Core 目录说明

## ScrollableBox 的滚动输入与平滑滚动

`ScrollableBox`（`Box.h` / `Box.cpp`）把不同输入设备的滚动统一到同一套动画引擎：

| 输入 | 路径 | 行为 |
| --- | --- | --- |
| 鼠标滚轮 | `Window` → `kEventMouseScrollWheel`（冒泡到 `ScrollableBox`）→ `LineUp/LineDown` | 平滑动画，连续滚动累加动画终点 |
| 滚动条（拖动滑块） | `ScrollBar` → `m_pOwner->SetScrollPos` | 直接跟手；同时终止正在播放的滚动动画 |
| 滚动条（点击轨道/箭头） | `LineUp/LineDown/PageUp/PageDown` | 平滑动画 |
| 键盘 ↑/↓ | `kEventKeyDown` → `LineUp/LineDown` | 平滑动画 |
| 键盘 PageUp/PageDown、Home | `SmoothScrollBy` / `SmoothScrollTo` | 平滑动画 |
| 键盘 End | `EndDown`（原有的 render offset 动画） | 平滑动画 |
| 触摸（WM_TOUCH） | `kEventTouchDown/Move/Up` | 拖动 1:1 跟手，松手按速度惯性滚动 |
| 触摸/笔（WM_POINTER） | `kEventPointDown/Move/Up` | 同上；按下落在子控件上时靠窗口捕获状态判断松手 |
| 程序调用 | `LineUp/LineDown/PageUp/...` | 默认带动画；`SetScrollPos` 直接定位并终止动画 |

实现要点：

- 离散输入的动画统一入口是 `StartVScrollAnimation()`（`SmoothScrollTo` 绝对定位、`SmoothScrollBy` 相对滚动）；
  动画播放中同方向滚动会累加到终点，反方向滚动会以当前位置为基准重新设定目标。
- 触摸/指针拖动由 `HandleMessage` 处理：按下终止滚轮动画、记录时间戳；移动时直接调用
  `TouchUp/TouchDown`（1:1 跟手）并做速度采样；抬起时 `EndTouchDrag` 依据速度启动惯性动画。
- 惯性参数集中在 `Box.cpp` 顶部：`kTouchFlingMinSpeed`、`kTouchFlingMaxSpeed`、
  `kTouchFlingMilliseconds`、`kTouchFlingIdleMs` 等；松手前停顿超过 `kTouchFlingIdleMs`
  不会触发惯性。
- 拖动开始时会把接收按下的子控件 `SetMouseFocused(false)`，避免拖动结束触发子控件点击。
- `SetScrollPos` 带来源标记（`m_bScrollAnimationUpdating`）：动画回调更新位置时不会终止动画，
  其它来源（滚动条拖动、业务代码）会终止动画，避免两套位置更新互相覆盖。

已知限制（事件路由层面，未在本次修改中调整）：

- `WM_TOUCH` 的 DOWN/MOVE/UP 会从子控件冒泡到 `ScrollableBox`，因此触摸拖动在子控件上按下时也能滚动并触发惯性。
- `WM_POINTER` 的 DOWN/UP 会被子控件在 `Control::HandleMessage` 中消费（`m_bReceivePointerMsg` 默认为 true），
  不会冒泡。因此指针/笔在子控件上按下时：`ScrollableBox` 用第一个 MOVE 补拖动基准后仍可 1:1 滚动；
  松手时虽然收不到 UP，但拖动期间会按 `kTouchDragPollMs` 轮询窗口捕获状态（`Window::SetCapture` / `ReleaseCapture`），
  捕获释放即视为松手，仍能按最后一帧速度触发惯性。

## 控件的颜色设置与颜色值解析

控件的颜色属性（背景色、状态色、边框色、loading 背景色等）统一以字符串保存，取值分两类：
颜色名称，或颜色值（颜色字面量）。

| 写法 | 示例 | 说明 |
| --- | --- | --- |
| 颜色名称 | `ThemeDefault` | 先查窗口内颜色（`Window::AddTextColor`），再查全局颜色（`GlobalManager::AddTextColor`） |
| ARGB 颜色值 | `#FF281E60` | 8 位十六进制，按 `AARRGGBB` 解析 |
| RGB 颜色值 | `#281E60` | 6 位十六进制，alpha 固定为 `0xFF`（不透明） |

各部分职责：

| 代码 | 职责 |
| --- | --- |
| `ColorUtil::ParseColor` / `ToColorString` | 只做颜色字面量与 `DWORD` ARGB 的相互转换，不访问任何颜色表 |
| `GlobalManager` | 全局颜色名称表；`GetTextColor` 在名称不存在时按颜色字面量解析 |
| `Window` | 窗口内颜色名称表；`GetTextColor` 同样支持颜色字面量 |
| `Control::GetWindowColor` | 控件侧解析顺序：窗口名称 → 全局名称 → 颜色字面量 |

因此下面几种设置方式等价：

```cpp
pControl->SetBkColor(L"ThemeDefault");
pControl->SetBkColor(L"#FF281E60");
pControl->SetBkColor(0xFF281E60);                              // 新增的 ARGB 重载
pControl->SetStateColor(kControlStateHot, 0x80281E60);         // 新增的 ARGB 重载
pControl->SetBorderColor(L"#80281E60");
```

规则与约定：

- `#` 前缀必需，十六进制字符大小写不敏感，首尾空白字符会被忽略。
- 位数只能是 6 或 8；位数不符、缺少 `#`、含非十六进制字符都视为解析失败。
- 解析失败的值按 `0`（全透明黑）处理，即该颜色不绘制；`AddTextColor` 在调试版对非法颜色值断言，
  便于发现主题 XML 中的笔误。
- `#00000000` 是合法的全透明黑色，解析成功但结果同样是 `0`；需要区分“透明”和“解析失败”时，
  使用 `ColorUtil::ParseColor` 的 `bool` 返回值。
- 主题 XML 的 `<TextColor value="#...">`、`<Global linkfontcolor="#...">` 与代码里的
  `SetAttribute(L"bkcolor", L"#...")` 走同一套解析，不需要先在 global.xml 注册颜色名称。

验证程序：`Temp/colortest/color_test.cpp`（`Temp/colortest/build.cmd` 一键编译运行），覆盖 6/8 位、大小写、空白、非法格式、名称/字面量解析顺序，
以及 `SetBkColor` / `SetStateColor` / `SetBorderColor` 的字符串与 ARGB 两种写法，并通过 GDI+ 实际绘制像素校验颜色值确实生效。

## 字体查找与缺失字体

字体通过 `GlobalManager::AddFont` 注册到全局字体表，`AddFont(..., bDefault=true)` 的那一项同时成为默认字体 id。`bBold` 直接使用 `FW_BOLD`；旧实现从 `DEFAULT_GUI_FONT` 的 400 再加 700，得到非法的 1100。DirectWrite 的 `CreateTextFormat` 对字重再做 1..999 兜底，因此 `systebold_*`/`arial_bold_*` 等粗体标题不会再消失。

| 接口 | 缺失字体 id 时的行为 |
| --- | --- |
| `GetTFontInfo(id)` / `GetFontInfo(id, hdc)` | 返回 `nullptr`，调试版也不断言（缺失 id 是合法运行状态） |
| `GetFont(id)` | 返回 `NULL` |
| `GetFontInfo(HFONT, hdc)` | 返回 `NULL` |

约定：

- 字体 id 为空时先替换为默认字体 id（`m_sDefaultFontId`，由 `bDefault` 的 `AddFont` 设置），再查表；
  `Startup` 之前或皮肤没有默认字体时该 id 为空，查找同样只是未命中。
- 查不到时必须返回空指针，不能解引用 `std::map::end()`：旧实现只在调试版断言，发布版会把 map 节点头当
  `TFontInfo*` 读出来，`GetFont` 随后从该“对象”里取出一个垃圾 `HFONT`，调用方用这个句柄选入 DC 时随机崩溃。
- 调用方负责回退：D3D11 后端通过 `GetFontSpec()` 取 `FontSpec`（缺失时返回内置默认描述），GDI+ 后端在
  `GetFont` 返回 `NULL` 时使用 `DEFAULT_GUI_FONT`；`RichEdit` 依次尝试自身字体 id、当前字体 id 和空 id。
- 主题 XML 中的字体 id 写错只会退化为默认字体绘制；不崩溃，也不在调试版弹断言。

## 窗口呈现路径

- `Window::Paint` 渲染完成后调用 `IRenderContext::PresentToWindow(dirty, alpha)`；呈现方式完全由窗口选中的后端决定（D3D11 窗口交换链 / D3D11 DComp / GDI+），通用层不再调用 `UpdateLayeredWindow`/`BitBlt`。
- 普通窗口使用 D3D11（`CreateSwapChainForHwnd` 窗口交换链直接呈现）；分层窗口在 Win8+ 使用 D3D11 + DirectComposition（`WS_EX_NOREDIRECTIONBITMAP`），DComp 不可用时才回退 GDI+（`WS_EX_LAYERED`/`UpdateLayeredWindow`）。窗口创建时按工厂报告的 `LayeredWindowMode` 选择样式；开关关闭时请求被拒绝，按普通窗口创建。
- 无重定向表面的分层窗口不会产生系统更新区域，`Window::Invalidate()` 另行累积 `m_pendingPaintRect` 供 `Paint()` 消费；否则首帧后重绘会被跳过。
- D3D11 窗口直接渲染到轮换的交换链后缓冲。flip 模型通过 `GetBackBufferAge()==2` 补绘上一帧脏区；Win7 `DISCARD` 返回 `RequiresFullRepaint()==true`，整窗重绘。这样既避免控件显隐后鼠标移动露出上上帧，也不退化为每帧全窗绘制。
- `Control::UpdatePaintBounds()` 缓存自身+后代+阴影/位移的绘制包围盒，`Box/ScrollableBox::PaintChild` 先用脏区裁剪；只有布局、`SetPos`、`SetRenderOffset` 或根尺寸变化才重算，减少每帧控件树遍历/虚绘制调用。
- RichEdit 的 `TxInvalidateRect` 改为失效**整个控件矩形**，而不是只失效文本更新子矩形。桥接每次从当前后缓冲读取整个控件背景再 `TxDraw`；若只重绘子矩形，其余区域可能是上上帧内容，输入时会出现部分文本闪烁。控件通常很小，整控件重绘的代价可控。
- `Box::Remove`/`RemoveAt`/`RemoveAll` 在移除控件前失效其旧矩形，并在结构变化后失效父容器。否则列表过滤到空时，被移除项的文字会残留在轮换后缓冲中，下一次局部重绘时闪一下。
- `Window::Init` 通过 `IRenderContext::SetHostWindow(m_hWnd)` 把上下文绑定到窗口，交换链由后端按需创建/重建（尺寸变化时 `ResizeBuffers`）。

## 分层窗口的重绘与缩放不变量

- 分层窗口（`WS_EX_LAYERED`）在尺寸变化时不会从系统拿到更新区域、也不会收到 `WM_PAINT`：实测 `SetWindowPos` 只发 `WM_SIZE`，其 `GetUpdateRect` 为空。因此 `Window` 在 `WM_SIZE` / `WM_EXITSIZEMOVE` 主动 `Invalidate` 整个客户区，并对分层窗口只保留一个待处理的 `WM_PAINT`（拖动时不会堆积重复消息）。
- 每次 `Paint` 都保证根控件与客户区一致：若根控件的 rect 与 `rcClient` 不同（重绘由 hover、动画、tooltip 或 `ReloadSkin` 重建控件树触发时都可能发生），先 `SetPos(rcClient)` 再绘制。否则会出现“渲染目标已经按新尺寸重建、控件树还停在旧尺寸”，表现为内容缩在左上角、其余区域被清成黑色，而 RichEdit 等子窗口位置错乱。
- 拖动边框期间（`WM_ENTERSIZEMOVE` → `WM_EXITSIZEMOVE`）`WM_SIZE` 合并到 16ms 定时器，约 60Hz 重排 + 重绘，并且通过 `IRenderContext::SetInteractiveResize` 让 D3D11 后端临时关闭 MSAA，松手后恢复。
- 排查开关：设置环境变量 `DUILIB_PAINT_TRACE=1` 后，每次绘制会向工作目录的 `duilib_paint_trace.log` 追加一行，记录 client/ctx 尺寸、`Resize` 结果、脏矩形、根控件 rect、present 的位置/尺寸/是否整窗/是否成功，用于区分“客户区尺寸过期”“布局过期”“present 被跳过”。

## 控件的缓存渲染上下文

- `Control::Paint` 的两条缓存路径（`IsUseCache()` 与 `IsAlpha()`）共用 `GetRenderContext()` 创建的离屏上下文，缓存内容由 `m_bCacheDirty` 控制：只有尺寸变化（`Resize` 返回 true）、属性/内容变化（`Invalidate` → `SetCacheDirty(true)`）才重绘缓存。
- 缓存上下文来自窗口的渲染工厂（`Window::GetRenderFactory()`），保证与合成它的主上下文属于同一后端。上下文跨帧保留，不每帧销毁；控件销毁（窗口析构/换肤重建）时随控件一起释放。
- 合成缓存统一调用 `IRenderContext::DrawCachedContent()`，由后端直接完成纹理四边形（D3D11）或 `AlphaBlend`（GDI+）；不再通过 `GetPresentDC()` 取 DC。

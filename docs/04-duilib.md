# Duilib（UILib/Duilib）技术文档

> 适用工程：`机房工具箱2.0`（MSBuild / VS2022 / v143）。本文以 `UILib/Duilib` 工程文件与当前源码为准；README、`docs/` 与代码不一致处集中在 §9.2。

## 1. 定位与职责

`UILib/Duilib` 是本仓库使用的 DuiLib 分支（源自 NIM Duilib，MIT 许可），编译为静态库 `DuiLib.lib` 供 Main 链接。它负责：

- 解析皮肤 XML，构建 `Control`/`Box` 控件树，完成测量、布局与绘制；
- 封装 Win32 无边框窗口、分层窗口、阴影、焦点、鼠标捕获、触摸/指针输入；
- 提供按钮、文本、列表、树、富文本、下拉框、进度条、滚动条等基础控件；
- 提供字体、颜色、通用样式（class）、多语言、图片缓存、ZIP 资源管理；
- 通过 `IRenderContext` 抽象同时支持 GDI+ 与 D3D11 两套渲染后端。

它不负责应用消息循环、业务逻辑、进程/网络功能。消息循环由 Main 的 `nbase::FrameworkThread` 提供（`Main/src/Entry.cpp:36`）。所有 UI 对象必须在 `GlobalManager::Startup` 所在线程创建和使用。

### 1.1 与经典 DuiLib / 上游文档的命名差异

本仓库是 NIM Duilib 风格的二次定制版，`namespace ui`，**没有**经典 DuiLib 的 `CPaintManagerUI`、`CWindowWnd`、`RenderEngine`；全仓库 `.h/.cpp/.md/.xml` 中检索不到这三个符号，直接套用网上经典 DuiLib 教程会找不到类。

| 经典 DuiLib | 本仓库实现 | 说明 |
| --- | --- | --- |
| `CPaintManagerUI` | `ui::Window`（`Core/Window.h`） | 持有根控件、渲染上下文、焦点、消息过滤器、名称索引 |
| `CWindowWnd` | `ui::WindowImplBase`（`Utils/WinImplBase.h`） | 窗口生命周期 + 皮肤加载 + 消息分发 |
| `RenderEngine` | `IRenderContext`/`IRenderFactory`（`Render/IRender.h`） | 由 `RenderFactory_D3D11` / `RenderFactory_GdiPlus` 实现 |
| `INotifyUI` | `EventCallback` + `EventMap`（`Utils/Delegate.h`） | `std::function<bool(EventArgs*)>` |

### 1.2 本仓库可见的定制点

- **D3D11 后端**：`Render/D3D11/` 提供纯 GPU 渲染路径，默认用于普通窗口；分层窗口在 Windows 8+ 走 DirectComposition，DComp 不可用（如 Win7）时才回退 GDI+。选择逻辑集中在 `Render/Backends/BuiltInBackends.cpp`，通用层只调用 `RenderBackendRegistry`（`Core/GlobalManager.cpp`）。
- **窗口重绘不变量**：分层窗口在 `WM_SIZE`/`WM_EXITSIZEMOVE` 主动 `Invalidate`，每次 `Paint` 前把根控件同步到客户区（`Core/README.md`）。
- **交互式缩放**：拖动边框期间用 16ms 定时器合并 `WM_SIZE`，并通知后端临时关闭 MSAA（`Core/Window.cpp`）。
- **平滑滚动/触摸惯性**：`ScrollableBox` 统一滚轮、滚动条、键盘、`WM_TOUCH`、`WM_POINTER` 的滚动动画（`Core/README.md`）。
- **颜色字面量**：`#AARRGGBB`/`#RRGGBB` 可直接用于 XML 和 `SetBkColor` 等接口，并新增 ARGB `DWORD` 重载（`Core/ColorUtil.*`）。
- **UIAutomation 与工程化**：`_MSC_VER >= 1928` 时 `UIlib.h` 自动定义 `ENABLE_UIAUTOMATION` 并链接 `uiautomationcore.lib`，`Automation/` 提供各控件 Provider；工程已升级到 v143、C++17、`/utf-8`、x64、静态库。

## 2. 在系统中的位置

```text
Main.exe / Main.cpl
  └─ MainWindow : ui::WindowImplBase
       ├─ #include "Duilib/UIlib.h"
       ├─ CustomBaseItem<BoxT> : BoxT, CustomItem
       └─ link DuiLib.lib + base_d.lib/Base.lib + ui_components.lib
                    │
        UILib/Duilib/DuiLib.lib
          ├─ Core / Control / Box / Render / Utils / Animation / Automation
          └─ Base/（nbase 头文件，由 Main 提供 base_d.lib/Base.lib）
```

依赖是单向的：Duilib 不依赖 Main。Duilib 源码引用 `Base/win32/*`、`base/thread/*` 等 nbase 头文件，但 `DuiLib.vcxproj` 没有 Base 的工程引用，nbase 符号由最终 EXE/DLL 链接 `base_d.lib` 或 `Base.lib` 解决。

## 3. 构建属性

| 项 | 值 |
| --- | --- |
| 工程 | `UILib/Duilib/DuiLib.vcxproj`，GUID `{E106ACD7-4E53-4AEE-942B-D0DD426DB34E}` |
| 配置 | `Debug`/`Release` × `Win32`/`x64`，共 4 个 |
| 输出类型 | `StaticLibrary`，`UseOfMfc=false`，`CharacterSet=Unicode` |
| 工具集/语言 | `v143`，`WindowsTargetPlatformVersion=10.0`；C++17（`stdcpp17`），附加 `/utf-8` |
| Debug | `/MTd`（`MultiThreadedDebug`）、优化关闭、`BasicRuntimeChecks`、PCH=`stdafx.h` |
| Release | `/MT`（`MultiThreaded`）、`MaxSpeed`、`WholeProgramOptimization` |
| 输出 | Debug：`$(SolutionDir)Lib\$(Platform)_d`；Release：`$(SolutionDir)Lib\$(Platform)`；文件名均为 `DuiLib.lib` |
| 中间目录 | `$(SolutionDir)Temp\DuiLib\$(Configuration)_$(Platform)\` |
| 包含目录 | `.\;..\;..\..\`（Duilib、UILib、仓库根） |
| 库依赖 | 显式：`comctl32 gdiplus msimg32 winmm imm32 shlwapi windowscodecs`；`#pragma`：`d3d11 dxgi dwrite`，UIA 开启时 `uiautomationcore` |
| 文件规模 | 76 个 `.cpp`、85 个 `.h`（工程项统计） |

工程仍是 `ToolsVersion="12.0"` 并导入 `UpgradeFromVC60.props`，但实际配置已改为 v143。未定义 `UILIB_DLL`，所以 `UILIB_API` 为空，`UIlib.cpp` 的 `DllMain` 不产生导出语义。**CRT**：Debug 为 `/MTd`、Release 已统一为 `/MT`（原先 Release 为 `/MD`，与 Main 的 `/MT` 冲突，已修正）；四个配置现在都能与 Main 的静态 CRT 直接链接。

## 4. 目录结构

| 目录 | 职责 | 代表文件 |
| --- | --- | --- |
| `Core/` | 窗口、控件基类、容器、XML 构建、全局资源 | `Window.*`、`Control.*`、`Box.*`、`WindowBuilder.*`、`GlobalManager.*`、`Markup.*` |
| `Control/` | 具体控件；部分为头文件模板 | `Button.h`、`Label.h`、`CheckBox.h`、`List.*`、`RichEdit.*`、`Combo.*`、`TreeView.*`、`Menu.*` |
| `Box/` | 布局容器实现 | `HBox.*`、`VBox.*`、`TileBox.*`、`TabBox.*`、`ChildBox.*` |
| `Render/` | 后端无关接口 + 后端组装 + GDI+/D3D11 实现 + SVG 光栅化 | `IRender.h`、`ImageSource.*`、`RenderBackend.h`、`Backends/*`、`GDI+/*`、`D3D11/*`、`nanosvg*.h` |
| `Utils/` | 窗口基类、DPI、多语言、字体、字符串、ZIP、阴影、定时器 | `WinImplBase.*`、`DpiManager.*`、`MultiLangSupport.*`、`StringUtil.*`、`UnZip.*`、`TimerManager.*` |
| `Animation/`、`Automation/` | 属性动画；UIAutomation Provider | `AnimationManager.*`；`UIA*Provider.*` |
| `docs/` | 控件/容器/工具说明（部分为上游文档） | `SUMMARY.md`、`GETTING-STARTED.md`、`GLOBAL.md`、`Controls/*.md` |

**没有独立 `Layout/` 目录**：`Layout` 基类在 `Core/Box.h`，具体布局 `HLayout`/`VLayout`/`TileLayout` 在 `Box/*.cpp`（`TabBox`/`ChildBox` 用普通 `Layout` 并重写行为）。`Control/Label.h`、`Button.h`、`CheckBox.h`、`Option.h` 是头文件模板，所以 `Control/` 只有 11 个 `.cpp` 却有 15 个头文件。`Control/NumberEdit.*` 在磁盘上存在但未加入工程，不参与编译；`Render/nanosvg*.h` 由 `SvgUtil.cpp` 直接包含。

## 5. 核心机制

### 5.1 窗口与消息循环

`Window::Create()` 注册窗口类（类名来自 `GetWindowClassName()`），按 `isLayeredWindow` 向 `RenderBackendRegistry` 请求对应能力的工厂：`Composition` 加 `WS_EX_NOREDIRECTIONBITMAP`（DirectComposition），`AlphaComposition` 加 `WS_EX_LAYERED`（GDI+ 回退），都不支持时按普通窗口创建。创建后统一去掉 `WS_CAPTION`（`Core/Window.cpp`）。Main 创建主窗口时传 `false`，主窗口是普通窗口，由 D3D11 窗口交换链直接呈现；分层窗口（菜单/阴影等）优先由 D3D11 + DComp 呈现。

消息链是 `__WndProc` → `Window::HandleMessage` → `DoHandlMessage`（依次执行 `m_aMessageFilters`，处理 WM_PAINT/WM_SIZE/鼠标/触摸/键盘），未处理则 `CallWindowProc`；`WindowImplBase::HandleMessage` 先把 WM_CREATE/WM_CLOSE/WM_SIZE 等分派到 `OnCreate/OnClose/OnSize`，未命中再调用 `Window::HandleMessage`。

`WindowImplBase::OnCreate()` 顺序：`Init()` → `SetWindowResourcePath(GetSkinFolder())` → `WindowBuilder::Create()` → `Shadow::AttachShadow()` → `AttachDialog()` → `InitWindow()`；随后按固定名字自动绑定 `closebtn`、`minbtn`、`maxbtn`、`restorebtn`（`Utils/WinImplBase.cpp:293-356`）。XML 加载失败弹 `MessageBox` 并返回 -1。`OnFinalMessage()` 回收根控件并 `delete this`，所以子类必须用 `new` 创建。

### 5.2 XML 构建：WindowBuilder

```cpp
// Main/resources/themes/default/MainWindow/Main.xml（节选）
<Window size="580,400" caption="0,0,90,32" shadowattached="false" sizebox="0,0,0,0">
  <VBox name="root">
    <HBox height="32" bkcolor="BackgroundDefault" name="titlebkg">
      <Button class="btn_wnd_close" name="closebtn" width="45"/>
    </HBox>
    <VListBox width="128" name="Tab"> ... </VListBox>
  </VBox>
</Window>
```

- `WindowBuilder::Create()` 接受 `STRINGorID`：首字符是 `<` 时按 XML 字符串解析，否则按文件路径；启用 ZIP 时优先从内存读取（`Core/WindowBuilder.cpp:11-51`）。
- 根节点 `<Global>` 加载 `FontResource`、`Font`、`Class`、`TextColor`；`<Window>` 加载窗口级 `Class`、`TextColor` 及窗口属性（`size`、`mininfo`、`maxinfo`、`heightpercent`、`sizebox`、`caption`、`roundcorner`、`shadowattached`、`shadowimage`、`shadowcorner`、`alphafixcorner`、`textid`、`renderalpha` 等）。
- 控件创建顺序：`CreateControlByClass()` 内建控件 → `GlobalManager::CreateControl()`（`Startup` 的全局回调）→ 窗口级 `CreateControl()` → 断言并跳过。
- `_Parse()` 先 `SetWindow()`、递归子节点，再逐条 `SetAttribute()`，最后 `Box::Add()`。注意：源码注释称 `selected` 等属性需要先 Add 到父容器，但实际顺序是属性先于 Add（`Core/WindowBuilder.cpp:479-500`），修改这段或依赖该行为时需复核。`class` 必须是第一个属性（`Core/WindowBuilder.cpp:380、484`）。
- 支持 `<Include source="..." count="N"/>`。`<Event type="..." receiver="..." applyattribute="..."/>` 与 `<BubbledEvent/>` 是“声明式属性应用”，不是 C++ 回调：事件触发时把 `applyattribute` 属性串应用到 `receiver`。`type` 只接受 `StringToEnum()` 覆盖的字符串（`Core/Define.cpp`），其中**没有 `click`**，按钮点击请用 `Button::AttachClick`。
- 有 `name` 的控件在 `Window::InitControls()` 时进入名称哈希，`FindControl(name)` 按哈希查找；后加入的同名控件覆盖先前的表项。

### 5.3 控件树与布局

`PlaceHolder` 保存名称、窗口、父容器、`m_rcItem`、固定/最小/最大尺寸、`margin`、对齐、`float`；`Control` 增加绘制、状态、事件、动画；`Box` 是容器，默认 `Layout` 且 `m_bAutoDestroy=true`，销毁容器会销毁子控件。`Box::Remove/RemoveAt/RemoveAll` 在窗口存在且 `m_bDelayedDestroy`（默认 true）时走 `Window::AddDelayedCleanup`：先 `SetWindow(NULL)` 摘掉窗口与父指针，再由 `WM_APP+1` 统一 `delete`。`AddDelayedCleanup` 同时把本窗口的悬停/新悬停/按下/指针/按键/焦点指针中落在被删子树里的引用清空，避免延迟销毁后这些指针悬空（下一帧鼠标移动会访问已释放控件）。

- `HBox`/`VBox` 用 `HLayout`/`VLayout`，`TileBox` 用 `TileLayout`，`TabBox`/`ChildBox` 用普通 `Layout` 并重写 `Add`/`Init`/`SetPos` 等行为。`DUI_LENGTH_STRETCH=-1`（`width="stretch"`）占满剩余空间，`DUI_LENGTH_AUTO=-2`（`width="auto"`）按内容估算，`DUI_NOSET_VALUE=-1` 表示不设置。
- `minwidth`/`maxwidth` 只是对估算结果的上下钳制（`if (sz.cx < minwidth) sz.cx = minwidth`），**不是拉伸手段**：`SetMinWidth(DUI_LENGTH_STRETCH)` 里的 -1 永远小于实际宽度，不会产生任何效果；要让控件占满剩余空间，必须把固定宽/高设为 `stretch`（`SetFixedWidth(DUI_LENGTH_STRETCH)` 或 XML `width="stretch"`）。`HBox` 会把剩余宽度均分给所有 `stretch` 子控件，`VBox` 则均分高度。
- `padding` 是容器内边距，`childmargin` 是子控件额外间距，子控件 `margin` 参与 `EstimateSize()`/`Arrange()`；`float="true"` 由 `Layout::SetFloatPos()` 按 `margin`/`halign`/`valign` 定位。
- `ListBox` 在 `Box` 上增加选中、键盘导航、滚动，`ListContainerElement` 是列表项。XML 中 `ListBox` 被创建为 `new ListBox(new Layout)`，**不会纵向排列**；纵向列表必须写 `VListBox`（`VLayout`），横向写 `HListBox`，网格写 `TileListBox`。
- `ScrollableBox` 提供 `SetScrollPos`、`LineUp/LineDown`、`PageUp/PageDown`、`HomeUp/EndDown`、`SmoothScrollTo/By`、`EnsureVisible`；滚轮/触摸/笔输入统一转成平滑动画。

### 5.4 绘制与渲染后端

`Startup()` 通过 `RenderBackendRegistry` 取得默认工厂；`SetRenderOptions()` 必须在 `Startup()` 之前调用，用于开关分层窗口（`MainThread.cpp` 的 `kEnableLayeredWindows`）。

渲染抽象是后端无关的：`IRender.h` 不出现 `HDC`、`HBITMAP`、`BitBlt` 等平台渲染类型。文字由 `FontSpec` 描述，图片由 `IImageSource`（32bpp BGRA 像素帧）描述，呈现由 `PresentToWindow()` 负责。

```text
Window::Paint()
  → 取脏矩形（首次布局为空则整窗）→ 同步根控件到客户区 → Resize
  → ClearAlpha/Clear → AutoClip → root Paint/PaintChild → alpha 修补
  → PresentToWindow(dirty, alpha)
        D3D11：交换链 Present
        GDI+：分层窗口 UpdateLayeredWindowIndirect / 普通窗口 BitBlt
```

选择规则：

- 普通窗口使用 D3D11；D3D11 自检失败时，分层开关打开则回退 GDI+，关闭则启动失败。
- 分层窗口需要逐像素 alpha：开关打开时优先 D3D11 + DirectComposition（`LayeredWindowMode::Composition`，Win8+）；DComp 不可用时回退 GDI+（`AlphaComposition`）；开关关闭时该请求被拒绝，窗口按普通窗口创建并使用 D3D11。
- 分层窗口没有重定向表面，`GetUpdateRect` 恒为空：`Window::Invalidate()` 会累积 `m_pendingPaintRect`，`Paint()` 用它代替系统更新区域。否则首帧后不再重绘，动画/透明度/菜单内容都会停在旧帧。
- 非分层窗口使用 `CreateSwapChainForHwnd` 的窗口交换链，直接渲染到 `GetBuffer(0)` 的后缓冲；不做内容纹理到后缓冲的拷贝，也不做 GPU→CPU 回读。窗口路径为单采样，避免 MSAA 容量与后缓冲尺寸不一致；缓存上下文仍保留 MSAA。
- 防截屏（`SetWindowDisplayAffinity`）会切换 DWM 合成该窗口的路径：受保护路径按“窗口原点”合成内容、不认自定义非客户区内缩，切换后整窗画面会偏 `(-left,-top)`，而且 DWM 要等客户区重新计算后才纠正（与交换链是 flip 还是 DISCARD 无关）。D3D11 后端在 `EnsureSwapChain()` 里每帧比对 `GetWindowDisplayAffinity()`：受保护时改用经重定向表面呈现的 `DISCARD` 链（缓冲始终是客户区大小、不扩到整窗，边框带留给 DWM 画原生阴影，所以没有黑边），亲和性变化时重建交换链并整窗重绘；`Window::Paint` 在亲和性变化的下一帧用一次不可见的 1px 尺寸往返强制重算客户区，把 DWM 的偏移纠正回来。关闭防截屏后恢复 flip 脏区补绘。
- 交换链后缓冲会轮换且没有 buffer-age 跟踪，局部重绘会在未覆盖区域露出上上帧内容：`IRenderContext::RequiresFullRepaint()` 让 D3D11 窗口每帧整窗重绘，修复“控件显隐后移动鼠标闪烁”；GDI+ 持久表面仍可局部更新。
- 分层窗口同样直接渲染到 `CreateSwapChainForComposition` 的后缓冲，窗口整体透明度由 `IDCompositionEffectGroup` 施加，不再重绘/拷贝全屏四边形。
- Win7 没有 DirectComposition，逐像素透明的分层窗口（菜单/阴影）仍只能回退 GDI+；主窗口、按钮、普通控件与缩放路径使用 D3D11 直接后缓冲，不再经过 GDI。
- 每个窗口持有自己的工厂与 `IRenderContext`；控件缓存上下文、控件内创建的画笔/路径也来自该窗口的工厂，因此同进程内两种后端的窗口可以并存。

D3D11 细节见 `Render/README.md`：离屏 `B8G8R8A8_UNORM`、8x→4x→2x→1x MSAA 回退、256px 容量复用、`ID3D11DeviceContext1::ClearView` 局部清空、交互式缩放关闭 MSAA、DirectWrite 文字、纹理图片、staging 读回。`IRenderContext` 的关键接口是 `Resize`、`Clear`、`SupportsPartialClear`、`ReadPixels`、`DrawPixels`、`DrawImage`/`DrawImageRotated`、`DrawCachedContent`、`SetClip/SetRoundClip/ClearClip`、`Save/Restore`、`PresentToWindow`。

`D3D11/` 目录内不出现任何 GDI/GDI+ 调用；旧实现里的 DIB 镜像、`GetDC`/`BitBlt` 互操作、GDI 字体度量与 `ExtTextOut` 字形抓取都已移除。无窗口 RichEdit、CEF/wke、视频等平台绘制改为在控件自己的私有位图上完成后通过 `DrawPixels` 上传，属于下一轮去除的过渡桥接。

RichEdit 桥接的 CPU 优化：不透明背景直接填充私有表面，不再每帧 `ReadPixels`（避免 `Map` 等待 GPU）；文本表面缓存，文本/选区/尺寸不变才复用；交互式拖拽缩放期间尺寸一变就按新尺寸重新渲染文本（不拉伸上一帧）。实测 Release 下动画回调约 0.5% 单核、手动重绘约 1–2% 单核、按钮/整窗重绘约 1% 单核，合成/缩放约 7–12% 单核（12 逻辑核时任务管理器总量约 0.6–1.0%）。

### 5.5 资源、主题与颜色

`GlobalManager::Startup(resourcePath, callback, bAdaptDpi, theme=L"themes\\default", language=L"lang\\zh_CN")` 把 `resourcePath + theme` 设为资源根，随后 `LoadGlobalResource()` 读取 `global.xml`。启动前可调用 `OpenResZip()` 把 `Style.zip` 设为资源包，之后 XML、图片、语言文件优先从 ZIP 读取；`GetResPath()` 先按“资源根 + 窗口资源目录”找，再退回资源根。

- `global.xml` 的 `<Font>` 注册字体（`default="true"` 成为默认字体 id）、`<TextColor>` 注册颜色名、`<Class>` 注册通用样式（属性串需 XML 转义）；`<FontResource>` 可加载外部字体。
- 图片按 scale 自动尝试 `name@150.png` 这类 DPI 变体（`GetDpiImageFullPath`），按路径 `shared_ptr` 缓存；解码使用 WIC（PNG/JPEG/GIF 等），GIF 按 disposal/offset/transparency 合成完整画布帧。删除缓存项递增 `GetResourceGeneration()`，供 D3D11 纹理/字形缓存失效。
- 颜色解析顺序：窗口名称表 → 全局名称表 → `#AARRGGBB`/`#RRGGBB`；非法值按 0（全透明）处理，调试版断言。字体 id 缺失时 `GetFont()` 返回 `NULL`，绘制回退 `DEFAULT_GUI_FONT`，不会崩溃。

### 5.6 DPI 与多语言

`DpiManager` 是单例：`GetSystemDPI()`、`GetMainMonitorDPI()`、`GetMonitorDPI()`、`GetDPIFromRegistry()`、`SetAdaptDPI()`、`SetScale()`、`ScaleInt/Size/Point/Rect()`。只有 `Startup(..., bAdaptDpi=true)` 才启用缩放并按主显示器 DPI 设初始比例；Main 传 `false`，当前界面按 100% 布局。代码没有 `WM_DPICHANGED` 分支，`docs/Utils/WindowImplBase.md` 里的 `OnDpiChanged` 在本版本不存在，跨 DPI 显示器需重启或自行重建。

多语言用 `MutiLanSupport::GetInstance()`：`LoadStringTable(path|HGLOBAL)` 载入 `id = 文本` 表，`GetStringViaID(id)` 取文本；XML 的 `textid` 由 `Label::SetTextId()` 等查表，`Window::SetTextId()` 设置窗口标题。语言行必须恰好包含一个 `=`，否则被跳过；缺失 id 在调试版断言并返回空串。

### 5.7 事件与通知

事件类型是 `EventType` 枚举（`Core/Define.h`），事件参数 `EventArgs` 含 `Type`、`pSender`、`ptMouse`、`dwTimestamp`、`chKey`、`wParam`、`lParam`、`pressure`。

- 控件挂接：`AttachAllEvents`、`AttachMouseEnter/Leave/Hover`、`AttachButtonDown/Up`、`AttachSetFocus/KillFocus`、`AttachDoubleClick`、`AttachResize`、`AttachVisibleChange`；`ButtonTemplate::AttachClick` 挂 `kEventClick`，`ListBox::AttachSelect` 挂 `kEventSelect`，`RichEdit::AttachTextChange` 挂 `kEventTextChange`，`Window::AttachWindowClose` 挂 `kEventWindowClose`；`DetachEvent(EventType)` 取消。
- `RichEdit` 的文本变化：原生 `EN_CHANGE` → `OnTxNotify` → `OnTxTextChanged`。后者先按 `SetInputType`（`All`/`NoNumber`/`NoLetter`/`NoOtherChar`，可叠加）做一次遍历过滤（过滤字符与合法字符在同一遍里判定），过滤时用 `m_bFilteringText` 挡住 `SetText` 引起的重入，最后只发一次 `kEventTextChange`；过滤路径的 UIA 值变化由 `SetText` 内部的 `RaiseUIAValueEvent(旧值,新值)` 发出，不再重复。
- 派发顺序：`Window` 把原生消息转成 `kEventMouse*`/`kEventKey*`/`kEventTouch*`/`kEventPoint*` 后调用控件 `HandleMessageTemplate()`；控件先执行 `OnEvent[type]`、`OnEvent[kEventAll]`，再执行 `OnXmlEvent[...]`，最后 `HandleMessage()` 做状态切换/冒泡。`Box` 额外支持 `OnBubbledEvent`/`OnXmlBubbledEvent`，冒泡事件只能由 `Box` 及派生容器接收。
- 回调返回值：同一事件类型的多个回调存在 `CEventSource`（`Utils/Delegate.h`）里，按注册顺序执行，**任一回调返回 false 会立即停止后续回调**；`kEventAll` 是 `HandleMessageTemplate` 里单独的一次派发，不受 `OnEvent[type]` 返回值影响。因此“纯转发”型回调在没有实际订阅者时必须返回 true，否则会吞掉同类型的其它回调（例如 `CustomBaseItem` 自动挂的 `OnItemEvent`）。
- `Window::SendNotify(Control*, EventType, ...)` 发给指定控件；`Window::SendNotify(EventType, ...)` 只触发窗口级 `OnEvent`。业务代码通常用 `Attach*` 而非手动 `SendNotify`。
- 悬停/按下外观：`Control::MouseEnter/MouseLeave` 先算状态再驱动动画。状态为 Normal 时按 `m_bIsMouseDowned` 进入 Hot 或 Pushed；控件有按下色/按下图（`HasPushedState()`，`Label/CheckBox` 有重写）且鼠标仍按着时走 `MousePushAndEnter/MousePushAndLeave`，否则走 `MouseEnter/MouseLeave`。两套淡化都由 `AnimationPlayer` 写 `Control::SetHotAlpha` / `Control::SetPushedAlpha`：
  - hot 淡化：`SetStateColor/SetStateImage/SetForeStateImage(kControlStateHot)` 自动 `SetFadeHot(true)`；绘制端只在 Normal/Hot 状态按 `m_nHotAlpha` 混合 hot 图/色。
  - 按下淡化：对应状态写入时自动 `SetFadePush(true)`（`kAnimationPush`）；`ButtonDown` 直接 `SetPushedAlpha(255)` 保证按下立即生效，`ButtonUp`/`CancelMouseDown` 归零。`m_bIsMouseDowned` 期间绘制端（`Image.cpp` 的 `StateImage`/`StateColorMap`，含 `selected*` 子表）按 `m_nPushedAlpha` 在 normal ↔ pushed 之间混合，所以"按住后拖出控件"会平滑回到普通外观、拖回再恢复按下外观。
  - `ButtonDown` 同时把 `m_nHotAlpha` 归零并停掉 hot 动画（按下期间不使用 hot 混合），避免拖出后残留悬停外观。
- 动画定时器按显示帧节奏运行：`AnimationPlayerBase::StartTimer` 旧实现用 `总时长 / 值域` 作为间隔，常见的 0..255 / 250ms 淡化整数除法得到 1ms，每秒触发上千次回调，每次都让整个 D3D11 窗口重绘，这是 Main 悬停/滚动条动画 CPU 异常的主因。现在所有运行中的动画共用一个 33ms（约 30fps）驱动定时器，数值仍按 QPC 实际时间计算，动画时长和终点不变；`Stop()`/析构会从驱动中移除。
- `SetAlpha`/`SetHotAlpha` 在值未变化时直接返回，避免动画起止的重复失效。回归测试用 Main 实际使用的 9 宫格按钮图集（normal/hot/pushed 三态）驱动 0→255→0，并校验按钮中心像素确实变化/恢复；250ms/0..255 动画只产生 5–20 次回调（实测 6 次）。
- 控件树绘制增加脏区裁剪：`Control::UpdatePaintBounds` 缓存“自身 + 后代 + 阴影/位移”包围盒，`Box/ScrollableBox::PaintChild` 在调用虚绘制前先用它和脏区求交；滚动容器在滚动/偏移非零时保守地不做裁剪，避免内容坐标与窗口坐标混用。
- RichEdit 的 `TxInvalidateRect` 改为整控件失效：桥接从当前后缓冲读取整个控件背景后再 `TxDraw`，只失效文本子矩形会让其余部分保留上上帧内容，输入时出现部分文本闪烁；输入路径新增 `WM_CHAR` 回归。
- `Box::Remove`/`RemoveAll` 移除控件前失效其旧矩形，并在结构变化后失效父容器；列表过滤到无匹配项时会一次性移除全部行，修复旧行文字残留在后缓冲导致的闪烁。
- 包围盒只在布局变化、控件 `SetPos`、`SetRenderOffset` 或根尺寸变化时重算，不再每帧遍历整棵树；主窗口开关 hover 的实际绘制区域由整窗降到 `44x72`。
- Main Release 实测开关点位 `(556,109)/(554,154)/(550,205)` 以 100–800ms 间隔往返：100ms 间隔约 4.2% 单核，200–800ms 约 0–2.6% 单核，空闲 0%；12 逻辑核任务管理器总量 <0.5%。
  - 窗口失焦（`WM_KILLFOCUS`）时对正在按下的控件调用 `Control::CancelMouseDown()`（回到普通态并撤销按下外观）；`IsNeedButtonUpWhenKillFocus()` 的控件仍走补发 `ButtonUp` 的旧路径。

## 6. 关键类与接口

| 类 | 位置 | 关键接口 | 说明 |
| --- | --- | --- | --- |
| `ui::Window` | `Core/Window.h` | `Create`、`AttachDialog`、`FindControl(name)`、`FindSubControlByPoint/Name/Class`、`SendNotify`、`Paint`、`Invalidate`、`GetRenderContext`、`AddMessageFilter`、`SetFocus` | 窗口与控件树中枢 |
| `ui::WindowImplBase` | `Utils/WinImplBase.h` | 纯虚 `GetSkinFolder/GetSkinFile/GetWindowClassName`；可重写 `InitWindow`、`CreateControl`、`OnClose/OnSize/OnNcHitTest/...`、`HandleMessage` | 应用窗口基类；`OnFinalMessage` 中 `delete this` |
| `ui::WindowBuilder` | `Core/WindowBuilder.h` | `Create(STRINGorID, callback, Window*, Box*, Box*)`、`GetMarkup`、`GetLastErrorMessage` | XML → 控件树；`_Parse`/`CreateControlByClass` 为私有 |
| `ui::GlobalManager` | `Core/GlobalManager.h` | `Startup`、`Shutdown`、`SetRenderOptions`、`GetRenderOptions`、`GetRenderFactoryForWindow`、`GetFontSpec`、`CreateRenderContext/Pen/Brush/Matrix/Path`、`AddFont/GetFont`、`AddClass/AddTextColor`、`ReloadSkin`、`OpenResZip`、`CreateBox/FillBox` | 全局资源与渲染工厂 |
| `ui::Control` | `Core/Control.h` | `SetAttribute`、`SetPos/GetPos`、`SetMargin`、`SetFixedWidth/Height`、`SetVisible`、`SetEnabled`、`SetAlpha`、`EstimateSize`、`Paint`、`HandleMessageTemplate`、`Attach*` | 控件基类，继承 `PlaceHolder` |
| `ui::Box` | `Core/Box.h` | `Add/AddAt/Remove/RemoveAt/RemoveAll`、`GetItemAt/GetCount/GetItemIndex`、`SetPadding`、`SetChildMargin`、`GetLayout`、`FindSubControl`、`SetAutoDestroyChild` | 容器，默认拥有并销毁子控件 |
| `ui::ScrollableBox` | `Core/Box.h` | `SetScrollPos`、`GetScrollRange`、`LineUp/LineDown`、`PageUp/PageDown`、`SmoothScrollTo/By`、`GetVerticalScrollBar`、`EnsureVisible` | 可滚动容器 |
| `ui::ListBox` | `Control/List.h` | `GetCurSel`、`SelectItem`、`Add/AddAt/Remove/RemoveAt`、`GetItemAt/GetCount`、`Previous/Next`、`ActiveItem`、`AttachSelect`、`SetScrollSelect` | 列表；布局由构造参数决定 |
| `ui::ListContainerElement` | `Control/List.h` | `GetOwner/SetOwner`、`GetIndex/SetIndex`、`AttachDoubleClick`、`AttachReturn` | 列表项，继承 `OptionTemplate<Box>` |
| `ui::RichEdit` | `Control/RichEdit.h` | `SetText/GetText`、`SetTextId`、`SetReadOnly`、`SetLimitText`、`SetWordWrap`、`SetFont`、`SetTextColor`、`SetSel/GetSel`、`ReplaceSel`、`AppendText`、`SetCaretPos` | 基于 RichEdit 原生窗口；XML 支持 `caretpos="x,y"` |
| `ui::IRenderContext`/`IRenderFactory` | `Render/IRender.h` | `Resize`、`Clear`、`SupportsPartialClear`、`ReadPixels`、`DrawPixels`、`DrawImage`/`DrawImageRotated`、`DrawCachedContent`、`SetClip`、`PresentToWindow`；工厂 `CreatePen/Brush/Path/Matrix/RenderContext` | 后端无关绘制接口（无 HDC/HBITMAP） |

`MainWindow.h` 的 `Find<T>` 只是对 `FindControl(Name)` 包一层 `dynamic_cast`；`AddControl<T>` 用它取控件后登记进 `ControlMap Controls`（并校验类型），`GetControl<T>` 只查这张表，三者职责见 `docs/07-main.md` §7。事件挂接（`AttachClick` 等）见 §7。

## 7. 与 Main 的集成

Main 通过 `$(ProjectDir)..\UILib` 包含根使用 `#include "Duilib/UIlib.h"`，在 `Main.vcxproj` 中用 `ProjectReference` 引用 `DuiLib.vcxproj`，同时显式链接 `DuiLib.lib`（Debug 配 `base_d.lib`，Release 配 `Base.lib`）。

```cpp
// Main/src/App/MainThread.cpp
GlobalManager::OpenResZip(MAKEINTRESOURCE(IDR_THEME), L"THEME", "", g_hInstance);
ui::RenderOptions options;
options.enableLayeredWindows = kEnableLayeredWindows;          // 关闭后渲染路径不使用 GDI 呈现
GlobalManager::SetRenderOptions(options);
GlobalManager::Startup(L"", CreateControlCallback(), false);   // 默认 themes\default / lang\zh_CN
MutiLanSupport::GetInstance()->LoadStringTable(
    GlobalManager::GetZipData(L"lang/zh_CN.ini"));             // Main 自己载入扁平语言文件

MainWindow* pFrame = new MainWindow;
pFrame->Create(NULL, L"", WS_SYSMENU | WS_POPUP | WS_THICKFRAME | WS_MAXIMIZEBOX |
              WS_MINIMIZEBOX | WS_CAPTION, WS_EX_APPWINDOW | WS_EX_TOPMOST,
              false, UiRect(0, 0, 0, 0));                       // false：非分层窗口
pFrame->CenterWindow();
pFrame->ShowWindow();
```

Main 侧四个关键点：

1. **窗口类**：`MainWindow : public WindowImplBase`，实现 `GetWindowClassName()`（随机 4 字符串）、`GetSkinFolder()`（`L"MainWindow"`）、`GetSkinFile()`（`L"Main.xml"`）、`InitWindow()`、`GetClassStyle()`，并按需重写 `HandleMessage`/`OnNcActivate`。
2. **自定义控件工厂**：`MainWindow::CreateControl(pstrClass)` 直接 `return CreateCustomControl(pstrClass)`；`Main/src/Controls/CustomItemFactory.cpp` 把 `CustomCommonItem`、`CustomSwitch`、`CustomButton`、`CustomhKeyPanel`、`CustomCombo`、`CustomEdit`、`CustomTitleBar`、`CustomListItem`、`VideoPlayer` 映射为实例，未登记返回 `nullptr` 交给 Duilib。
3. **复合控件**：`template <class BoxT> class CustomBaseItem : public BoxT, public CustomItem`，自身就是 `Box`/`VBox`/`HBox`/`ListBox` 等容器，子控件、布局、销毁全部复用 `Box`；`CustomItem` 只保留 `GetItemType`、`SetEvent`、`GetFlag/SetFlag`、`GetControl` 等业务能力。
4. **控件绑定**：控件名一律走 `Main/src/Common/CustomDefines.h` 的宏（与 `Main.xml` 的 `name` 一一对应），代码里不写字面量。`InitWindow()` 的绑定期一次性取用走 `Find<T>()`；`InitElements()` 先用 `AddControl<T>()` 把运行期要改属性/取值的控件登记进 `ControlMap Controls`（顺带校验类型），之后一律 `GetControl<T>()` 查表；`MainWindow` 不再为单个控件保留成员。`PageManager` 只保存 `ListContainerElement` 指针并切换可见性，不拥有控件。动态进程/设备列表项由 `AddCustomItem<CustomCheckVBox>()` / `new CustomListItem` 在代码中创建。

静态界面全部在 `Main/resources/themes/default/MainWindow/Main.xml`，经预生成事件打进 `Style.zip`，再以 `IDR_THEME` 嵌入 EXE。资源链为 `themes/default/MainWindow/Main.xml` + `themes/default/global.xml` + `lang/zh_CN.ini`。`Startup` 默认的 `lang\zh_CN\gdstrings.ini` 在 ZIP 中不存在，实际多语言由上面手动 `LoadStringTable` 生效。

## 8. 构建与验证

推荐通过解决方案构建，保证 `$(SolutionDir)` 指向仓库根，输出才会落到根 `Lib\`：

```powershell
msbuild "机房工具箱2.0.sln" /t:DuiLib /p:Configuration=Debug   /p:Platform=x64   # Lib\x64_d\DuiLib.lib
msbuild "机房工具箱2.0.sln" /t:DuiLib /p:Configuration=Release /p:Platform=Win32 # Lib\Win32\DuiLib.lib
```

直接构建 `.vcxproj` 时需显式给 `SolutionDir`，否则 `$(SolutionDir)` 为空，输出会相对工程目录落到 `UILib\Duilib\Lib\`。Debug 手工链接依赖集可从 `Temp/colortest/build.cmd`、`Temp/carettest/build.cmd` 看到：`DuiLib.lib base_d.lib user32 gdi32 advapi32 shell32 gdiplus comctl32 shlwapi imm32 msimg32 winmm ole32 oleaut32 uuid d3d11 dxgi dwrite uiautomationcore dwmapi uxtheme version`。

| 验证程序 | 内容 | 运行方式 |
| --- | --- | --- |
| `Temp/render_test/smoke.cpp`、`window_smoke.cpp` | 两端像素级冒烟：颜色/图片/旋转/缓存合成/alpha/文字/Clone；真实窗口（D3D11、分层、GDI+）与 RichEdit 桥接、WIC 图片解码 | 见 `Temp/render_test/README.md` 的 cl 命令 |
| `Temp/render_test/image_compare.cpp` | WIC 与历史 GDI+ 解码逐帧对比（PNG/GIF） | 传入图片路径运行 |
| `Temp/colortest/` | 6/8 位颜色、名称/字面量、`SetBkColor/SetStateColor/SetBorderColor` 像素级校验 | `build.cmd`（Debug x86，依赖 `Lib\Win32_d`） |
| `Temp/carettest/` | RichEdit `caretpos` XML 属性 | `build.cmd`（Debug x64，依赖 `Lib\x64_d`） |
| `Temp/d3dprobe/` | D3D11/DirectWrite 字体与设备探针 | `dwriteprobe.exe`、`fonts.exe` |

排查绘制问题可设 `DUILIB_PAINT_TRACE=1`，`Window::Paint()` 会向工作目录的 `duilib_paint_trace.log` 追加 client/context 尺寸、脏矩形、根控件 rect、present 结果。D3D11 自检失败时是否回退 GDI+ 由 `RenderOptions::enableLayeredWindows` 决定；需要固定某一后端做对比时，用 `RenderBackendRegistry::SetFactoryOverride()` 传入具体工厂（仅测试/工具使用）。

## 9. 注意事项

### 9.1 使用约束

1. **UI 线程**：所有窗口、控件、`GlobalManager` 资源操作必须在 `Startup` 所在线程；`AssertUIThread()` 会在调试版断言，D3D11 设备/字形图集/图片缓存均无跨线程保护。
2. **CRT 必须匹配**：Debug 的 `DuiLib.lib` 是 `/MTd`，Release 已统一为 `/MT`，与 Main 的 `/MT`/`/MTd` 一致；如果沿用修正前的旧 `Lib`（`/MD`），仍会出现 `LNK2038`，重建前请清理 `Lib`/`Temp`。
3. **`class` 第一位**：XML 中 `class` 必须是元素第一个属性，它决定属性覆盖顺序，也是 `_Parse` 的断言条件。
4. **`ListBox` 不是纵向布局**：XML 中要纵向列表请写 `VListBox`（或 `HListBox`/`TileListBox`）；动态列表项用 `dataid` 而非重复的 `name`。
5. **XML 事件不是回调**：`<Event>`/`<BubbledEvent>` 只做 `applyattribute`；业务处理用 `AttachClick`/`AttachSelect`/`AttachTextChange`。XML `type` 不含 `click`。
6. **ZIP 路径必须相对**：`GetZipData`/`GetZipFilePath` 对绝对路径返回空，会导致 XML/图片/语言加载失败。
7. **DPI**：Main 使用 `Startup(..., false)`，没有启用 Duilib 的 DPI 缩放；跨 DPI 显示器需自行处理或重启。
8. **未编译文件**：`Control/NumberEdit.*` 未加入工程；`Automation/` 仅在 `ENABLE_UIAUTOMATION`（VS2022 默认）下编入导出接口。

### 9.2 文档/代码不一致

| 文档说法 | 代码事实 |
| --- | --- |
| `README.md` 描述 `base/bin/docs/duilib/examples/libs/third_party/ui_components` 的完整 NIM 仓库与 examples 构建步骤 | 本仓库只有 `UILib/Duilib` 源码树，没有 `examples`、`bin`、`libs`；该 README 是上游原文 |
| `docs/Utils/WindowImplBase.md` 列出 `GetResourceType`、`GetResourceID`、`OnNcLButtonDbClick`、`OnDpiChanged` | `Utils/WinImplBase.h` 没有这些虚函数；`Core/Window.cpp` 也没有 `WM_DPICHANGED` 分支 |
| `docs/SUMMARY.md`、`docs/Controls/CefControl.md` 把 `CefControl` 列为 Duilib 控件 | `DuiLib.vcxproj` 无 CEF 源文件；`CefControl` 在 `UILib/ui_components/cef_control/`，由 `ui_components.lib` 提供 |
| `docs/GLOBAL.md` 颜色值示例写 `0xFFFFFFFF` | `ColorUtil::ParseColor` 只接受 `#` 前缀的 6/8 位十六进制，`0x...` 解析失败按 0 处理 |
| `docs/GETTING-STARTED.md` 说默认语言是 `resources\lang\zh_CN` 并加载其中的语言表 | `GlobalManager` 固定查找 `lang\zh_CN\gdstrings.ini`；Main 实际用 `lang/zh_CN.ini` 手动加载 |
| `README.md` 称“整合 Google base 基础类库” | 工程只包含 Base 头文件，没有 Base 的 `ProjectReference`；nbase 符号由 Main 链接 `base_d.lib`/`Base.lib` |
| 旧版 `Render/README.md` 描述的 DIB 镜像/`GetDC` 契约 | 已改为后端无关接口：D3D11 纯纹理、DirectWrite 文字、交换链呈现；GDI+ 内部保留 DIB/HDC |
| `UILib/Duilib/Lib/` 像输出目录 | 工程 `OutDir` 是 `$(SolutionDir)Lib\...`；该目录只有旧的 `Win32`/`x64` 库，`x64_d` 为空 |

## 10. 参考文件

- `UILib/Duilib/DuiLib.vcxproj`、`DuiLib.vcxproj.filters`、`UIlib.h`：工程配置、源码清单、总头文件与 `UILIB_API`/UIA 开关。
- `UILib/Duilib/Core/README.md`、`Render/README.md`：滚动/触摸惯性、颜色/字体约定、分层窗口重绘；渲染抽象、后端选择、D3D11（纹理/MSAA/DirectWrite/交换链）与 GDI+（DIB/分层呈现）实现。`docs/SUMMARY.md`、`GETTING-STARTED.md`、`GLOBAL.md` 为上游文档（差异见 §9.2）。
- `UILib/Duilib/Core/Window.h/.cpp`、`Control.h`、`Box.h`、`WindowBuilder.cpp`、`GlobalManager.h/.cpp`：窗口/控件/容器/XML/资源核心实现。
- `UILib/Duilib/Utils/WinImplBase.h/.cpp`、`Control/List.h`、`RichEdit.h`、`Render/IRender.h`：窗口基类、列表/富文本/渲染接口。
- `Main/src/App/MainThread.cpp`、`MainWindow.h/.cpp`、`Main/src/Controls/CustomItemFactory.cpp`、`CustomItems.h`：Main 集成点。
- `Main/resources/themes/default/MainWindow/Main.xml`、`themes/default/global.xml`、`lang/zh_CN.ini`：实际皮肤/主题/语言资源。

# Duilib 渲染层说明

本目录包含 duilib 的后端无关渲染抽象与两套后端实现。默认使用 D3D11 后端：普通窗口走窗口交换链，分层（逐像素透明）窗口在 Windows 8+ 通过 DirectComposition 合成；只有 DirectComposition 不可用（如 Windows 7）或 D3D11 初始化失败时才回退 GDI+。通用 UI 代码只依赖抽象接口，不出现任何具体后端的类型或函数。

## 设计约束

1. **后端无关**：`IRender.h` 不出现 `HDC`、`HBITMAP`、`BitBlt`、`AlphaBlend` 等平台渲染类型。文字用 `FontSpec` 描述，图片用 `IImageSource`（32bpp BGRA 像素帧）描述，窗口呈现由 `PresentToWindow()` 负责。
2. **后端隔离**：`D3D11/` 目录内不出现任何 GDI/GDI+ 关键词或调用；`GDI+` 目录只在自身实现里使用平台 DC/DIB。
3. **职责单一**：每个后端实现自己的呈现、文字、图片与像素互操作；通用层不判断“当前是哪个后端”。
4. **可替换**：后端由 `Render/Backends/BuiltInBackends.cpp` 组装，通用层只通过 `RenderBackendRegistry` 取工厂。

## 目录职责

```
Render/
  IRender.h                    后端无关接口（IRenderContext/IRenderFactory/FontSpec/IImageSource）
  ImageSource.h/.cpp           内存图片源（MemoryImageSource）
  RenderBackend.h              渲染选项 + 后端注册表（能力协商）
  Backends/BuiltInBackends.cpp 后端组装与选择（唯一知道具体后端的通用入口）
  GDI+/
    Bitmap.*                   32bpp DIB（后端私有）
    Render.*                   RenderContext_GdiPlus：HDC 绘制、BitBlt/UpdateLayeredWindow 呈现
    Pen.* Brush.* Matrix.* Path.* Clip.* Factory.*
  D3D11/
    D3D11Device.*              进程级 D3D11 设备、着色器、管线状态
    D3D11Composition.h         DirectComposition 头（按 Win8 版本宏局部启用，Win7 仍可运行）
    D3D11Context.*             离屏纹理渲染目标、MSAA、窗口/合成交换链、像素上传/读回
    D3D11Text.*                DirectWrite 布局/字体回退/字形图集
    D3D11Geometry.*            曲线展开、描边三角化、路径边界/命中测试
    D3D11Shaders.h             HLSL 源码（运行时编译）
    D3D11Pen/Brush/Path/Matrix/Factory.*
  nanosvg*.h                   SVG 光栅化（与后端无关）
```

## 后端选择与分层窗口开关

`GlobalManager::SetRenderOptions()` 必须在 `Startup()` 之前调用：

```cpp
ui::RenderOptions options;
options.enableLayeredWindows = true; // false：禁止分层窗口，渲染路径不使用任何 GDI 呈现
GlobalManager::SetRenderOptions(options);
GlobalManager::Startup(...);
```

选择规则（`BuiltInBackends.cpp`）：

| 场景 | 结果 |
| --- | --- |
| 普通窗口 | D3D11（自检失败时：分层开关打开则回退 GDI+，关闭则启动失败） |
| 分层窗口 + `enableLayeredWindows=true` | 优先 D3D11 + DirectComposition（`LayeredWindowMode::Composition`，Win8+）；DComp 不可用时回退 GDI+（`AlphaComposition`） |
| 分层窗口 + `enableLayeredWindows=false` | 请求被拒绝，窗口按普通窗口创建，使用 D3D11 |

`Window::Create()` 按工厂报告的 `LayeredWindowMode` 选择窗口样式：`Composition` 加 `WS_EX_NOREDIRECTIONBITMAP`（由桌面合成器管理内容），`AlphaComposition` 加 `WS_EX_LAYERED`；通用窗口代码不判断具体后端。每个窗口持有自己的工厂与渲染上下文，控件缓存与控件内创建的画笔/路径也来自该窗口的工厂，因此同一进程内 D3D11 与 GDI+ 窗口可以并存。

## 后端无关接口要点

| 接口 | 职责 |
| --- | --- |
| `PresentToWindow(dirty, alpha)` | 后端自行完成呈现：D3D11 走交换链，GDI+ 走 `UpdateLayeredWindow`/`BitBlt` |
| `DrawCachedContent(dst, source, src, alpha)` | 缓存/alpha 控件的合成，由后端直接完成（D3D11 纹理四边形 / GDI+ `AlphaBlend`） |
| `ReadPixels(rc, dst, stride)` | 读回当前帧（top-down、预乘 BGRA），供像素互操作与测试 |
| `DrawPixels(dst, src, pixels, ...)` | 上传调用方像素（RichEdit、CEF/wke、视频等过渡桥接） |
| `DrawImage(..., IImageSource*, frame, ...)` | 后端自行缓存纹理/HBITMAP，通用层只持有像素帧 |
| `DrawImageRotated(...)` | 绕目标矩形中心旋转的图片绘制（加载动画、环形进度指示器） |
| `ClearAlpha/RestoreAlpha` | 逐像素 alpha 修补；D3D11 用 alpha-only 混合状态实现 |

## D3D11 后端

### 渲染目标与呈现

- 窗口上下文直接以交换链后缓冲为渲染目标；离屏 `B8G8R8A8_UNORM` 纹理只用于无窗口的缓存上下文。窗口路径为单采样（避免了“MSAA 容量纹理解析到尺寸精确的后缓冲”所需的拷贝或不匹配），缓存上下文仍按 8x→4x→2x→1x 尝试 MSAA。
- 目标是容量分配的（256px 粒度向上取整），`width/height` 是逻辑尺寸；`Resize()` 在容量内复用，缩到不足一半才回收。
- **非分层窗口（快速路径）**：使用 `CreateSwapChainForHwnd` 的窗口交换链，Win8+ 为 `FLIP_SEQUENTIAL`，Win7 为 `DISCARD`；`DUILIB_D3D11_LEGACY_SWAP=1` 可强制旧路径。每帧直接渲染到 `GetBuffer(0)` 的后缓冲，`Present` 前不再做任何纹理拷贝，也没有 CPU 回读。每帧重新 `GetBuffer(0)`（flip 模型会轮换后缓冲）。后端通过 `GetBackBufferAge()==2` 让 `Window::Paint` 补绘上一帧脏区，既避免“控件刚显隐 + 鼠标移动”露出上上帧内容，也不必整窗重绘；Win7 `DISCARD` 无法保证后缓冲内容，仍走 `RequiresFullRepaint()`。
- **显示亲和性（防截屏）窗口**：`SetWindowDisplayAffinity()` 切换会让 DWM 以“受保护内容”路径重新合成窗口，该路径不应用自定义非客户区（`WM_NCCALCSIZE` 内缩）的偏移：整窗画面会整体偏 `(-7,-1)`（客户区原点被当成窗口原点），直到窗口尺寸变化重新计算客户区。后端在 `EnsureSwapChain()` 里用 `GetWindowDisplayAffinity()`（运行时从 user32 取入口，目标版本宏为 WinXP）每帧比对亲和性：受保护时把交换链缓冲扩到**整窗**（客户区 + 边框），界面内容按非客户区厚度 `(left, top)` 平移绘制、边框区域留黑，正好抵消这层错位；亲和性或缓冲尺寸与建链时不一致就重建交换链。补偿只改绘制与缓冲，不发送窗口调整消息、不改 `WM_NCCALCSIZE`；带偏移的缓冲每帧整窗重绘（`RequiresFullRepaint()`），关闭防截屏后回到客户区缓冲与 flip 脏区补绘。该路径依赖 flip 交换链接受“缓冲大于客户区”（实测可用），`WS_EX_NOREDIRECTIONBITMAP` 的合成链不做补偿。
- **分层窗口（按像素 alpha）**：Win8+ 使用 `CreateSwapChainForComposition`（`PREMULTIPLIED` alpha、`FLIP_SEQUENTIAL`）+ `IDCompositionDevice/Target/Visual`，同样直接渲染到合成交换链后缓冲，不经过离屏内容纹理。窗口整体透明度由 `IDCompositionEffectGroup` 的 opacity 施加，不再用“全屏四边形重绘/拷贝”实现。合成交换链同样是轮换缓冲，同样按 `GetBackBufferAge()==2` 补绘上一帧脏区。
- DirectComposition 的入口 `dcomp.dll` 通过 `GetProcAddress` 动态加载；Win7 上不存在该 DLL，`LayeredWindowMode` 返回 `None`，分层窗口交给 GDI+ 后端。
- 两路径都不做 GPU→CPU 回读；`ReadPixels` 只在控件像素桥接/测试时按需分配 staging 纹理。
- 窗口路径始终单采样（直接后缓冲，无可解析的容量差）；交互式缩放只调整交换链尺寸并整窗重绘。

### 文字

- `D3D11TextEngine` 完全基于 DirectWrite：`IDWriteTextLayout` 负责换行、裁剪、字体回退与度量；`IDWriteTextRenderer` 收集字形位置；`IDWriteGlyphRunAnalysis` 生成覆盖率写入 `R8_UNORM` 图集。
- 不再使用 `HFONT`/`LOGFONT`/`GetTextExtentPoint`/`ExtTextOut` 等 GDI 文字接口。
- `FontSpec` 由 `GlobalManager::GetFontSpec()` 提供（family、像素字号、粗细、斜体/下划线/删除线）；字号在 DPI 适配后为设备像素。
- 字形位置按行基线定位，下划线/删除线使用字体的 `underlinePosition/strikethroughPosition`。
- 字体/图片资源删除时 `GlobalManager::GetResourceGeneration()` 递增，布局与字形缓存自动失效。

### 图片与像素互操作

- `IImageSource` 帧直接上传为纹理；按 `(image, frame, alpha)` 缓存，资源代际变化时清空。
- `DrawPixels` 使用按尺寸缓存的动态纹理，支持源矩形、缩放、可选强制不透明；供 RichEdit/CEF/wke/视频桥接。
- `ReadPixels` 通过按需创建的 staging 纹理读回；仅在测试或像素互操作时分配。
- 盒阴影、路径填充、MSAA 解析等仍使用原有 GPU 管线。

### Alpha 修补

`ClearAlpha` 用 `blendDisabled` 写入透明色并可指定 alpha；`RestoreAlpha` 用 `blendAlphaOnly` 混合状态同时只写目标 alpha，把内部区域强制为不透明，阴影 padding 角落保持不变。

## GDI+ 后端

- 内部维护 `GdiBitmap`（32bpp DIB）与 `HDC`；所有平台 DC/DIB 细节内聚在本目录。
- 呈现：分层窗口走 `UpdateLayeredWindowIndirect`（失败回退 `UpdateLayeredWindow`），普通窗口走 `BitBlt`。
- 文字使用 GDI+/`HFONT`；图片从 `IImageSource` 转成 HBITMAP 后 `AlphaBlend`/GDI+ 旋转绘制。
- `GDI+/Factory.cpp` 在工厂构造时初始化 GDI+，在进程退出时关闭；通用层不再启动 GDI+。
- `GdiBitmap` 不是共享类型，`Render/` 根目录不再有 GDI 位图实现。

## 通用层职责

- **Window::Paint**：取脏矩形 → `Resize` → `ClearAlpha`/`Clear` → 绘制控件树 → `RestoreAlpha` → `PresentToWindow`。不再直接调用 `UpdateLayeredWindow`/`BitBlt`。
- **Control::AlphaPaint / IsUseCache**：缓存上下文来自窗口工厂；合成统一走 `DrawCachedContent`。
- **图片解码**：`Core/Image.cpp` 使用 Windows Imaging Component（WIC）解码 PNG/JPEG/GIF 等，GIF 按 disposal/offset/transparency 规则合成为完整画布帧，结果仍是 `IImageSource`。通用层不再包含 GDI+ 解码代码。
- **过渡桥接（下一轮去除）**：无窗口 RichEdit 在自己的私有 DIB 上通过 `ITextServices::TxDraw` 绘制，再 `DrawPixels` 上传；CEF/wke/视频同样把自己离屏位图交给 `DrawPixels`。这些平台绘制只存在于控件实现里，D3D11 目录不感知。

## 验证

- `Temp/render_test/smoke.cpp`：两端自检、纯色、图片/旋转、`DrawPixels`、缓存合成、alpha 修补、文字、Clone、D3D11 窗口呈现、GDI+ 分层呈现。
- `Temp/render_test/window_smoke.cpp`：真实 `WindowImplBase` 控件树（含 RichEdit）在 D3D11 普通窗口、D3D11+DirectComposition 分层窗口、GDI+ 回退、关闭分层四种组合下的像素校验，包括 DWM 窗口内容像素、alpha=0 透明、alpha=128 预乘透明度、普通窗口未使用合成样式、粗体字形、RichEdit 缓存失效，以及 WIC 图片解码并上传。
- `Temp/render_test/window_smoke.cpp perf`：固定频率的按钮重绘/交互缩放单核 CPU 占比，用于回归“不得因拷贝或 GPU 回读导致 CPU 异常”。
- `Temp/render_test/image_compare.cpp`：WIC 与历史 GDI+ 解码逐帧像素对比（PNG/动图 GIF）。
- 关键词门禁：`D3D11/` 内不得出现 `HDC/HBITMAP/HFONT/BitBlt/...` 等 GDI 词；`Render/GDI+`、`Render/D3D11`、`Render/Backends` 之外不得出现 `D3D11/GdiPlus/RenderBackendType` 等后端符号。

## 构建依赖

- 链接：`d3d11.lib`、`dxgi.lib`、`dwrite.lib`（D3D11 源文件内 `#pragma comment`，CMake 显式链接）、`windowscodecs.lib`（WIC 解码）。
- 运行期：`d3dcompiler_47.dll`（缺失时 D3D11 自检失败）、`dwrite.dll`（Win7+）。GDI+ 后端在构造时初始化 GDI+。
- 预编译头仍为 `StdAfx.h`；D3D11 源文件在包含 PCH 后局部 `#undef min/max`。

## 已知限制与下一轮

- 分层窗口在 Win8+ 由 D3D11 + DirectComposition 呈现；Win7 或 DComp 创建失败时只有分层弹出窗口回退 GDI+，主窗口、按钮、普通控件与缩放路径仍是 D3D11 直接后缓冲。分层开关关闭时分层窗口不可用（按普通窗口创建）。
- 控件像素桥接仍保留（见上一条）；下一轮再去除。
- RichEdit、CEF/wke、视频仍以私有 DIB + `DrawPixels` 过渡；下一轮将其全部改为非 GDI 实现（DirectWrite 编辑器、离屏纹理等），届时可移除 `DrawPixels` 桥接。

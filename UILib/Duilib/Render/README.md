# Duilib 渲染后端说明

本目录包含 duilib 的渲染抽象及两套后端实现。默认使用 D3D11 后端；当 D3D11 无法正常初始化（无可用设备、缺少着色器编译器、渲染目标创建失败等）时，`GlobalManager` 会自动回退到 GDI+ 后端。

## 目录职责

```
Render/
  IRender.h / IRender.cpp     后端无关接口 + AutoClip
  Bitmap.h / Bitmap.cpp       后端无关的 32bpp DIB 存储（GdiBitmap）
  nanosvg.h / nanosvgrast.h   SVG 光栅化（与后端无关）
  GDI+/
    Render.*                   RenderContext_GdiPlus
    Bitmap 之上继续使用 Render/Bitmap.h 的 GdiBitmap
    Pen.* Brush.* Matrix.* Path.* Factory.* Clip.*
  D3D11/
    D3D11Device.*             进程级 D3D11 设备、着色器、管线状态、常量缓冲
    D3D11Context.*            RenderContext_D3D11（渲染目标 + DIB 镜像 + 互操作）
    D3D11Factory.*            RenderFactory_D3D11
    D3D11Pen.* / D3D11Brush.* / D3D11Path.* / D3D11Matrix.*
    D3D11Text.*               字体度量、断行、GDI 字形光栅化 + R8 字形图集
    D3D11Geometry.*           曲线展开、描边三角化、路径边界/命中测试
    D3D11Shaders.h            HLSL 源码（运行时由 d3dcompiler_47.dll 编译）
```

`Render/Bitmap.h` 与 `Render/IRender.*` 是两个后端共享的基础设施，因此留在 `Render` 根目录；`GDI+` 子目录只包含 GDI+ 专属实现。

## D3D11 后端结构

### 渲染目标与 HDC 契约

现有 `IRenderContext` 以 `HDC`/`HBITMAP` 作为输出契约，`Window::Paint` 通过 `GetDC()` + `UpdateLayeredWindow`/`BitBlt` 呈现，控件也会直接往 `GetDC()` 里做 GDI/GDI+ 绘制。因此 D3D11 后端不能直接使用 swap chain，而是：

1. 离屏 `B8G8R8A8_UNORM` 纹理作为渲染目标；每个目标按 8x→4x→2x→1x 依次尝试 MSAA，直到整套 surface 创建成功。
2. 维护一张 32bpp DIB 作为 `GetDC()`/`GetBits()`/`GetBitmap()` 的镜像；DIB 与 GPU surface 都按同一 256px 粒度分配，`GdiBitmap` 用“逻辑尺寸 + 物理行宽/高度”表示（`GetStride()` / `GetCapacityHeight()`），读回与上传按物理行宽拷贝，只有逻辑窗口区域参与呈现；`DetachBitmap()` 仍然返回逻辑尺寸的位图。
3. 所有 duilib 绘制走 D3D11；`GetDC()` 时把 MSAA 解析到单采样纹理，再读回 DIB。
4. `GetDC()` 之后外部 GDI/GDI+ 写入 DIB 时，下一次 D3D11 绘制前会把 DIB 上传回纹理，保证两套绘制互不丢失。
5. 镜像 DC 与 D3D11 裁剪栈保持同步：矩形/圆角裁剪同时应用到 HDC 区域和像素着色器，因此 RichEdit、CEF、wke、加载动画等直接往 `GetDC()` 里画的控件也会被父级/圆角裁剪正确约束。
6. `BitBlt`/`StretchBlt`/`AlphaBlend` 仍由 GDI 执行（接口本身以 HDC 为源/目标），执行前先同步 D3D11 内容到 DIB，执行后标记 DIB 需要回传。

所有颜色按预乘 alpha 处理，与 `UpdateLayeredWindow(ULW_ALPHA)` 和现有 GDI+ 后端的 DIB 约定一致。

### 窗口缩放与渲染目标生命周期

拖动窗口时每个像素都会触发一次 `WM_SIZE` → `Window::Paint` → `Resize()`。渲染目标因此不按窗口尺寸逐个像素重建：

- 渲染目标按 256px 粒度向上取整分配（`kSurfaceGranularity`），`width/height` 仍是逻辑尺寸，`surfaceWidth/surfaceHeight` 是分配尺寸。新尺寸仍能放进当前分配时不重建；只有超出分配尺寸才扩容，缩到不足目标容量的一半才回收重建。视口、scissor、清空范围、读回/上传都按逻辑尺寸裁剪，容量区域不会被呈现。
- MSAA 重新 seed 时从内容纹理复制的是逻辑区域，UV 必须是 `width / surfaceWidth`、`height / surfaceHeight`，不能写成 0..1。写成 0..1 会把容量区域一起采样并按 `逻辑尺寸/容量尺寸` 缩小；每次重新 seed 都缩小一次，连续几帧后整窗画面会缩到左上角。
- 释放 GPU 资源前先 `ClearState()` 解绑再 `Flush()`。立即上下文会持有已绑定视图的引用，D3D11 也会延迟销毁对象；不解绑直接 `Release()` 会让上一套 surface（含 8x MSAA、深度、staging）继续驻留显存。旧实现每次缩放都会重新分配一整套而不真正释放上一套（实测 64 位下每次缩放约保留 66 MB），连续拖动时显存占用线性上涨；Windows 7 的 WDDM 1.1 没有 Win8+ 的驻留预算管理，进程占用会直接挤压与 DWM 共享的显存，是 DWM 崩溃的诱因。
- MSAA 是逐目标回退的：整套 surface（内容/MSAA/深度/staging）创建失败就降低采样数重试，不会让上下文永久停留在无渲染目标的状态；后续 `Resize()`（即使尺寸没变）会重新尝试创建，因此显存不足的窗口在压力解除后能自行恢复。
- 整窗清空时不再先把整个 DIB 上传回纹理（局部清空仍会先同步，保证脏矩形外内容一致）；分层窗口每帧的这次全量上传是纯开销。
- DIB 镜像复用同一套容量策略：新尺寸仍能放进现有分配（且不超过容量的两倍）时只调用 `GdiBitmap::SetLogicalSize()`，不再 `CreateDIBSection` + 清零；`SyncToDib` / `UpdateSubresource` 全部按 `GetStride()` 计算行首地址，`DetachBitmap()` 会把逻辑区域复制成精确尺寸的位图后再交出。实测 1600x1000 的 `Resize` 从约 1.0ms 降到约 0.13ms。
- `Window::Paint` 在 `GetDC()` 返回 `NULL`（DIB/渲染目标分配失败）时跳过 `UpdateLayeredWindow`，因为该 API 要求 `hdcSrc` 为 `NULL` 时 `psize` 也必须为 `NULL`，传非法参数组合在旧系统上有风险。
- 分层窗口在尺寸变化时不会从系统拿到更新区域（`SetWindowPos` 只发 `WM_SIZE`，实测 `GetUpdateRect` 为空、没有 `WM_PAINT`），因此 `Window` 在 `WM_SIZE` / `WM_EXITSIZEMOVE` 时主动 `Invalidate` 整个客户区，保证每次尺寸变化都会重新呈现；`Invalidate` 对分层窗口只保留一个待处理的 `WM_PAINT`，拖动风暴不会堆积重复消息。

### 交互式缩放降级

拖动窗口边框时（`WM_ENTERSIZEMOVE` → `WM_EXITSIZEMOVE`）：

- `WM_SIZE` 只记录“待重排”，由 16ms 定时器合并成一次 `Arrange` + 整窗重绘（约 60Hz，始终使用最新尺寸），避免每个鼠标移动都跑完整条管线；`WM_EXITSIZEMOVE` 会取消定时器并按最终尺寸补一次完整重绘。
- `IRenderContext::SetInteractiveResize(true/false)` 通知后端降级：D3D11 后端在拖动期间按 1x（关闭 MSAA）重建渲染目标，结束后按 8x/4x/2x 重新尝试恢复。两个方向都会让 `Resize()` 报告一次尺寸变化，因此 `Window::Paint` 会整窗重绘，不会留下半张旧画面；`RenderContext_GdiPlus` 使用基类的空实现。
- 关闭 MSAA 只影响拖动过程；松手后的第一帧就恢复逐像素抗锯齿。

### 空指针与断言约定

两者的正常运行状态里都存在“还没有表面”的阶段（新建上下文、`Startup` 自检、分配失败、`DetachBitmap` 之后），
因此后端对这些状态一律返回失败/空值，不断言：

| 接口 | 没有表面时的行为 |
| --- | --- |
| `GdiBitmap::GetBitmap()` / `GetBits()` | 返回 `NULL` |
| `GdiBitmap::Clear` / `ClearAlpha` / `RestoreAlpha` | 直接返回（空操作） |
| `GdiBitmap::Init` 失败（分配失败、尺寸非法、`bmBits` 为空） | 返回 `false`，不触发断言 |
| `RenderContext_*::GetDC()` / `GetBitmap()` / `GetBits()` | 返回 `NULL`；`ClearAlpha`/`RestoreAlpha`/`Clear` 退化为空操作 |
| `RenderContext_*::BitBlt` / `StretchBlt` / `AlphaBlend` | `hdcSrc` 或目标 DC 为空时返回失败 |
| `RenderContext_GdiPlus` 构造时 `CreateCompatibleDC` 失败 | 上下文不可用，所有绘制入口直接返回 |
| `DetachBitmap()` | 幂等，重复调用返回 `NULL` |

内存/尺寸边界：

- D3D11 渲染目标超过 2D 纹理上限（16384）时，`Resize()` 把尺寸钳制到上限后继续渲染，而不是让每次分配失败；
  顶点缓冲按 128 MB 上限校验，字形图集按 `kAtlasSize` 校验（放不下的字形直接丢弃），DirectWrite 返回的边界
  超过 4096 或为负时按失败处理，`UpdateSubresource` 的 box 始终落在图集内。
- 图像纹理按 `HBITMAP` 尺寸做 64M 像素上限校验，避免 `width*height*4` 溢出或超大分配；读回时若驱动报告的
  `RowPitch` 小于一行，跳过该次拷贝而不是越界读。

断言只用于“不可能发生的编程错误”（例如给 `AutoClip` 传入空上下文这类旧代码已不再是错误），运行时失败
（OOM、驱动拒绝、字体缺失、尺寸越界）一律走返回值。Debug 构建的断言因此不应再被正常业务流程触发。


### 局部刷新

- `Window::Paint` 从 `GetUpdateRect` 取得本次脏矩形，只清空/重绘该区域；首次布局、窗口尺寸变化或后端不支持局部清理时才扩成整窗。
- `IRenderContext::Clear(const UiRect&)` 支持按矩形清空：GDI+ 直接清 DIB 的对应行；D3D11 用 `ID3D11DeviceContext1::ClearView` 只清脏矩形（同时清 MSAA 目标），并保留矩形外的纹理内容。
- 分层窗口使用 `UpdateLayeredWindowIndirect` 的 `prcDirty` 只提交脏矩形；非分层窗口仍用脏矩形的 `BitBlt`。若驱动/旧系统不支持脏矩形提交，则回退整窗提交，保证内容正确。
- 局部刷新要求 `ID3D11DeviceContext1`；老系统上 `SupportsPartialClear()` 返回 false，`Window::Paint` 自动退回整窗刷新。

### 裁剪

- 矩形裁剪和圆角裁剪使用逐像素 SDF 覆盖率（`ClipCoverage`）在像素着色器中求交，最多 8 层；`SetClip`/`SetRoundClip` 与 `ClearClip` 按 GDI 的保存/恢复栈语义成对工作。裁剪形状在设置时即换算到设备坐标（与 GDI 区域一致），之后修改窗口原点不会移动裁剪；超出 8 层的部分仍会参与包围盒与 HDC 区域裁剪，但不再参与逐像素圆角裁剪。
- 硬件 scissor 只负责包围盒级别的粗裁剪。
- 路径填充使用模板缓冲：偶奇填充用 `INVERT`，非零环绕填充用 `INCR`/`DECR`，再用 `NOT_EQUAL 0` 覆盖；MSAA 提供路径边缘抗锯齿。

### 几何

- 贝塞尔/圆弧/椭圆在加入路径时展开为折线（误差 0.2px）。
- 描边生成三角形汤，再用模板并集填充，避免半透明描边在自交/连接处重复混色。
- 支持 GDI+ 语义的线帽（Flat/Square/Round/Triangle）、连接（Miter/Bevel/Round/MiterClipped）和虚线样式。

### 文字

- 字形优先用 DirectWrite `IDWriteGlyphRunAnalysis`（`DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC`）光栅化：ClearType 3x1 覆盖率取三通道平均后写入 `R8_UNORM` 图集，得到类似 UWP/DirectWrite 的平滑灰度边缘，且不会在透明背景上出现彩色亚像素镶边。
- DirectWrite 的 `fontEmSize` 直接使用 GDI 负 `lfHeight`（字符/em 高度）；字符位置仍按 GDI advance 计算，并在相邻字符之间加入 1px 的固定字间距（`kLetterSpacing`），避免 DirectWrite 字形比 GDI advance 略宽时字间过紧。`MeasureText`、换行、省略号和居中都包含这 1px，保持布局与绘制一致。
- 如果 DirectWrite 不可用、字体面创建失败或字形缺失（例如某字体没有中文），回退到 GDI `ExtTextOutW` 光栅化，保留 GDI 字体链接/中文回退能力；没有使用 `GetGlyphOutline`，因为部分 TrueType Collection（例如本机的 Microsoft YaHei 变体）在它下面缩放异常。
- 字体度量、断行、省略号、单行/多行布局仍由 GDI 字体度量驱动；DirectWrite 只负责字形覆盖率质量。
- `MeasureText` 使用 GDI 字体度量并包含 1px 字间距，因此宽度会比未加字间距的 GDI+ `MeasureString` 大约 1px/字符；D3D11 后端内部 `DrawText`/`MeasureText` 使用同一套布局，二者自洽。
- 绘制必须在 `GlobalManager::Startup` 所在 UI 线程进行（与 duilib 原有约束一致）；设备、立即上下文、字形图集和图片缓存均不做跨线程共享保护。
- 字体/图片资源表发生删除时，`GlobalManager::GetResourceGeneration()` 递增，D3D11 字体图集和图片纹理缓存会自动失效。
- 字体 id 不存在时 `GlobalManager::GetFont()` 返回 `NULL`（内部查表不会越界读取），`DrawText`/`MeasureText` 回退到 `DEFAULT_GUI_FONT`，因此主题里的字体 id 写错只会退化为默认字体，不会崩溃。
- `DrawText` 的 `bFillPath` 对纯色文字与普通字形 alpha 合成结果一致，因此复用同一字形图集路径，不额外构造字形轮廓。

### 图片与阴影

- HBITMAP 统一通过 `GetDIBits`（负高度）归一化为自上而下的 32bpp BGRA 再上传，兼容 GDI+ 输出的自下而上 DIB 与 SVG/GdiBitmap 的自上而下 DIB；按 HBITMAP + alpha 标记缓存，使用 LRU 上限；`bAlphaChannel=false` 时强制 alpha=255。
- 九宫格/平铺绘制由 `DrawImage` 拆分为多个四边形。
- 盒阴影在离屏纹理中绘制圆角矩形环（SDF 抗锯齿），再做可分离高斯模糊，最后合成到主目标；`bExclude` 控制是否挖空中心。

## 后端选择

```cpp
// 必须在 GlobalManager::Startup 之前调用
GlobalManager::SetRenderBackend(ui::RenderBackendType::D3D11);   // 默认，失败回退 GDI+
// ui::RenderBackendType::Auto    // 与 D3D11 相同：先尝试 D3D11
// ui::RenderBackendType::GdiPlus // 强制旧后端

GlobalManager::Startup(...);
ui::RenderBackendType active = GlobalManager::GetRenderBackend();
```

`Startup` 内会做一次最小自检：创建 8x8 D3D11 上下文、清屏、画纯色、读回像素。任一步失败都会 `D3D11Device::Shutdown()` 并使用 `RenderFactory_GdiPlus`，因此不会出现“默认 D3D11 但整窗黑屏”的情况。运行期设备丢失不在自检范围内；离屏渲染没有 swap chain，正常桌面场景不会触发设备丢失，但驱动重置后需要重建窗口/进程级设备。

`StretchBlt` 仍然调用 GDI，因此和旧 GDI+ 后端一样只保证 RGB 通道复制、alpha 通道行为由 GDI 决定；需要保留 alpha 的场景请使用 `AlphaBlend`。

## 构建依赖

- 链接：`d3d11.lib`、`dxgi.lib`、`dwrite.lib`（D3D11/文字源文件内通过 `#pragma comment(lib, ...)` 声明，CMake 中也显式链接）。
- 运行期：`d3dcompiler_47.dll`（Windows 10 自带；缺失时后端初始化失败并回退 GDI+）、`dwrite.dll`（Windows 7+ 系统组件；DWrite 初始化或字体面创建失败时文字自动回退 GDI 光栅化）。
- 预编译头仍由 `StdAfx.h` 提供；D3D11 源文件在包含 PCH 后局部 `#undef min/max`，以使用 `std::min/std::max`。

## 验证

`Temp/render_test/render_test.cpp` 是独立渲染回归程序，覆盖：

- 纯色/半透明/淡入、矩形裁剪、圆角裁剪、多层裁剪、Save/Restore、窗口原点、按矩形局部清空；
- 直线、矩形/圆角矩形描边、椭圆填充/描边、贝塞尔、曲线、饼图、矩阵变换；
- 路径填充/描边、偶奇洞、非零环绕、命中测试；
- 线帽、虚线；
- 文本（中文/英文/换行/省略号/代理对 emoji）、`MeasureText` 与 GDI+ 宽度对比；
- 图片、九宫格、平铺、盒阴影；
- GDI 互操作、BitBlt/StretchBlt/AlphaBlend、ClearAlpha/RestoreAlpha、Clone、DetachBitmap；
- 窗口缩放路径：连续尺寸变化的容量复用/扩容/回收、容量大于窗口时的局部清空与读回、GDI 写入后的上传、文本与裁剪、8x/4x/1x 各级 MSAA、分配失败后的恢复、交互式缩放降级（8x→1x→8x 且像素正确），以及反复缩放时显存/进程内存不累积；
- GDI+ 后端回归。

运行后会把各场景 PNG 输出到 `Temp/render_test/out`，便于人工比对。`Temp/render_test/startup_test.cpp` 验证 `GlobalManager` 默认选中 D3D11 以及强制 GDI+ 的选择路径；`Temp/render_test/window_test.cpp` 创建一个真实 `WindowImplBase` 窗口并截图，验证 `Window::Paint` → `GetDC()` → `UpdateLayeredWindow` 的完整呈现链路。

窗口缩放专项探针在 `Temp/d3d11_resize_probe/`：复现分层窗口每帧的 `ClearAlpha`/`Clear`/绘制/`RestoreAlpha`/`GetDC` 流程，统计连续缩放（4px 步长）的耗时、反复重建时的进程/显存占用，并覆盖容量复用、局部清空、GDI 上传、MSAA 各级回退和分配失败恢复。构建与运行方式见该目录的 `README.md`。

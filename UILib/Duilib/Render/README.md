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

1. 离屏 `B8G8R8A8_UNORM` 纹理作为渲染目标；优先使用 8x/4x/2x MSAA，失败时回退 1x。
2. 维护一张同尺寸的 32bpp DIB 作为 `GetDC()`/`GetBits()`/`GetBitmap()` 的镜像。
3. 所有 duilib 绘制走 D3D11；`GetDC()` 时把 MSAA 解析到单采样纹理，再读回 DIB。
4. `GetDC()` 之后外部 GDI/GDI+ 写入 DIB 时，下一次 D3D11 绘制前会把 DIB 上传回纹理，保证两套绘制互不丢失。
5. 镜像 DC 与 D3D11 裁剪栈保持同步：矩形/圆角裁剪同时应用到 HDC 区域和像素着色器，因此 RichEdit、CEF、wke、加载动画等直接往 `GetDC()` 里画的控件也会被父级/圆角裁剪正确约束。
6. `BitBlt`/`StretchBlt`/`AlphaBlend` 仍由 GDI 执行（接口本身以 HDC 为源/目标），执行前先同步 D3D11 内容到 DIB，执行后标记 DIB 需要回传。

所有颜色按预乘 alpha 处理，与 `UpdateLayeredWindow(ULW_ALPHA)` 和现有 GDI+ 后端的 DIB 约定一致。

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
- GDI+ 后端回归。

运行后会把各场景 PNG 输出到 `Temp/render_test/out`，便于人工比对。`Temp/render_test/startup_test.cpp` 验证 `GlobalManager` 默认选中 D3D11 以及强制 GDI+ 的选择路径；`Temp/render_test/window_test.cpp` 创建一个真实 `WindowImplBase` 窗口并截图，验证 `Window::Paint` → `GetDC()` → `UpdateLayeredWindow` 的完整呈现链路。

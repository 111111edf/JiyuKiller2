# cef_wrapper（CEF 封装层）

本目录是 CEF 发行包中“封装层 + 运行时”的落地点，仓库不再单独维护 `cef/`、`cef_x64/` 运行时目录。

```
include/        公开 C++ / C 头文件，客户端只能包含这里的头
libcef_dll/     C++ ↔ C 转换层源码（CEF translator 生成）+ 上游 CMakeLists.txt
bin/
  debug|release/
    win32|x64/  libcef.dll / libcef.lib / chrome_elf.dll / d3dcompiler_47.dll / *.bin ...
Resources/      resources.pak / chrome_*_percent.pak / icudtl.dat / locales/
deploy_runtime.ps1            把运行时文件复制到宿主程序目录
libcef_dll_wrapper.vcxproj    本仓库自己的 wrapper 构建工程（不使用 CMake）
```

## 版本

| 项 | 值 | 依据 |
| --- | --- | --- |
| 封装层源码 | CEF 109.1.18+gf1c41e4+chromium-109.0.5414.120 | `include/cef_version.h` |
| 运行时 `libcef.dll` | 109.1.18+gf1c41e4+chromium-109.0.5414.120 | `bin\<config>\<platform>` 文件版本 |
| 资源 | 与 109 运行时配套的 `Resources/` | CEF 官方发行包 |

封装层、`libcef.dll`、`Resources` 必须来自同一个 CEF 版本：`CefInitialize` 会比对
`cef_api_hash(0)` 与 `CEF_API_HASH_PLATFORM`，不一致时直接 `NOTREACHED()`。

## 构建

由 `libcef_dll_wrapper.vcxproj` 直接编译 `libcef_dll/` 下的全部源文件（当前 186 个 `.cc`，
与磁盘一致），产物为 `$(SolutionDir)Lib\<Platform>\libcef_dll_wrapper.lib` /
`Lib\<Platform>_d\libcef_dll_wrapper_d.lib`。

**wrapper 工程必须以 wrapper-side 方式编译**，即四个配置的 `ClCompile` 预处理定义中都要有
`WRAPPING_CEF_SHARED`。

- 上游对应项：`libcef_dll/CMakeLists.txt` 末尾的
  `target_compile_definitions(libcef_dll_wrapper PRIVATE -DWRAPPING_CEF_SHARED)`。
  该宏只对 wrapper 目标生效，不传递给依赖它的客户端目标。
- 缺少该宏会触发两类 `#error`：
  - `libcef_dll/cpptoc/*.h`、`libcef_dll/ctocpp/*.h`：
    `#error This file can be included wrapper-side only`
  - `include/test/*.h`、`include/capi/test/*.h`：
    `#error This file can be included for unit tests only`。
    这两类头由 wrapper 源码本身引用（`libcef_dll/wrapper/libcef_dll_wrapper.cc` 引入
    `cef_test_helpers*`），其保护条件是
    `BUILDING_CEF_SHARED || WRAPPING_CEF_SHARED || UNIT_TEST`，所以定义
    `WRAPPING_CEF_SHARED` 后同样满足。
- `USING_CEF_SHARED` 与 `WRAPPING_CEF_SHARED` 并存：前者让
  `include/internal/cef_export.h` 把 `CEF_EXPORT` 展开为 `__declspec(dllimport)`，
  对应链接共享版 libcef。

客户端工程（`UILib/Duilib`、`UILib/ui_components` 等）只包含 `include/` 下的公开头文件，
不定义 `WRAPPING_CEF_SHARED`，也不得包含 `libcef_dll/` 下的内部头文件。

## 链接契约

`ui_components` 是静态库，不链接任何 CEF 库（MSBuild `Lib` 任务不会把导入库合并进静态库）。
**最终的可执行目标（如 `Main`）在启用 CEF 时需要自行链接：**

```
$(SolutionDir)Lib\<Platform>\libcef_dll_wrapper.lib    wrapper（C++ API 实现）
cef_wrapper\bin\<debug|release>\<win32|x64>\libcef.lib  导入库（libcef.dll 导出）
```

## 运行时部署

CEF 要求 `libcef.dll`、`chrome_elf.dll`、`*.pak`、`icudtl.dat`、`locales/` 等与宿主程序位于同一
目录（`CefSettings.resources_dir_path` / `locales_dir_path` 为空时的默认行为）。用脚本部署：

```powershell
powershell -File UILib\third_party\cef_wrapper\deploy_runtime.ps1 -TargetDir Run\Release_x64 -Configuration Release -Platform x64
```

脚本从 `bin\<config>\<platform>` 取 DLL/bin/pak，从 `Resources` 取 `resources.pak`、`icudtl.dat`
和 `locales`。

内核文件随仓库分发：`.gitignore` 已放行 `bin/` 与 `Resources/`（二者会命中 VS 模板的
`bin/`、`debug/`、`release/`、`x64/`、`win32/` 忽略规则，已逐级取反）；`cef_sandbox.lib`
只在链接 CEF 沙箱时需要，本工程使用 `no_sandbox`，因此仍被忽略以减小仓库体积。

宿主程序还需要在入口最早期调用 `CefExecuteProcess`（子进程模式），之后再调用
`CefManager::Initialize`：

- `CefManager::CheckCefRuntime()` 检查 `libcef.dll` 是否在程序目录；
- `GetCefSetting()` 里 `no_sandbox = true`、`multi_threaded_message_loop = true`、
  `windowless_rendering_enabled` 跟随 `CefManager::Initialize` 的参数；
- 离屏渲染控件使用软件位图（`OnPaint`），因此命令行固定 `disable-gpu`。

`Main` 目前未启用 CEF（`ui_components.h` 中的 CEF 头文件包含仍处于关闭状态），
启用时按上面的链接契约与部署步骤接入即可。

## 已验证

- `libcef_dll_wrapper`、`ui_components`、`base`、`DuiLib`、`Main` 在
  Debug/Release × Win32/x64 四个配置下均可构建；
- 使用 `bin\release\x64` 的运行时做了冒烟测试（临时程序，输出目录用 `deploy_runtime.ps1` 部署）：
  头文件与 `libcef.dll` 的 API hash 一致（`c3f39d68…`），`CefInitialize`/`CefShutdown` 正常，
  离屏渲染浏览器成功加载页面并收到 800×600 的 `OnPaint` 位图。

> 注：CEF 的 browser/renderer 进程通过命名管道通信，在受限沙箱中运行会因无法创建命名管道而
> 以 `platform_channel.cc Check failed (0x5)` 失败，这是运行环境限制，不是内核问题。

## CEF 3.2623 → 109 迁移要点

移植 `ui_components/cef_control` 时处理的接口变化（便于以后再次升级时对照）：

| 旧接口 | CEF 109 处理方式 |
| --- | --- |
| `OVERRIDE` 宏 | 头文件不再提供，统一改为 `override` 关键字 |
| `CefBrowser::SendProcessMessage` | 改为 `CefFrame::SendProcessMessage` |
| `CefClient` / `CefRenderProcessHandler::OnProcessMessageReceived` | 新增 `frame` 参数 |
| `CefV8Value::ExecuteFunction(NULL, args)` | 第一个参数改为 `CefRefPtr<CefV8Value>`，传 `nullptr` |
| `OnRenderProcessThreadCreated`、`OnRenderThreadCreated`、`OnBeforeNavigation` | 已移除，删除对应重写 |
| `OnRegisterCustomSchemes` | 参数改为 `CefRawPtr<CefSchemeRegistrar>`；本工程无自定义 scheme，未使用 |
| `CefCookieManager::SetSupportedSchemes` | 已移除，改由 `CefSettings.cookieable_schemes_list`（默认 http/https） |
| `CefSettings.single_process` | 已移除 |
| PPAPI/Flash 相关命令行、`disable-surfaces`、`enable-begin-frame-scheduling` | 新内核不再识别，已删除 |
| `CefRequestHandler::OnBeforeResourceLoad` / `OnProtocolExecution` | 移到 `CefResourceRequestHandler`，由 `GetResourceRequestHandler` 按请求返回 |
| `CefRequestCallback`、`CefRequestHandler::ReturnValue` | 改为 `CefCallback`、`CefResourceRequestHandler::ReturnValue` |
| `CefRequestHandler::OnQuotaRequest` | 已移除 |
| `CefDialogHandler::OnFileDialog` | 去掉 `selected_accept_filter` |
| `CefLifeSpanHandler::OnBeforePopup` | 增加 `extra_info` 参数 |
| `CefRequestHandler::OnBeforeBrowse` | 增加 `user_gesture` 参数 |
| `CefLoadHandler::OnLoadStart` | 增加 `transition_type` 参数 |
| `CefRenderHandler::GetViewRect` | 返回 `void` |
| `CefRenderHandler::OnCursorChange` | 移到 `CefDisplayHandler`，返回 `bool`，类型为 `cef_cursor_type_t` |
| `CefDisplayHandler::OnConsoleMessage` | 增加 `cef_log_severity_t level` |
| `CefJSDialogHandler::OnJSDialog` | 去掉 `accept_lang` 参数 |
| `CefBrowserHost::SendFocusEvent` | 改为 `SetFocus(bool)` |
| `CefWindowInfo::SetAsWindowless(parent, transparent)` | 改为 `SetAsWindowless(parent)`；`width/height` 改为 `bounds` |
| `CefBrowserHost::CreateBrowser(...)` | 增加 `extra_info` 参数（6 个参数） |
| `CefFrame::LoadString` / `LoadStringW` | 已移除，改为 base64 的 `data:` URL 加载 |
| `base::Bind` | 改为 `base::BindOnce` / `base::BindRepeating` |
| `REQUIRE_UI_THREAD`、`base::CefLock`、`include/cef_runnable.h` | 改为 `CEF_REQUIRE_UI_THREAD`、`base::Lock`，删除 runnable 头 |
| `CefGeolocationHandler` | 已移除（Geolocation API 下线） |

## 升级内核时的检查清单

1. 用新发行包的 `include/` 与 `libcef_dll/` 整体替换，不要逐文件手改。
2. 按 `libcef_dll/CMakeLists.txt` 中的 `SRCS` 列表同步 `libcef_dll_wrapper.vcxproj`
   的 `ClCompile` 清单，保证“磁盘上的源文件 = 工程里的源文件”。
3. 对照该 CMakeLists 的 `target_compile_definitions`，把新增的编译定义补进四个配置。
4. 用同版本发布包整体替换 `bin/` 与 `Resources/`，保持 `libcef.dll` 与 `Resources` 配套。
5. 按“迁移要点”表逐项检查 `ui_components/cef_control` 中受影响的接口。
6. 重新编译四个配置，再全量构建解决方案，并用 `deploy_runtime.ps1` 部署后做冒烟验证
   （API hash 一致 + 离屏渲染 `OnPaint` 有输出）。

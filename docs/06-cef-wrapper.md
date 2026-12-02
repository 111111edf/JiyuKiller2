# 06 · CEF 封装层（libcef_dll_wrapper）

> 本文说明 `UILib/third_party/cef_wrapper` 的职责、构建属性、编译/链接契约、运行时部署，以及它与 `ui_components` / `Main` 的当前关系。
>
> 配套文档：[解决方案总览](00-overview.md)；上游说明 [cef_wrapper/README.md](../UILib/third_party/cef_wrapper/README.md)；控件侧 [cef_control/README.md](../UILib/ui_components/cef_control/README.md)。

## 1. 定位与职责

CEF 的 C++ API **不在** `libcef.dll` 里——内核只导出 `cef_*` 形式的 C 函数。`libcef_dll_wrapper` 就是夹在两者之间的那一层：它把上游 translator 生成的 `cpptoc`（C++ 回调 → C 结构）与 `ctocpp`（C 结构 → C++ 对象）代码编成静态库，对外提供 `CefInitialize` / `CefBrowserHost` 这类 C++ 接口。

`cef_wrapper` 目录同时是"源码 + 内核运行时"的落地点，取代了早期仓库里只有 DLL 的 `cef/`、`cef_x64/` 两个目录：

| 职责 | 载体 |
| --- | --- |
| 公开 API（客户端只允许包含这些头） | `include/`（288 个头文件） |
| C++↔C 转换实现 | `libcef_dll/`（入工程 186 个 `.cc`） |
| 内核运行时（DLL / 资源） | `bin/<debug\|release>/<win32\|x64>/`、`Resources/` |
| 构建与部署 | `libcef_dll_wrapper.vcxproj`、`deploy_runtime.ps1` |

**使用 CEF 的进程必须同时链接 wrapper 与 `libcef.lib`**：前者提供 C++ 符号，后者提供 `cef_*` 导入符号。只链其中一个，链接阶段就会缺符号。

## 2. 版本与组成

| 项 | 值 | 依据 |
| --- | --- | --- |
| CEF 版本 | `109.1.18+gf1c41e4+chromium-109.0.5414.120` | `include/cef_version.h:38` |
| 提交号 / Chromium | `2719` / `109.0.5414.120`，哈希 `f1c41e4b1392ef8816171c4d51a2fca308db5501` | 同文件 |
| 运行时 `libcef.dll` | 文件版本同为 `109.1.18+gf1c41e4+…`（Debug/Release × Win32/x64 四份一致）；Debug 内核 199.8 MB（Win32）/ 232.6 MB（x64），Release 167.5 / 194.9 MB | `bin/` 文件版本与大小 |
| API hash | 平台 `c3f39d68cb97e87872a59a42c9255460ef4d7170`（`OS_WIN`）/ 通用 `80dc2ef26a1ac3a35c798a01adc88240759ac85a` | `include/cef_api_hash.h:47`、`:45` |

封装层、`libcef.dll`、`Resources/` 必须来自同一版本：`CefExecuteProcess` 与 `CefInitialize` 在进入时都会 `strcmp(cef_api_hash(0), CEF_API_HASH_PLATFORM)`，不一致直接 `NOTREACHED()`（见 `libcef_dll/wrapper/libcef_dll_wrapper.cc:66`、`:90`）。

## 3. 在系统中的位置

| 工程 | 类型 | 与 cef_wrapper 的关系 |
| --- | --- | --- |
| `libcef_dll_wrapper` | 静态库 | 本目录；提供 C++ API 实现，自身不链接 `libcef.lib`（静态库不解析导入） |
| `ui_components` | 静态库 | 四配置都定义 `SUPPORT_CEF`，附加包含目录 `..\third_party\cef_wrapper\`，源码按 `#include "include/cef_app.h"` 引用公开头；**自身不链接任何 CEF 库**（MSBuild 的 `Lib` 任务不会把导入库并入 `.lib`） |
| `Main` | exe / dll | `<ProjectReference>` 无条件引用 wrapper 工程；链接契约由它在 Release 侧承担（详见 §8） |

`cef_control` 的对外入口是 `CefManager`：`Initialize()` 内部完成 `CefExecuteProcess` → `CefInitialize`，`UnInitialize()` 调 `CefShutdown`，`CheckCefRuntime()` / `CheckCefIpcSupport()` 用于初始化前的自检（`manager/cef_manager.cpp:157`）。

## 4. 构建属性

工程文件 `libcef_dll_wrapper.vcxproj`，GUID `{A9D6DC71-C0DC-4549-AEA0-3B15B44E86A9}`，MSBuild `ToolsVersion=12.0` 风格，`PlatformToolset=v143`，`WindowsTargetPlatformVersion=10.0.22621.0`，`ConfigurationType=StaticLibrary`，`CharacterSet=Unicode`，`UseOfMfc=false`。

| 配置 | OutDir | 产物 | IntDir |
| --- | --- | --- | --- |
| Debug \| Win32 / x64 | `$(SolutionDir)Lib\$(Platform)_d` | `libcef_dll_wrapper_d.lib`（+ `.pdb`） | `$(SolutionDir)Temp\$(ProjectName)\Debug_$(Platform)\` |
| Release \| Win32 / x64 | `$(SolutionDir)Lib\$(Platform)` | `libcef_dll_wrapper.lib`（+ `.pdb`） | `$(SolutionDir)Temp\$(ProjectName)\Release_$(Platform)\` |

四个配置的 `ClCompile` 预处理定义完全同构：

```
__STDC_CONSTANT_MACROS;__STDC_FORMAT_MACROS;WIN32;_WIN32;_WINDOWS;UNICODE;_UNICODE;
WINVER=0x0602;_WIN32_WINNT=0x602;NOMINMAX;WIN32_LEAN_AND_MEAN;_HAS_EXCEPTIONS=0;
PSAPI_VERSION=1;CEF_USE_SANDBOX;CEF_USE_ATL;WRAPPING_CEF_SHARED;USING_CEF_SHARED;CMAKE_INTDIR="<Config>"
```

Release 额外有 `NDEBUG;_NDEBUG`。其余关键选项：`/std:c++17`、`/utf-8`、`/W4` + `TreatWarningAsError`、关闭 RTTI 与异常、`PrecompiledHeader=NotUsing`、`MultiProcessorCompilation`、SSE2；Debug 为 `/Od` + `BasicRuntimeChecks` + `/MTd` + `ProgramDatabase`，Release 为 `/O2`（MaxSpeed）+ `FunctionLevelLinking` + `StringPooling` + `/MD`；`Lib` 追加 `/IGNORE:4006,4221`（抑制重复符号告警），`AdditionalIncludeDirectories` 只有 `.\`（即 cef_wrapper 根）。

> `CEF_USE_SANDBOX` / `CEF_USE_ATL` 是从上游 CMake 配置照搬的普通宏：wrapper 源码中没有任何 `cef_sandbox_win.h` / `CefScopedSandboxInfo` 引用（全目录仅 `libcef_dll/CMakeLists.txt:489` 把该头列进 IDE 文件表），工程里也没有 `.rc`，所以 `ResourceCompile` 段缺 `WRAPPING_CEF_SHARED` 不影响产物。

**源文件规模**：`<ClCompile>` 186 条、`<ClInclude>` 284 条、`.filters` 也是 186 条；`libcef_dll/CMakeLists.txt` 的 `SRCS` 汇总同样 186 个 `.cc`。分布：`base/` 9、`cpptoc/` 71（59 + `test/` 5 + `views/` 7）、`ctocpp/` 94（70 + `test/` 9 + `views/` 15）、`wrapper/` 10、根目录 2（`transfer_util.cc`、`shutdown_checker.cc`）。

## 5. 目录结构

```
UILib/third_party/cef_wrapper/
├─ include/                      公开 C/C++ 头（288 个）：cef_*.h、capi/、internal/、base/、views/、wrapper/、test/
├─ libcef_dll/                   C++↔C 转换层：base/ cpptoc/ ctocpp/ wrapper/ + CMakeLists.txt（上游 CMake，本仓库不用它构建）
├─ bin/debug|release/win32|x64/  libcef.dll、libcef.lib、chrome_elf.dll、libEGL/libGLESv2、d3dcompiler_47、vulkan-1、vk_swiftshader、*.bin、cef_sandbox.lib
├─ Resources/                    resources.pak、chrome_100/200_percent.pak、icudtl.dat、locales/（55 个 .pak）
├─ libcef_dll_wrapper.vcxproj    本仓库自己的 wrapper 工程（+ .filters / .user）
├─ deploy_runtime.ps1 / README.md 部署脚本、上游口径说明（README 部分与实测不符，见 §11）
└─ Temp/  Lib/                   历史"单独构建"残留（$(SolutionDir) 为空时的相对落点），可删除
```

## 6. 编译 / 链接契约

| 宏 | 谁定义 | 作用 | 本仓库现状 |
| --- | --- | --- | --- |
| `WRAPPING_CEF_SHARED` | wrapper 工程四配置 | 允许编译 wrapper 侧代码；缺失即 `#error` | 已定义。对应上游 `libcef_dll/CMakeLists.txt` 末尾唯一的 `target_compile_definitions(... PRIVATE -DWRAPPING_CEF_SHARED)` |
| `USING_CEF_SHARED` | wrapper 工程四配置 | 让 `include/internal/cef_export.h` 把 `CEF_EXPORT` 展成 `__declspec(dllimport)`，`cef_*` 走导入表 | 已定义；**全仓库没有任何客户端工程定义它**——也不需要，因为 `cef_app.h:64/77` 的 `CefExecuteProcess`/`CefInitialize` 声明并未标注 `CEF_EXPORT` |
| `BUILDING_CEF_SHARED` | 无人定义 | 构建 `libcef.dll` 本体时把 `CEF_EXPORT` 展成 `dllexport` | 本仓库不使用 |

缺少 `WRAPPING_CEF_SHARED` 会命中的两类保护：

- `libcef_dll/cpptoc/*.h`、`libcef_dll/ctocpp/*.h` → `#error This file can be included wrapper-side only`（如 `cpptoc/app_cpptoc.h:19-20`）；
- `include/test/*.h`、`include/capi/test/*.h` → `#error This file can be included for unit tests only`，其条件是 `!BUILDING_CEF_SHARED && !WRAPPING_CEF_SHARED && !UNIT_TEST`（`include/test/cef_test_helpers.h:46-48`）；wrapper 源码本身要引入 `cef_test_helpers*`，所以定义 `WRAPPING_CEF_SHARED` 后同样满足。

**客户端侧规则**：只包含 `include/` 下的公开头、不定义 `WRAPPING_CEF_SHARED`、不包含 `libcef_dll/` 内部头。最终可执行目标启用 CEF 时按下面两行链接（顺序上 wrapper 在前）：

```
$(SolutionDir)Lib\<Platform>\libcef_dll_wrapper.lib                       # C++ API 实现
UILib\third_party\cef_wrapper\bin\<debug|release>\<win32|x64>\libcef.lib  # cef_* 导入库
```

## 7. 运行时部署

CEF 在 `CefSettings.resources_dir_path` / `locales_dir_path` 留空时按"与宿主 exe 同目录"查找资源，因此 `libcef.dll`、`chrome_elf.dll`、`*.pak`、`icudtl.dat`、`locales/` 必须与 `Main.exe` 放在一起。本仓库用脚本完成：

```powershell
powershell -File UILib\third_party\cef_wrapper\deploy_runtime.ps1 -TargetDir Run\Release_x64 -Configuration Release -Platform x64
```

脚本行为（`deploy_runtime.ps1`）：`-TargetDir` 必填，`-Configuration` 取 `Debug|Release`（默认 `Release`）、`-Platform` 取 `Win32|x64`（默认 `x64`）；从 `bin\<debug|release>\<Platform>` 复制扩展名为 `.dll/.bin/.dat/.pak/.json` 的文件，从 `Resources` 复制**顶层全部文件**，再把 `Resources\locales\*.pak` 复制到 `TargetDir\locales`；目录缺失或无可部署文件时直接 `throw`；最后打印 `cef_version.h` 中的版本串。

- 内核与图形：`libcef.dll`、`chrome_elf.dll`、`libEGL.dll`、`libGLESv2.dll`、`d3dcompiler_47.dll`、`vulkan-1.dll`、`vk_swiftshader.dll`、`vk_swiftshader_icd.json`、`snapshot_blob.bin`、`v8_context_snapshot.bin`（来自 `bin\<config>\<platform>`）。
- 资源与语言：`resources.pak`、`chrome_100_percent.pak`、`chrome_200_percent.pak`、`icudtl.dat`、`locales\*.pak`（55 个，来自 `Resources`）。
- 只参与链接、不部署：`libcef.lib`（导入库）、`cef_sandbox.lib`（`no_sandbox` 不需要，且脚本按扩展名过滤 `.lib`）。

初始化顺序（`cef_control/manager/cef_manager.cpp:157-191`）：

```cpp
CefMainArgs main_args(GetModuleHandle(NULL));
int exit_code = CefExecuteProcess(main_args, app, nullptr);  // 子进程在此阻塞并退出
if (exit_code >= 0) return false;                            // 返回码 ≥0 表示本进程是子进程，不再初始化
GetCefSetting(app_data_dir, settings);                       // no_sandbox 等
CefInitialize(main_args, settings, app, nullptr);            // Browser 进程继续；退出时 CefShutdown()
```

`GetCefSetting()` 固定设置 `no_sandbox = true`、`multi_threaded_message_loop = true`、`windowless_rendering_enabled = is_enable_offset_render_`，并把 `cache_path` 指到 `<app_data_dir>CefLocalStorage`、`log_file` 指到 `<app_data_dir>cef.log`。离屏渲染用 CPU 位图（`OnPaint`），因此 `ClientApp::OnBeforeCommandLineProcessing` 在 Browser 进程（`process_type` 为空）追加 `process-per-site`、`disable-gpu`、`disable-gpu-compositing`（`app/client_app.cpp:21-31`）。

## 8. 与 Main 的现状

`Main` 有 8 个配置（`Debug` / `Release` / `Cpl_Debug` / `Cpl_Release` × `Win32` / `x64`）：

- **链接与工程引用**：只有 `Release` / `Cpl_Release` 的四个配置在 `AdditionalDependencies` 里带 `libcef_dll_wrapper.lib`（另带 `nim_libcef.lib`），`Debug` / `Cpl_Debug` 四个配置不含任何 CEF 库；而 `<ProjectReference>` 无条件指向 wrapper 工程，所以构建任何配置都会先构建 wrapper（Debug 也产出 `libcef_dll_wrapper_d.lib`，只是没人链接）。
- **启用状态**：`ui_components.h:15-22` 用 `#if 0` 关掉了 `cef_control` 头文件的包含；`Main` 源码（`Main/*.cpp`、`*.h`）中没有任何 `CefManager` / `CefExecuteProcess` / `cef` 引用。`ui_components` 仍以 `SUPPORT_CEF` 编译 `cef_control` 的全部源码，但这些物件的符号没有被 `Main` 引用，链接器不会把它们从 `ui_components.lib` 拉进来。
- **启用步骤**：删掉 `ui_components.h` 的 `#if 0`；`Main` 入口在窗口创建前调用 `CefManager::Initialize`，退出时 `UnInitialize`；链接改用 `cef_wrapper\bin\<config>\<platform>\libcef.lib` 替换 `nim_libcef.lib`（后者是 NIM SDK 时期的 CEF 导入库，`Lib\<Platform>` 下，导出同名 `cef_*` 符号，符号集与 109 内核未必一致）；最后用 `deploy_runtime.ps1` 部署运行时。

## 9. 升级检查清单

1. 用新发行包的 `include/` 与 `libcef_dll/` **整体替换**，不要逐文件手改（translator 生成物的一致性靠整体替换保证）。
2. 按 `libcef_dll/CMakeLists.txt` 的 `SRCS` 同步 `.vcxproj` 的 `<ClCompile>`：当前两边都是 186 条且逐一对应；同步时顺带删掉磁盘上不参与编译的旧 `.cc`（见 §10）。
3. 对照 CMakeLists 的 `target_compile_definitions` 把新增定义补进四个配置（当前只有 `-DWRAPPING_CEF_SHARED` 一条）。
4. `bin/` 与 `Resources/` 用同一发行包整体替换，保持 `libcef.dll` 与资源配套；注意 `bin/` 未被 `.gitignore` 放行，入库需要 `git add -f`。
5. 更新 `include/cef_api_hash.h` 后，核对部署目录里 `libcef.dll` 的 `cef_api_hash(0)`（可用 `cef_version_info` / 冒烟程序打印）。
6. 按上游迁移表逐项检查 `ui_components/cef_control` 受影响接口（`OVERRIDE`→`override`、`CefBrowser::SendProcessMessage`→`CefFrame`、`OnCursorChange` 移到 `CefDisplayHandler` 等，完整表见 cef_wrapper/README.md）。
7. 重编 wrapper 四个配置 → 全量构建 → `deploy_runtime.ps1` 部署 → 冒烟：API hash 一致、`CefInitialize`/`CefShutdown` 正常、离屏渲染有 800×600 `OnPaint` 位图。

## 10. 注意事项

- **API hash 是硬门槛**：wrapper 头与 `libcef.dll` 版本错配不会给友好提示，`CefInitialize` 在 debug 版内核上直接 `NOTREACHED()`（Release 内核通常表现为初始化失败）。换内核必须头、DLL、资源三件套同步。
- **命名管道限制**：CEF 109 用 Mojo 命名管道做 browser↔renderer 通信，受限令牌 / 低完整性 / AppContainer / 沙箱 / 安全软件会让 `CreateNamedPipeW` 或 `CreateFileW` 返回 `ERROR_ACCESS_DENIED`（0x5），此时 `libcef` 在 `platform_channel.cc` 的 `PCHECK` 处直接 `int3`（WER 里表现为 `libcef.dll + 0x80000003`），宿主无补救机会。`CefManager::CheckCefIpcSupport()` 会预先复刻这两步调用并返回可读错误，应在 `CefInitialize` 之前调用。
- **运行时库不一致**：wrapper Debug 用 `/MTd`、Release 用 `/MD`；而 `Main` 的 Release/Cpl_Release 与 `Base` 的 Release 都是 `/MT`。当前 `Main` 不引用 wrapper 符号，静态库成员不会被拉入，所以没有暴露问题；一旦真正调用 `CefInitialize`，就会出现 `LNK2038: RuntimeLibrary mismatch`，需要把宿主或 wrapper 的 CRT 选项统一。
- **磁盘上的陈旧源文件**：`libcef_dll/` 实际有 199 个 `.cc`，比工程多 13 个（`base/` 4、`cpptoc/` 5、`ctocpp/` 4，如 `cef_bind_helpers.cc`、`geolocation_handler_cpptoc.cc`、`web_plugin_info_ctocpp.cc`、`request_callback_ctocpp.cc`）。它们不参与编译，改它们没有任何效果。
- **`Temp/` 与 `Lib/` 残留**：目录内存在 `Temp/libcef_dll_wrapper/*`、`Lib/x64/libcef_dll_wrapper.pdb` 等，是脱离解决方案单独构建（`$(SolutionDir)` 为空，输出落到工程目录相对路径）留下的中间物，不属于源码。

## 11. README 与实测事实的差异

| README 说法 | 实测 |
| --- | --- |
| "当前 186 个 `.cc`，与磁盘一致" | 工程与 CMakeLists 都是 186 条，但磁盘有 199 个 `.cc`，13 个未入工程 |
| "`.gitignore` 已放行 `bin/` 与 `Resources/`，内核文件随仓库分发"；"`cef_sandbox.lib` 仍被忽略" | `git check-ignore` 显示 `bin/.../libcef.dll` 仍被 `.gitignore:30` 的 `[Bb]in/` 命中，`git ls-files` 中 cef_wrapper 下 `bin/` 的跟踪文件为 **0**（`Resources/` 已跟踪，含 55 个 locale）；`cef_sandbox.lib`（85–196 MB）只是未跟踪，脚本按扩展名过滤不会部署 |
| "宿主需在入口最早期调用 `CefExecuteProcess`，之后再调 `CefManager::Initialize`" | 实际由 `CefManager::Initialize` 内部先调 `CefExecuteProcess`，`exit_code >= 0` 即返回，宿主只需调 `Initialize` |
| 链接契约写的是 `cef_wrapper\bin\<config>\<platform>\libcef.lib` | `Main` 实际链 `Lib\<Platform>\nim_libcef.lib`（NIM 遗留的 CEF 导入库），并未链 cef_wrapper 的 `libcef.lib` |
| "四个配置均可构建"（已验证） | 本次仅做静态核对，未重新构建；§10 的 `/MT` 与 `/MD` 差异在真正引用 wrapper 符号时会阻断链接 |

## 12. 参考文件

| 文件 | 用途 |
| --- | --- |
| [cef_wrapper/README.md](../UILib/third_party/cef_wrapper/README.md) | 上游口径说明、CEF 3.2623→109 迁移表、升级清单 |
| [libcef_dll_wrapper.vcxproj](../UILib/third_party/cef_wrapper/libcef_dll_wrapper.vcxproj) | 四配置宏定义（`:100`、`:140`、`:181`、`:222`）、输出路径（`:61-72`）、源文件清单（`:244` 起） |
| [include/cef_version.h](../UILib/third_party/cef_wrapper/include/cef_version.h) · [include/cef_api_hash.h](../UILib/third_party/cef_wrapper/include/cef_api_hash.h) · [libcef_dll/CMakeLists.txt](../UILib/third_party/cef_wrapper/libcef_dll/CMakeLists.txt) | 版本号、API hash、上游 SRCS 与 `WRAPPING_CEF_SHARED` 定义 |
| [libcef_dll/wrapper/libcef_dll_wrapper.cc](../UILib/third_party/cef_wrapper/libcef_dll/wrapper/libcef_dll_wrapper.cc) · [deploy_runtime.ps1](../UILib/third_party/cef_wrapper/deploy_runtime.ps1) | hash 校验与非生成代码入口；运行时部署脚本 |
| [cef_manager.cpp](../UILib/ui_components/cef_control/manager/cef_manager.cpp) · [Main/Main.vcxproj](../Main/Main.vcxproj) | 初始化顺序与自检；链接依赖（`:297`、`:337`、`:448`、`:488`）与 `ProjectReference`（`:653`） |

# 机房工具箱 2.0 · 解决方案总览

> 本文是整个仓库的入口文档：先说明**哪些部分参与生成程序、哪些不参与**，再给出总体架构、构建/部署方法与各模块文档索引。
>
> 配套文档：`docs/01-base.md` ~ `docs/12-script.md`。

---

## 1. 结论摘要

| 项 | 结论 |
| --- | --- |
| 原解决方案 | `机房工具箱2.0.sln`，共 10 个工程 |
| 其中参与生成程序的工程 | **9 个**：`base`、`Core`、`Media`、`DuiLib`、`ui_components`、`libcef_dll_wrapper`、`libInjecter`、`Main`、`Hook` |
| 不参与的工程 | **1 个**：`Cpl-Test`（`cpltest/`，测试启动器） |
| 过滤后的构建解决方案 | `机房工具箱2.0.Build.sln`（已生成并验证 8 种配置） |
| 最终产物 | `Main.exe`（Debug/Release）、`Main.dll`（Cpl_Debug/Cpl_Release，控制面板项）、`Hook.dll`（四种配置；x64 当前导出缺失，见 1.1） |
| 另有源码级组成 | `Public/ShareMemory.*`（编入 Core）、`Logger/LiteLog.hpp`（编入 Main/Core） |

"参与生成程序"的判定标准：

1. 工程产物（`.lib`/`.exe`/`.dll`）被最终程序的编译、链接或加载过程使用；或
2. 源码/头文件被最终程序的编译单元直接包含并编入二进制；或
3. 是最终程序链接所必需的预编译库（如 FFmpeg 导入库、OpenSSL 静态库）。

只用于验证、演示、逆向分析、驱动原型或构建缓存的目录，一律排除。

### 1.1 开始构建前必须知道的三个问题

> 这三项是代码/工程现状，不是本文档改动造成的；细节见对应模块文档。

1. **`Hook.dll` 的导出名已统一**：旧 `Hook.def` 使用 32 位修饰名，导致 x64 不导出 `Init`，且 `Init` 会与 `base.lib` 的 `FrameworkThread::Init` 冲突（LNK4022/LNK2001）。现已改为 `exports.cpp` 使用 `extern "C"` + 按平台选择 `Hook.Win32.def` / `Hook.x64.def`，两种位数都导出 `Init`/`UnInit`/`Refush`（已用 `dumpbin` 验证）。
2. **Release 的 CRT 已统一为 `/MT`**：原先 `DuiLib`、`ui_components` 的 Release 用 `/MD`，与 `Main`/`Base`/`Core`/`Media` 的 `/MT` 冲突；仓库中的工程文件已改为 `MultiThreaded`。如果使用旧的 `Lib` 产物，请先清理 `Temp`/`Lib` 再重建，避免把旧的 `/MD` 目标文件链接进 `/MT` 程序。
3. **`ui_components` 与 `libcef_dll_wrapper` 目前只“链接”不“使用”**：Main 源码没有引用它们的符号，链接器不会抽出任何目标文件；但 `Main.vcxproj` 的链接清单包含它们，删除工程会缺库。它们属于“构建期参与、运行期未使用”。

---

## 2. 参与生成程序的部分

### 2.1 解决方案内的工程

| 工程 | 工程类型 | 产物（Debug / Release） | 进入哪个最终产物 | 角色 |
| --- | --- | --- | --- | --- |
| `base` | 静态库 | `Lib\<Platform>_d\base_d.lib` / `Lib\<Platform>\base.lib` | `Main.exe`、`Hook.dll` | 基础设施：字符串/文件/进程/网络/线程/消息循环/加密/压缩 |
| `Core` | 静态库 | `Lib\<Platform>_d\Core.lib` / `Lib\<Platform>\Core.lib` | `Main.exe` | 业务核心：功能开关、注入、报文、画面改写、清理 |
| `Media` | 静态库 | `Lib\<Platform>_d\Media.lib` / `Lib\<Platform>\Media.lib` | `Main.exe`（经 Core 使用） | FFmpeg 播放封装（可选 Media Foundation 后端）+ DirectSound 输出 |
| `DuiLib` | 静态库 | `Lib\<Platform>_d\DuiLib.lib` / `Lib\<Platform>\DuiLib.lib` | `Main.exe` / `Main.dll` | 界面库（本仓库定制版） |
| `ui_components` | 静态库 | `Lib\<Platform>_d\ui_components_d.lib` / `Lib\<Platform>\ui_components.lib` | `Main.exe` / `Main.dll` | DuiLib 扩展控件（CEF、文件列表、窗口管理等） |
| `libcef_dll_wrapper` | 静态库 | `Lib\<Platform>_d\libcef_dll_wrapper_d.lib` / `Lib\<Platform>\libcef_dll_wrapper.lib` | `Main.exe`（Release/Cpl_Release 链接） | CEF 109 的 C++↔C 封装层 |
| `libInjecter` | 静态库 | `Lib\<Platform>_d\libInjecter.lib` / `Lib\<Platform>\libInjecter.lib` | `Main.exe`、`Hook.dll` | 远程内存读写、特征码、IAT/E8 改写、远程调用 stub |
| `Main` | 应用程序 / 动态库 | `Run\<Config>_<Platform>\Main.exe` 或 `Main.dll` | 最终程序 | 主界面、页面、Lua 脚本运行时、资源打包 |
| `Hook` | 动态库 | `Run\<Config>_<Platform>\Hook.dll` | 注入到极域学生端 | 画面替换、脏矩形改写、窗口消息过滤 |

说明：

- `Main` 的 8 个配置分别产出 **EXE**（`Debug`/`Release`）和 **CPL**（`Cpl_Debug`/`Cpl_Release`，`_CPL_MODE` 宏 + `Main.def` 导出 `CPlApplet`）。两者是同一份源码的两种入口。
- `libcef_dll_wrapper` 在 Release 配置被 `Main` 链接；当前 `Main` 代码尚未启用 CEF 控件（`Main/README.md` 与 `cef_wrapper/README.md` 均有说明），但工程仍参与构建与链接，属于"参与"范围。
- **链接但未引用**：`ui_components` 的源码当前没有被 `Main` 包含（`ui_components.h` 的 CEF 部分被 `#if 0` 关闭，Main 也没有引用其它控件），`libcef_dll_wrapper` 同样没有目标文件被抽出；它们仍在 `Main` 的链接清单里，删掉工程会导致链接缺库，因此保留为"构建期参与、运行期未使用"。详见 `docs/05-ui-components.md` 与 `docs/06-cef-wrapper.md`。
- `Hook.dll` 必须与目标进程位数一致：注入 32 位学生端用 Win32 版，64 位用 x64 版。

### 2.2 解决方案外的参与源码

| 路径 | 参与方式 | 说明 |
| --- | --- | --- |
| `Public/ShareMemory.h/.cpp` | `Core.vcxproj` 直接编译（`Core.vcxproj:185`） | 共享内存布局、功能开关、极域特征码常量；`Hook` 也包含该头 |
| `Logger/LiteLog.hpp` | 被 `Main`/`Core` 的多个 `.cpp` 包含 | 单头文件日志库，无独立工程 |
| `Base/third_party/*` | 编入 `base.lib` | zlib、minizip-ng、json、chrome atomicops 等 |
| `Core/third_party/miniz` | 编入 `Core.lib` | ZIP 读写 |
| `Media/3rdparty/ffmpeg` | `Media.vcxproj` 的 include 根 | FFmpeg 头文件；导入库在 `Lib/` |
| `Main/third_party/lua`、`luabridge` | 编入 `Main.exe` | Lua 5.5 与 LuaBridge 3.1 |
| `Hook/3rdparty/minhook` | 编入 `Hook.dll` | API Hook 引擎 |
| `libInjecter/third_party/asmjit` | 编入 `libInjecter.lib` | 远程调用 stub 的汇编器 |
| `UILib/third_party/cef_wrapper` | 独立工程（见上表） | CEF 封装层与运行时 |
| `UILib/third_party/libxl`、`mini_blink` | 被 `ui_components` 的源码包含 | Excel 导出头、MiniBlink WebView 头/DLL |
| `Base/third_party/openssl` | `Directory.Build.props` 指定 include/lib | `base.lib` 的加密功能链接 OpenSSL 静态库 |
| `Lib/<Platform>[_d]/*.lib` | 链接输入 | FFmpeg、WebP、zlib、OpenSSL、CommCtrlBoxes 等预编译库 |

### 2.3 预编译依赖（构建输入，不是"源码部分"）

| 位置 | 内容 |
| --- | --- |
| `Lib/Win32`、`Lib/Win32_d`、`Lib/x64`、`Lib/x64_d` | 各工程产物 + FFmpeg 导入库 + WebP/zlib/OpenSSL/`CommCtrlBoxes` 等 |
| `Base/third_party/openssl/dist/<Platform>/<release_mt|release_md|debug_mtd>/` | OpenSSL 头文件与 `libcrypto.lib`/`libssl.lib`（按 CRT 分三份） |
| `UILib/third_party/cef_wrapper/bin/<config>/<platform>/` | `libcef.dll`、`libcef.lib`、`chrome_elf.dll` 等 |
| `UILib/third_party/cef_wrapper/Resources/` | `resources.pak`、`icudtl.dat`、`locales/` |
| `UILib/third_party/mini_blink/dll/` | MiniBlink 运行时 DLL |

这些目录**不参与源码编译**，但缺失时链接或运行会失败，属于"构建/部署必需"。

---

## 3. 不参与生成程序的部分

| 路径 | 性质 | 处理 |
| --- | --- | --- |
| `cpltest/`（工程 `Cpl-Test`） | 测试启动器：`LoadLibraryW("Main.dll")` 后调用 `CPlApplet(NULL, 5, ...)`，仅用于验证 CPL 模式 | **从构建解决方案中移除**，源码保留 |
| `Drv/` | KMDF 驱动原型（`\Device\StudentTool`），未加入解决方案，应用侧无引用 | 不参与构建；需要 WDK 单独编译 |
| `utils/examples/` | HTTP 客户端示例（`http_example.cpp` + 本地测试服务器） | 不参与构建 |
| `utils/CommCtrlBoxes/` | 消息框/TaskDialog 小工具源码；`Main` Release 仍链接 `CommCtrlBoxes.lib`，但源码中未检索到对 `CustomMessageBox`/`ShowAdvancedTaskDialog` 的调用 | 视为遗留依赖，不纳入文档主体 |
| `Hook/original_dll/` | 逆向分析用的原始 `libTDDesk2.dll` 与 IDA 数据库 | 不参与构建 |
| `Main/design/` | 界面美术源文件（PSD/PNG、切图） | 不参与构建 |
| `Media/Temp/video_verify/`、`Temp/comdparse`、`Temp/e2e`、`Temp/carettest` 等 | 验证程序与素材 | 不参与程序构建，可作为验证参考 |
| `Temp/`、`Run/` | 中间文件、构建产物、日志 | 构建产物目录 |
| `.vs/`、`packages/` | VS 缓存、NuGet/WDK 包 | 环境/依赖缓存 |
| 根目录 `*.obj`、`tool.e`、`tool.bak`、`build.log`、`defines.txt` | 历史编译产物/日志/宏 dump | 不属于源码，可清理 |
| `upload.exe`、`config.txt`、`UpdateTheme.cmd` | 构建后上传/打包脚本与配置 | 参与构建流水线，但不是程序代码 |

完整逐项说明见 `docs/11-excluded.md`。

---

## 4. 过滤后的构建解决方案

### 4.1 文件与差异

新增 `机房工具箱2.0.Build.sln`，与 `机房工具箱2.0.sln` 的唯一差异：

- 移除了工程 `Cpl-Test`（`cpltest\cpltest.vcxproj`，GUID `{A09B5F9B-...}`）的 `Project` 块；
- 移除了 `GlobalSection(ProjectConfigurationPlatforms)` 中该工程的 8 行配置映射；
- 其余工程、GUID、依赖、配置映射、`SolutionGuid` 均未改动。

原 `机房工具箱2.0.sln` **保持原样**，需要构建/调试 `Cpl-Test` 时仍可使用。

### 4.2 验证

已用 VS2022 MSBuild 对 8 种配置执行 `ValidateSolutionConfiguration`，均返回 0：

```powershell
$msb = 'F:\Program\MSVS\2022\Community\MSBuild\Current\Bin\MSBuild.exe'
foreach ($c in 'Debug','Release','Cpl_Debug','Cpl_Release') {
  foreach ($p in 'x64','x86') {
    & $msb '机房工具箱2.0.Build.sln' /t:ValidateSolutionConfiguration `
      "/p:Configuration=$c" "/p:Platform=$p" /nologo /v:q
  }
}
```

### 4.3 构建命令

```powershell
# 完整构建（推荐 x64 Release）
& $msb '机房工具箱2.0.Build.sln' /m /p:Configuration=Release /p:Platform=x64

# 只构建主程序及其依赖
& $msb '机房工具箱2.0.Build.sln' /t:Main /p:Configuration=Release /p:Platform=x64

# 只构建 Hook（也有独立的 Hook.sln）
& $msb '机房工具箱2.0.Build.sln' /t:Hook /p:Configuration=Release /p:Platform=x86
```

> 注意：`base`、`Core`、`Media`、`DuiLib`、`ui_components`、`libcef_dll_wrapper` 的输出路径使用 `$(SolutionDir)`。
> 直接 `msbuild xxx.vcxproj`（不经过解决方案）时这些库会落到工程目录下的 `Lib/`、`Temp/`，而不是仓库根目录的
> `Lib/`、`Temp/`；随后构建 `Main` 时会找不到库。**请通过解决方案构建**。

---

## 5. 总体架构

```text
                        ┌─────────────────────────────────────────────┐
                        │                Main.exe / Main.dll          │
                        │  入口 Entry.cpp · 主窗口 MainWindow          │
                        │  页面 Page/PageManager · 复合控件 Custom*    │
                        │  Lua 脚本 Script/* · 资源 res.zip/Style.zip│
                        └───────┬───────────────┬─────────────┬───────┘
                                │               │             │
                   ┌────────────▼───┐   ┌───────▼──────┐  ┌───▼────────────┐
                   │   DuiLib       │   │ ui_components│  │  Core.lib       │
                   │  XML 界面/渲染 │   │ 扩展控件     │  │ 功能开关/报文   │
                   └────────────────┘   └──────┬───────┘  │ 注入/画面改写   │
                                               │          └───┬────────┬───┘
                                     ┌─────────▼───────┐      │        │
                                     │ libcef_dll_     │  ┌───▼────┐ ┌─▼─────────┐
                                     │ wrapper (CEF)   │  │ Media  │ │ base.lib  │
                                     └─────────────────┘  │ FFmpeg │ │ 基础设施   │
                                                          └────────┘ └───────────┘
                   ┌──────────────────────────────────────────────────────────┐
                   │ libInjecter.lib：远程内存/特征码/IAT/E8/远程调用 stub     │
                   └───────────────┬──────────────────────────────────────────┘
                                   │
                        ┌──────────▼──────────┐        ┌──────────────────────┐
                        │      Hook.dll       │◄───────┤ Global\ShareData      │
                        │ 注入极域学生端进程   │  共享  │ （Core 创建/写入）    │
                        │ BitBlt/窗口/脏矩形   │  内存  └──────────────────────┘
                        └─────────────────────┘
```

模块职责一句话：

- `base`：与业务无关的 Win32 基础设施（消息循环、线程、网络、文件、加密、压缩）。
- `Core`：机房工具箱的业务核心，控制端的所有"动作"都在这里（功能开关、远程命令、画面改写、注入）。
- `Media`：FFmpeg 视频/音频播放（可选 Media Foundation 后端）与 DirectSound 输出，供 Core 的监控画面使用。
- `DuiLib`：界面框架；`ui_components` 在其上提供 CEF、文件列表、窗口管理等扩展。
- `libInjecter`：注入与内存改写工具箱（Hook 的技术底座）。
- `Main`：控制端 UI 与入口，EXE/CPL 双形态。
- `Hook`：注入到极域学生端 DLL，替换采集画面、阻止窗口变化与远程控制。

---

## 6. 构建顺序与依赖

解决方案级依赖（`JiyuKiller2.sln` 的 `ProjectDependencies`，已与各工程的
`ProjectReference` / `AdditionalDependencies` 对齐）：

```text
base ──► Core ──────────────► Main
  │        ▲                   ▲
  ├──► Media ──────────────────┤
  ├──► libInjecter ──► Hook ───┤
  ├──► DuiLib ──► ui_components┤
  │                 ▲          │
  └─────────────────┴── libcef_dll_wrapper
```

逐项说明：

- `ui_components` 依赖 `base`、`DuiLib`、`libcef_dll_wrapper`：扩展控件建立在 DuiLib 与 CEF 之上。
- `Main` 依赖 `Core`、`Media`、`base`、`libInjecter`、`DuiLib`、`ui_components`、`libcef_dll_wrapper`
  （其 `ProjectReference` 与链接清单覆盖全部静态库）。
- `Hook` 依赖 `base`、`libInjecter`（`Hook.sln` 中这两个工程也已勾选“生成”）。
- `DuiLib` 只依赖 `base`（仅用到 `base/callback` 等头文件），不再反向依赖 `ui_components`。
- `Cpl-Test` 保留在解决方案中但不勾选生成；`Drv`（KMDF 驱动原型）不属于本解决方案，
  需要用 WDK 单独编译 `Drv\Drv.vcxproj`。

实际链接关系（以 `AdditionalDependencies` 为准）：

| 使用方 | 链接的仓库内静态库 |
| --- | --- |
| `Main` | `Core.lib`、`Media.lib`、`base(_d).lib`、`DuiLib.lib`、`ui_components(_d).lib`、`libInjecter.lib`、`libcef_dll_wrapper.lib`（仅 Release） |
| `Core` | 无显式仓库内 `.lib`（通过 `Main` 最终链接；自身编译 `Public/ShareMemory.cpp`） |
| `Hook` | `base(_d).lib`、`libInjecter.lib` |
| `Cpl-Test`（不参与生成） | `libInjecter.lib`、`base(_d).lib` |

构建顺序建议：`base` → `Media`/`libInjecter`/`libcef_dll_wrapper` → `DuiLib` → `ui_components` → `Core` → `Main` → `Hook`。
MSBuild 会按解决方案依赖自动排序；并行构建（`/m`）也可用。

---

## 7. 输出与部署

### 7.1 目录

| 目录 | 内容 |
| --- | --- |
| `Lib/<Platform>/`、`Lib/<Platform>_d/` | 所有静态库（Release / Debug），以及第三方导入库 |
| `Run/<Config>_<Platform>/` | 最终二进制、PDB、运行期 DLL |
| `Temp/<Project>/` | 各工程中间文件（`.obj`、`.tlog`、`.pdb`） |
| `Run/Cpl_*` | 控制面板 DLL 形态 |

`Run/Debug_x64` 的典型内容：

```text
Main.exe  Main.pdb  Hook.dll  Hook.pdb
avcodec-61.dll avfilter-10.dll avformat-61.dll avutil-59.dll
swresample-5.dll swscale-8.dll
libwebp.dll libwebpdecoder.dll libwebpdemux.dll libwebpmux.dll libsharpyuv.dll
zlibd1.dll pkgconf-7.dll
```

### 7.2 运行期依赖

- **FFmpeg 7.x**：`avcodec-61`、`avformat-61`、`avutil-59`、`swscale-8`、`swresample-5`，由 `Main` DelayLoad；
- **WebP**：`libwebp*.dll`、`libsharpyuv.dll`；
- **zlib**：Debug 为 `zlibd1.dll`，Release 为 `zlib1.dll`（`config.txt` 的上传清单未列出 zlib，需单独确认）；
- **CEF（可选）**：启用 CEF 时需按 `deploy_runtime.ps1` 部署 `libcef.dll`、`chrome_elf.dll`、`*.pak`、`icudtl.dat`、`locales/`。注意 `cef_wrapper/bin/` 被 `.gitignore` 的 `[Bb]in/` 规则忽略（`git ls-files` 为 0），当前工作区之所以有内核文件是本地保留；新克隆需从同版本 CEF 发行包补齐 `bin/` 与 `Resources/`；
- **Hook.dll**：与 `Main.exe` 同目录，或按实际加载路径放置。

### 7.3 构建后事件

`Main.vcxproj` 的 `PostBuildEvent` 调用根目录 `upload.exe <Configuration>_<Platform>`：

- 上传目标与文件清单在 `config.txt` 中配置（`server`、`local_*`、`dest_*`、`file_*`）；
- 该步骤**不属于程序本身**，但会影响构建日志；离线环境下会失败或超时，可按需禁用；
- `PreBuildEvent` 用 `Main/tools/7z.exe` 把 `resources/lang`、`resources/themes` 打成 `Style.zip`，供 `Main.rc` 以 `IDR_THEME` 嵌入。

### 7.4 CPL 模式注册

`Main.dll` 导出 `CPlApplet`（`Main.def`）。使用时把 `Main.dll` 改名为 `*.cpl` 放入 `%SystemRoot%\System32`（或通过控制面板"添加"），双击后走 `CPL_DBLCLK → LoadWindow()`。`Cpl-Test` 就是为避免注册而写的临时启动器（已排除出构建）。

---

## 8. 环境要求

| 项 | 要求 |
| --- | --- |
| Visual Studio | 2022（v143 工具集） |
| Windows SDK | `10.0.22621.0`（`Main`/`base`/`Hook`/`libInjecter`/`ui_components`/`cef_wrapper`）；`Core`/`Media`/`DuiLib` 写的是 `10.0`，取本机最新安装版本 |
| C++ 标准 | C++17（各工程 `LanguageStandard=stdcpp17`） |
| 字符集 / CRT | Unicode；静态 CRT（`/MT`、`/MTd`） |
| 构建工具 | `Main/tools/7z.exe`（预生成 `Style.zip`） |
| 驱动（可选） | WDK 10.0.26100（仅 `Drv/`，已排除） |
| 其他 | `Lib/` 预编译库、`Base/third_party/openssl` 预编译库、CEF 运行时（可选） |

---

## 9. 文档索引

| 文档 | 内容 |
| --- | --- |
| `docs/00-overview.md` | 本文：范围、清单、架构、构建、部署 |
| `docs/01-base.md` | `base` 基础设施静态库 |
| `docs/02-core.md` | `Core` 业务核心（功能开关/报文/注入/画面改写） |
| `docs/03-media.md` | `Media` FFmpeg 播放与 DirectSound |
| `docs/04-duilib.md` | `DuiLib` 界面库 |
| `docs/05-ui-components.md` | `ui_components` 扩展控件 |
| `docs/06-cef-wrapper.md` | `libcef_dll_wrapper` CEF 封装层 |
| `docs/07-main.md` | `Main` 主程序（EXE/CPL、UI、Lua、资源） |
| `docs/08-hook.md` | `Hook` 注入 DLL |
| `docs/09-libinjecter.md` | `libInjecter` 注入/内存改写库 |
| `docs/10-shared-source.md` | `Public/ShareMemory` 与 `Logger/LiteLog` |
| `docs/11-excluded.md` | 排除项逐条说明 |
| `docs/12-script.md` | `Main` 的 Lua 脚本系统：双向接口、沙箱、确认层、API 扩展点与测试 |

---

## 10. 阅读约定

- **配置名**：`Debug`/`Release` 产出 EXE；`Cpl_Debug`/`Cpl_Release` 产出控制面板 DLL；平台为 `Win32`（即 x86）或 `x64`。
- **`_d` 后缀**：Debug 版静态库名，如 `base_d.lib`、`ui_components_d.lib`；`Main` 的 Debug/Cpl_Debug 配置链接的也是 `ui_components_d.lib`（已修正原先误写为 `ui_components.lib` 的问题）。
- **路径写法**：文档中的 `path:line` 均相对仓库根目录。
- **"当前"**：指本仓库当前提交的代码状态（2026-12），不是上游 DuiLib/CEF/Mythware 的通用行为。

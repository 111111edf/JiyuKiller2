# Main（主程序）

`Main/Main.vcxproj` 是机房工具箱 2.0 的控制端主程序：一份源码，两种产物（`Main.exe` / 控制面板项 `Main.dll`），MSBuild + v143 构建。

## 1. 定位与职责

Main 是**控制端 UI 进程**，不实现协议、不实现注入、不实现解码，只负责：

| 职责 | 落地位置 |
| --- | --- |
| 程序 / 控制面板项入口 | `src/Entry.cpp`（`wWinMain` / `CPlApplet`） |
| UI 线程、主题与语言包装载 | `src/App/MainThread.cpp` |
| 主窗口（自绘边框、页面、控件绑定） | `src/App/MainWindow.{h,cpp}` |
| 页面切换（选项卡 ↔ 页面/子页面） | `src/Pages/{Pages.h,Page.cpp,PageManager.cpp}` |
| 复合控件 | `src/Controls/*` |
| 宿主能力（注入、套接字、共享内存、快捷键） | 转调 `Core/main/main.h` 的 `Main::*` |
| 静态界面与主题 | `resources/themes/default/**`（打进 `Style.zip`） |

业务动作最终落到 `Core.lib`：`Main::SetTargetPID`、`Main::SetFeatureofControler`、`Main::StartInjectControler`、`Main::SendRemoteShutdown`、`Main::InitSocket` 等。Main 自身不持有协议细节。

## 2. 两种产物与入口流程

`_CPL_MODE` 决定 `Entry.cpp` 编哪条入口（`Windows.h` 之后才条件包含 `<cpl.h>`）：

```text
               ┌──────────────────────────────────┐
 非 _CPL_MODE  │ wWinMain (Entry.cpp:75)          │ Application  → Main.exe
               │   _DEBUG 时 ShowConsole()        │
               └───────────────┬──────────────────┘
               ┌───────────────▼──────────────────┐
 _CPL_MODE     │ CPlApplet (Entry.cpp:55)         │ DynamicLibrary → Main.dll
 CPL_NEWINQUIRE│  填 NEWCPLINFO（"机房工具箱"）   │ 导出见 Main.def（仅 CPlApplet @1）
 CPL_DBLCLK    │  LoadWindow(GetCommandLineW())   │
               └───────────────┬──────────────────┘
               ┌───────────────▼──────────────────┐
               │ int LoadWindow(PWSTR lpCmdLine)  │
               │  InitLogger → [CPL] IsLoaded 守卫 │
               │  RtlAdjustPrivilege(SE_DEBUG)    │
               │  InitUIAccess → CoInitialize     │
               │  MainThread::RunOnCurrentThreadWithLoop(kUIMessageLoop)
               │  CoUninitialize → return 0       │
               └──────────────────────────────────┘
```

```cpp
int  LoadWindow(IN PWSTR lpCmdLine);                                   // Entry.cpp:20
int  APIENTRY wWinMain(HINSTANCE, HINSTANCE, PWSTR, int);              // Entry.cpp:75（非 CPL）
extern "C" EXPORTS BOOL APIENTRY CPlApplet(HWND, UINT, LPARAM, LPARAM);// Entry.cpp:55（CPL）
```

* `Main.def` 声明 `LIBRARY "Main.dll"`、`EXPORTS CPlApplet @1`，只被 4 个 `Cpl_*` 配置的 `ModuleDefinitionFile` 启用。
* CPL 模式在 `LoadWindow` 里有 `static bool IsLoaded` 守卫（`Entry.cpp:23-25`），同进程重复 `CPL_DBLCLK` 不重复建窗——这是**唯一**的"单实例"机制。
* `CPL_NEWINQUIRE` 的 `szName` 固定 `L"机房工具箱"`，`hIcon` 取 `LoadIcon(NULL, IDC_ICON)`。
* EXE 模式**没有**互斥体单实例，可多开。

## 3. 在系统中的位置

```text
控制面板 ──CPlApplet──► Main.dll ─┐
cpltest.exe（调试宿主）───────────┤ 同一套源码
用户双击 ─────────────► Main.exe ─┴─► Core.lib ─► 共享内存 Global\ShareData / UDP / 注入
                                        │
                                        └─► Hook.dll ─► 注入 StudentMain.exe
UI 依赖：DuiLib + ui_components（+ Release 的 cef wrapper）
```

解决方案中 Main 的 `ProjectDependencies` 是 Core、base、libInjecter、Media；`ProjectReference` 只有 `DuiLib`、`ui_components`、`libcef_dll_wrapper`。即 Core/Media/Base 先构建，Main 按 `.lib` 链接，不是工程引用。

## 4. 构建属性

| 配置 | ConfigurationType | 调试库 | `_CPL_MODE` | 模块定义 |
| --- | --- | --- | --- | --- |
| Debug / Release（Win32、x64） | Application | 是 / 否 | 否 | — |
| Cpl_Debug / Cpl_Release（Win32、x64） | DynamicLibrary | 是 / 否 | 是 | `Main.def` |

公共属性：`v143`、`Unicode`、`10.0.22621.0`、`SubSystem=Windows`、`stdcpp17`、`ConformanceMode=false`、`SDLCheck=true`、`Level4`、`PrecompiledHeader=NotUsing`、`MultiProcessorCompilation=true`、`/utf-8`、`EnableEnhancedInstructionSet=AdvancedVectorExtensions`、`AssemblerOutput=All`、`GenerateManifest=false`；Release/Cpl_Release 额外 `WholeProgramOptimization`、`SetChecksum`。

`OutDir = ..\Run\$(Configuration)_$(Platform)\`，`IntDir = ..\Temp\$(ProjectName)\`（8 配置**相同**，风险见 12 节）。工程平台名是 `Win32`/`x64`，磁盘目录因此是 `Run\Debug_Win32`、`Run\Cpl_Release_x64` 等（8 个均存在）；解决方案平台名是 `x86`/`x64`。

链接库：

| 配置组 | 库目录 | 主要依赖 |
| --- | --- | --- |
| Debug / Cpl_Debug | `..\Lib\$(Platform)_d` | `Core.lib` `Media.lib` `base_d.lib` `DuiLib.lib` `ui_components_d.lib` `libInjecter.lib` `zlibd.lib` `dsound.lib` + FFmpeg |
| Release / Cpl_Release | `..\Lib\$(Platform)` | `Core.lib` `Media.lib` `Base.lib` `CommCtrlBoxes.lib` `DuiLib.lib` `libcef_dll_wrapper.lib` `nim_libcef.lib` `ui_components.lib` `libInjecter.lib` `zlib.lib` `dsound.lib` + FFmpeg |

FFmpeg 导入库两组相同：`avcodec` `avfilter` `avformat` `avutil` `libmfx` `libsharpyuv` `libwebp(decoder/demux/mux)` `swresample` `swscale`。延迟加载（8 配置一致）：`avcodec-61.dll;avformat-61.dll;avutil-59.dll;swscale-8.dll;swresample-5.dll`。`avfilter.lib` 虽在链接项里，但工程源码未检索到任何 `avfilter` API 调用（无 `#include <libavfilter/...>`、无 `avfilter_*` 符号），导入表通常不会包含 `avfilter-10.dll`；是否需要该 DLL 应以 `dumpbin /dependents` 或实际运行结果为准。系统库：`User32 Gdi32 Ole32 OleAut32 Ws2_32 Dwmapi Advapi32 Ntdll Iphlpapi Shell32 Comdlg32 Version Psapi netapi32 snmpapi`。

**库镜像同步（重要）**：Main 按 `Lib\$(Platform)_d`/`Lib\$(Platform)` 链接，而不是直接链接 `UILib\Duilib\Lib`。修改 DuiLib 头文件布局后，必须把 `UILib\Duilib\Lib\Win32_d\DuiLib.lib` 复制到 `Lib\Win32_d\`（x64 同理），`ui_components` 也要同步；否则 Main 的对象文件/静态库对同一类使用不同布局，运行时会命中 `Run-Time Check Failure #0 - The value of ESP was not properly saved`，程序停在断言框，CPU 测量完全失真。

生成事件（8 配置相同，`Pre/PostBuildEventUseInBuild=true`）：

```text
PreBuild : cd /d "$(ProjectDir)resources"
           "$(ProjectDir)tools\7z.exe" a -tzip Style.zip lang themes
PostBuild: $(SolutionDir)upload.exe $(Configuration)_$(Platform)
```

## 5. 目录结构

| 路径 | 说明 | 参与构建 |
| --- | --- | --- |
| `src/Entry.cpp`、`src/build.h` | 入口、`_WIN32_WINNT_WIN7` | 是 |
| `src/App/MainThread.*`、`MainWindow.*` | UI 线程、主窗口与全部事件处理 | 是 |
| `src/Bootstrap/AppGlobal.*`、`InitProtect.cpp` | `g_hInstance`/`EnabledDebug`；静态期清理 | 是 |
| `src/Common/{CustomDefines.h,UiHelper.h,Logger.*,Console.*,CheckUIAccess.*}` | 控件名宏（与 `Main.xml` 的 `name` 一一对应）、`dataid` 宏、模板工具、日志、控制台、UIAccess | 是 |
| `src/Controls/CustomItems.h`、`Custom*.cpp` | 复合项契约、`CustomBaseItem<BoxT>`、7 个复合项实现 | 是 |
| `src/Controls/CustomItemFactory.*`、`CustomVideoPlayer.*` | 标签工厂、视频画面控件 | 是 |
| `src/Pages/{Pages.h,Page.cpp,PageManager.cpp}` | 页面框架（无独立 PageManager.h） | 是 |
| `src/Script/*` | 脚本运行时：`ScriptEngine`、`ScriptSandbox`、`ScriptGuard`、`ScriptApi*`、`ScriptClasses`、`ScriptConfirmOverlay`、`ScriptDispatcher`、`ScriptRuntime`、`ScriptTypes` | 是 |
| `src/App/HostBridge.*` | 宿主能力门面（原 `UserScriptBridge`，与 Lua 无关） | 是 |
| `src/Common/Localization.h` | `_TT` 本地化宏 | 是 |
| `third_party/lua/*.c`、`third_party/luabridge/*` | Lua 5.5 源码（含 `luac.c`）、LuaBridge 3.1 头 | 是 / 仅头 |
| `resources/{Main.rc,resource.h,icon.ico,res.zip,Style.zip}` | RC 与嵌入资源 | RC 引用 |
| `resources/themes/default/{global.xml,MainWindow/Main.xml}`、`lang/*.ini` | 主题与语言包 | 打包 |
| `resources/Main.manifest`、`Main_EnableXPStyle.manifest` | 清单（仅前者被嵌入） | 部分 |
| `design/**`、`tools/**` | 美术源文件；`7z.exe` 等工具 | 否 / 仅被事件调用 |

## 6. 启动与初始化流程

```text
LoadWindow
 ├─ _Logger::InitLogger()                // log_<时间戳>.log、控制台 UTF-8/VT、注册日志回调
 ├─ [CPL] IsLoaded 检查
 ├─ RtlAdjustPrivilege(SE_DEBUG_PRIVILEGE)   // 失败仅 LOG_WARN
 ├─ InitUIAccess(lpCmdLine) / CoInitialize
 ├─ MainThread::RunOnCurrentThreadWithLoop(kUIMessageLoop)
 │   ├─ Init()：OpenResZip(IDR_THEME,"THEME","",g_hInstance)
 │   │          Startup(L"", CreateControlCallback(), false)   // 资源根 themes\default
 │   │          LoadStringTable(GetZipData(L"lang/zh_CN.ini"))
 │   │          new MainWindow → Create(...) → CenterWindow → ShowWindow
 │   │            └─ WM_CREATE → OnCreate → builder.Create(Main.xml) → InitWindow()
 │   │                 ├─ HostBridge::Initialize()                // Main::Init() 装键盘钩子
 │   │                 ├─ HostBridge::AttachControlerProcess()、Main::hWnd = m_hWnd
 │   │                 ├─ InitDefaultSettings() → InitElements() // 绑定 Log 日志输入框并接上日志回调队列
 │   │                 ├─ ScriptRuntime::Initialize(...)           // VM + 沙箱 + API + 确认层 + 投递器
 │   │                 ├─ InitIcon()、DwmSetMargin(1,1,32,1)、建黑刷
 │   │                 └─ Main::InitSocket()
 │   ├─ 消息循环：WM_DESTROY → PostQuitMessage → OnFinalMessage → delete this
 │   └─ Cleanup()：GlobalManager::Shutdown()
 └─ CoUninitialize()
```

窗口创建（`MainThread.cpp:13`）：`Create(NULL, L"", WS_SYSMENU|WS_POPUP|WS_THICKFRAME|WS_MAXIMIZEBOX|WS_MINIMIZEBOX|WS_CAPTION, WS_EX_APPWINDOW|WS_EX_TOPMOST, false, UiRect(0,0,0,0))`；类名是构造期 `GetRandomStringW(4)`，类样式 `UI_CLASSSTYLE_FRAME|CS_DBLCLKS`；`GetSkinFolder()=="MainWindow"`、`GetSkinFile()=="Main.xml"`。

**释放顺序**（`MainWindow::~MainWindow`）：`_Logger::DetachLogEdit()`（断开日志输入框、清空未显示日志，防止回调访问悬空控件）→ `ScriptRuntime::Shutdown()`（先取消挂起的网络请求并释放 Lua 回调引用）→ 释放确认层与任务投递器 → `cancelFlag->store(true)` → `delete ThreadFetchProcess`（停抓取线程）→ `delete pPageManager` → 释放 `ProcessDescriptionInfo_` 与进程快照 → `HostBridge::Shutdown()`（`Main::UnInit()` + `Main::hWnd=NULL`）→ 还原/删除画刷、`ReleaseDC`。控件树随窗口由 duilib 销毁，`WindowImplBase::OnFinalMessage` 里 `delete this`，故 `new MainWindow` 无需手工释放。

**单实例与保护**：

| 机制 | 位置 | 行为 |
| --- | --- | --- |
| CPL 重复加载守卫 | `Entry.cpp:23-25` | 同进程二次 `CPL_DBLCLK` 直接返回 |
| 静态期清理 | `Bootstrap/InitProtect.cpp` | `#pragma init_seg(compiler)` 的 lambda 调 `KillSBZMjfglzs()`：按"Program Files (x86) 下祖父目录名 4 字符 + 文件名 9 字符"或文件名含 `jfglzs`/`przs` 杀进程，并停用/删除服务 `zmserv` |
| 权限 | `LoadWindow` + `Main.manifest` | 提升 `SeDebugPrivilege`；清单 `requireAdministrator` |
| 防截屏 | `WM_SHOWWINDOW`、`CheckUIAccess` | `SetWindowDisplayAffinityEx(hWnd, Main::DontCapture)`；`EVENT_OBJECT_CREATE/SHOW` 钩子对新 `WS_POPUP` 窗口同样处理并 `PostMessage(WM_SETOWNER)` |

**`--set-system`**：`InitUIAccess` 用 `CommandLineToArgvW` 解析，CPL 分支看 `argv[3]`、EXE 分支看 `argv[0]`，命中则 `PrepareForUIAccess()`。`Main::StartBySystem` 用 `CreateSystemToken` + `CreateProcessWithTokenW` 以 SYSTEM 重启自身并追加 `" --set-system"`。EXE 分支比较的是程序路径，`Main.exe --set-system` 不会命中。

## 7. UI 架构

**WindowImplBase 与系统原生边框**（`MainWindow : public WindowImplBase`，重写 `InitWindow`/`GetSkinFolder`/`GetSkinFile`/`HandleMessage`/`OnNcActivate`/`CreateControl`）。主窗口不再自己处理 `WM_NCCALCSIZE`/`WM_NCHITTEST`/`WM_NCPAINT`：顶层、非分层、带 `WS_THICKFRAME` 的窗口由 `WindowImplBase` 统一按系统原生边框处理（`Utils/WinImplBase.cpp`）：

| 消息 | 处理 |
| --- | --- |
| `WM_NCCALCSIZE` | 非最大化时客户区四边内缩，留出**客户区之外**的非客户区：左右下 7px（≤Win8.1 再 +1px 系统边框）、顶边 1px；返回 0 接管，不交给 `DefWindowProc` 重算 |
| `WM_NCHITTEST` | 落在上面那条非客户区边框（客户区之外）时返回 `HTLEFT`…（四角优先）；客户区内仍走标题栏拖动与控件命中，因此调节区不进入客户区、不抢贴边控件的点击 |
| `WM_NCPAINT` | 不绘制：非客户区由 DWM 画原生阴影，系统负责拖动缩放 |
| `WM_NCACTIVATE` | `MainWindow` 在 `Winver > 9908` 时切换 `_Title` 的 `bkcolor`（`ThemeTransparent14/10`） |
| `WM_SIZE` | 不处理（预览的 letterbox/pillarbox 由 `VideoPlayerControl` 绘制时按视频宽高比计算，见下） |
| `WM_DISPLAYCHANGE` | 屏幕/分辨变化：`ReLoadModifyVideoStreamTargetSize` 重建共享帧，再把新的 `pShareProps` 尺寸 `SetVideoSize` 给预览控件 |
| `WM_ADDPROCESSITEM` | `wParam` = `new std::vector<ProcessInfo>`，UI 线程消费并释放；无人接管也释放 |
| `WM_ONVIDEOFRAME` | 新帧 → `GetControl<VideoPlayerControl>(_VideoPlayerView)->Invalidate()` |
| `WM_ONFETCHDEVICE` | `(ip,this)` 追加设备项；`(this,1)` 扫描结束 |
| `WM_SETOWNER` | WinEvent 钩子为弹窗认领 owner |

客户区就是视觉上的客户区（不包含阴影/调节带）；渲染后端只画客户区，边框带留给 DWM，所以不会出现整圈黑边。分层窗口（菜单/弹窗/阴影窗）不满足 `WindowImplBase` 的原生边框条件，仍保持“客户区铺满整窗 + 自绘阴影”的旧行为。

`WindowImplBase::OnCreate()` 在 `InitWindow()` 之后对这类窗口按 `caption` 高度调用 `DwmExtendFrameIntoClientArea`（`MainWindow` 以前在 `InitWindow` 里自己调 `DwmSetMargin(1,1,32,1)`，现在不需要了；主程序不再保留任何窗口特化代码）。

`Winver = win32::GetWindowsVer()`，`9908` 是 Win8.1 分界；≤Win8.1 时 `InitWindow` 清空 `_Title`/`_TitleBkg` 背景色（此时 `Controls` 尚未登记，直接用 `Find<T>()` 取用）。

**XML 主题**：静态界面全部在 `resources/themes/default/MainWindow/Main.xml`（185 行）——标题栏（`titlebkg`/`title`/最小化/最大化/还原/关闭）、左侧 `VListBox name="Tab"` 三个 `ListContainerElement`（`TAB_SETTING_PAGE`/`TAB_BASICFEATURE_PAGE`/`TAB_HACKFEATURE_PAGE`）、右侧三页的标题栏与内容容器、高级页 `WorkSpace`（设备列表与远程操作按钮）。约定：

* 纵向列表必须 `VListBox`（普通 `ListBox` 拿到空 `Layout`，不会纵向排列）；
* `Main.xml` 里每个 `name` 都在 `CustomDefines.h` 有同名宏，代码里取控件只写宏、不写字面量；改 `name` 必须同步改宏；
* `name` 只用于取控件，`dataid` 承载功能标识（对应 `CustomDefines.h` 的 `FEATURE_*` 宏）；两套宏分节维护，少数同名控件（`hKeyHide`/`hKeyShow`/`WorkSpace`）的控件名宏带类型后缀（`_hKeyHidePanel`/`_hKeyShowPanel`/`_WorkSpaceBox`）；
* `class` 必须是元素的第一个属性——`WindowBuilder::_Parse` 有 `ASSERT`（`WindowBuilder.cpp:380,484`）。

**控件绑定**：`MainWindow` 不再为每个控件留成员，运行期要改属性/取值的控件统一放进 `ControlMap Controls`（Key 为控件名宏）。三个入口职责互不重叠：

| 接口 | 用途 | 说明 |
| --- | --- | --- |
| `Find<T>(Name)` | 绑定期一次性取用 | `FindControl(Name)` + `dynamic_cast`，不登记 |
| `AddControl<T>(Name)` | `InitElements` 登记 | 取控件并校验类型；XML 里没有该控件或类型不符时 `assert` 并返回 `false`（不登记空项） |
| `GetControl<T>(Name)` | 运行期使用 | 查 `Controls`；未登记时 `assert` 并返回 `nullptr` |

`InitElements()` 的顺序：**先登记并校验全部运行期控件** → `new PageManager(GetControl<ListBox>(_Tab))` → 三页 `GetPage(...)`+`AddChild(标题栏, 内容)` → 热键项 `SetDesthKey` → 给 `_ContentSetting`/`_ContentBasic`/`_ContentHacker` 挂 `AttachItemEvent` → 绑普通控件事件 → **先把三页全 `SetVisible(false)`**，再 `SelectPage(StrBasicPage)`、`BasicPage->SelectChildPage(0)`。这是页面可见性的唯一保证。标题栏与内容容器只由 `Page` 持有、不在 `Controls` 里。数据驱动的项仍由代码建：进程项 `AddCustomItem<CustomCheckVBox>`（含"定位进程/结束进程/选择"按钮）、设备项 `new CustomListItem`（用 `SetFlag` 关联 `DeviceInfodata` 索引，见上）；设备列表末尾的"添加设备"项是 XML 声明的 `ITEM_ADDDEVICEITEM`，代码按这个 `name` 判定保留。

**Page / PageManager**（`Pages.h`）：`Page` 只记录 `TabItem` 与 `ChildPage{TitleBar,Content}`、`Visible`、`CurrentChildPage`，**不创建不销毁控件**；`SetVisible(true)` 只显示当前子页，`Visible==false` 时 `SelectChildPage` 只记索引（`Page.cpp:10-15`）。`PageManager` 构造即 `AttachSelect`，`Select()` 遍历 `Pages` 逐个 `SetVisible(Item==SourceItem)` 并同步选项卡 `Selected`——"隐藏其它页面"集中在此。页面 ID 为 `StrSettingPage/StrBasicPage/StrAdvacePage`（`Advace` 为源码既有拼写）。

**复合控件**：`template <class BoxT> class CustomBaseItem : public BoxT, public CustomItem`（`CustomItems.h:132`）。自身就是 duilib 容器，布局/绘制/子控件增删全由 duilib 负责，不再自建子控件列表；构造时用 `if constexpr`+SFINAE traits（`HasAttachSelect/HasAttachUnSelect/HasAttachClick`）自动挂 `OnItemEvent`，因此可点/可选容器与普通容器共用同一套代码。`CustomItem` 只保留 `GetItemType()`、`SetEvent/Dispatch`、`GetFlag/SetFlag`、`GetControl()`。`OnItemEvent` 在没有 `SetEvent` 订阅者时返回 true（不消费事件），否则会把直接 `AttachSelect`/`AttachUnSelect` 到该控件的其它回调截断（`CEventSource` 遇到 false 停止派发）。别名：`CustomBox/CustomVBox/CustomHBox/CustomListBox/CustomButtonVBox/CustomCheckVBox/CustomCheckListBox` 等。

| 标签 | 类 | 专有属性 |
| --- | --- | --- |
| `CustomCommonItem` | `CustomBaseItem<HBox>` 派生 | `titletext`/`titletextid`、`contenttext`/`contenttextid`、`icon` |
| `CustomSwitch` | `CustomCommonItem` | `selected`（`"true"`） |
| `CustomButton` | `CustomCommonItem` | `buttontext`/`buttontextid` |
| `CustomCombo` | `CustomCommonItem` | `itemsid`（空格分）、`items`（`\|` 分）、`cursel` |
| `CustomEdit` | `CustomCommonItem` | `edittext`/`edittextid`、`editwidth`、`inputtype`（`number`/`letter`/`alnum`，其它→`All`）、`caretpos`（转发 `RichEdit`，默认 `2,2`） |
| `CustomhKeyPanel` | `CustomCommonItem` | 继承上表；运行期 `SetDesthKey` 绑定 `CustomhKey` |
| `CustomTitleBar` | `CustomBaseItem<HBox>` | `titletext`/`titletextid`、`backbutton`（`"true"`） |
| `CustomListItem` | `CustomBaseItem<CheckHBox>` | `text`（行文本）；运行期 `DoEdit`/`ApplyEdit`/`RemoveEdit`/`FocusEdit`、`SetCheckIconVisible`/`SetCheckIconStatus`、`SetEnableToolButton`、`SetEditCommitCallback`、`SetDeleteCallback` |
| `VideoPlayer` | `VideoPlayerControl : Control` | 无（`SetVideoDC`/`SetVideoSize`）；画面按视频宽高比在控件内居中，多余部分由控件自身黑底呈现（`CalcDestRect`） |

**`CustomListItem` 的编辑与删除**：两条回调都是 `CtrlEvent`（`std::function<bool(CtrlEventArgs&)>`），事件来源是本组件（`CtrlEventArgs::EventCtrl`）。编辑提交回调 `SetEditCommitCallback`：输入框失去焦点时调用，输入框当前文本放在 `Param1`（`const std::wstring*`），返回 true 写回行文本并销毁输入框，返回 false 丢弃本次编辑、输入框保留（需要时可 `FocusEdit` 取回焦点）；回调为空时沿用“失焦即放弃编辑”。删除回调 `SetDeleteCallback`：点击删除按钮时先调用，返回 false 取消删除（例如确认框取消），回调为空时直接删除本项；回调里若已把本项从父容器移除，本组件不再重复移除。行选择状态（`Selected`/`IsSelected`，`ListItem` class 的 `selectednormalimage`）与内嵌 `CheckIcon` 的复选状态（`SetCheckIconStatus`/`GetCheckIconStatus`）是两个独立状态，不联动。

**`CustomListItem` 的行布局**：自身是 HBox，`Title` 的固定宽度设为 `DUI_LENGTH_STRETCH`（`CustomListItem.cpp:17`），剩余宽度由 HBox 分配；`CheckIcon`/`EditButton`/`DeleteButton` 是 26px 固定宽，它们的显隐变化会自动触发重排。`SetMinWidth` 只是下限钳制（且拒绝负值），不能用它做拉伸，详见 `docs/04-duilib.md` §5.3。

**`CustomListItem` 的行内输入框**：`DoEdit()` 里 `new RichEdit` 并插到 `Title` 的位置。`RichEdit` 的原生窗口是在控件挂进窗口时按 `m_lTwhStyle` 创建的（`RichEdit::DoInit`，`Control/RichEdit.cpp`），所以单行样式 `SetWinStyle(ES_LEFT | ES_AUTOHSCROLL)` **必须在 `AddAt` 之前**调用，否则会按默认的 `ES_MULTILINE` 创建成多行输入框（`SetWinStyle` 只改 `m_lTwhStyle`，不会改动已建好的原生窗口）。

**视频预览的画面摆放**：`VideoPlayerControl::Paint` 先画控件背景（`bkcolor="TextDefault"` 黑底），再用 `CalcDestRect(m_rcItem, videosize, rcDest)` 算出画面矩形；画面保持 `videosize` 的宽高比、在控件内居中，至少铺满控件的一个方向，多余部分就是控件自身的黑边。**目标矩形在每次绘制时按当前控件矩形计算**，所以窗口缩放、列表滚动、分辨率变化都自然正确，不依赖 `WM_SIZE` 算边距（`WM_SIZE` 早于布局，那时 `GetWidth/GetHeight` 还是上一次的尺寸；且用容器 VBox 而不是画面父 HBox 的尺寸，会算出多余的黑框甚至把画面压成 0 尺寸——这正是"全黑/半黑/固定黑框"的来源）。`SetVideoDC`/`SetVideoSize` 变化时会 `Invalidate` 立即重绘。外部解码器只提供 DC：控件先把画面 `StretchBlt` 到自己的私有 32bpp DIB，再通过后端无关的 `IRenderContext::DrawPixels` 上传给当前后端（D3D11 纹理 / GDI+ 位图），因此不再依赖渲染上下文的 DC 或 D3D11 的 DIB 脏区登记。验证程序：`Temp/videopreview/build.cmd`（对 `CalcDestRect` 做用例 + 全量不变量扫描）；`Temp/videopreview/build_present.cmd`。

**设备列表项与数据**：每个显示项是 `CustomListItem`，用 `CustomItem::SetFlag/GetFlag` 关联它在 `DeviceInfodata` 中的索引（位置与索引始终一致，“添加设备”项恒在末尾）。扫描线程在 `OnHostAlive` 里入队数据并确定索引，`WM_ONFETCHDEVICE` 的 `wParam` 带的就是这个索引（不能等 UI 线程处理时再取 `size()-1`：UI 会批量处理消息，那时 `size()` 已经变了）。`MainWindow::HandleAdvanceItemClick_DeviceList(CtrlEventArgs&)` 同时挂在两条回调上，用原始事件类型区分：`kEventKillFocus` → `CheckInputIPValid` 校验并回写 `DeviceInfodata[索引].ipaddr`；`kEventClick` → `DeviceListRemoveItem` 删除数据与显示项并重排后面项的索引。失效/取消返回 false，项与输入框都保留。

**创建链路**：`CreateCustomControl(Tag)`（`CustomItemFactory.cpp:6`）登记 9 个标签，`MainWindow::CreateControl` 只转发。`WindowBuilder::_Parse` 的解析顺序是：内建 `CreateControlByClass` → `GlobalManager::CreateControl`（Startup 传空回调，不生效）→ `WindowBuilder` 回调（`WindowImplBase::OnCreate` 绑定到虚函数 `CreateControl`）→ 仍未命中则 `ASSERT(FALSE)`。**新增可写进 XML 的控件只需在工厂登记一行。**

**事件绑定**：`AttachItemEvent(Box*, CtrlEvent)` 遍历容器给每个 `CustomItem` 挂同一回调（`MainWindow.cpp:37`）；回调收 `CtrlEventArgs{EventFrom, EventCtrl, Msg}`，用 `Ctrl->GetDataID()` 分流；`AsCtrl<T>(args, TypeXxx)`（`UiHelper.h:16`）先比 `ControlType` 再 `dynamic_cast`；`WithSwitch`（`UiHelper.h:28`）取开关值；`AddCustomItem<ItemT>`（`UiHelper.h:42`）建动态项。普通控件用 `AttachClick`/`AttachTextChange`。复合项内部子控件的 `EventArgs` 经 `Dispatch` 冒泡到同一回调。

## 8. Lua 脚本扩展

接口细节、沙箱、确认层、API 扩展点与测试矩阵见 [12-script.md](12-script.md)；本节只保留与 Main 集成相关的部分。

工程编译 Lua 5.5 与 LuaBridge 3.1。脚本层按职责分层，**VM 在主窗口初始化时就绪，但不自动加载任何 `.lua`**；C++ 侧通过 `ScriptRuntime::Get()` 显式载入与调用。

### 8.1 分层

| 文件 | 职责 |
| --- | --- |
| `ScriptTypes.*` | 跨边界值 `ScriptValue`（nil/bool/int/number/UTF-8 string/table）与 `IScriptDispatcher` |
| `ScriptEngine.*` | `lua_State` 生命周期、`EnableScript`/`DisableScript` 入口、沙箱/API 装配、C++→Lua 调用、`EmitEvent`、错误与 traceback、重入保护 |
| `ScriptSandbox.*` | 裁掉 `io/debug/loadfile/dofile` 与 `os` 的危险函数；受限 `require`（只允许脚本根目录、拒绝路径穿越、只收文本 chunk） |
| `ScriptGuard.*` | 高风险操作授权：`(操作类型, 脚本, 规范化目标)` 会话内缓存；无确认界面时一律拒绝 |
| `ScriptApi.*` | `jk` 命名空间与统一注册入口；`print` 重定向到宿主日志 |
| `ScriptApiHost.*` | `jk.host`：宿主能力（进程/注入/功能开关/远程命令/打开视频） |
| `ScriptApiFile.*` | `jk.file.read/write/exists/list`，全部经 `ScriptGuard` |
| `ScriptApiNet.*` | `jk.net.http/cancel`：先授权，再由后台线程执行 HTTP，完成后投递回 UI 线程回调 |
| `ScriptApiEvent.*` | `jk.event.register/unregister`（固定函数） |
| `ScriptEvents.*` | 事件类型表、固定入口事件 `OnEnable/OnDisable`、`[[事件扩展点]]` |
| `ScriptEventBus.*` | 事件订阅、C++ 触发、回调分发 |
| `ScriptEventTemplate.*` | 新增事件类型模板（默认不启用） |
| `ScriptClasses.*` | `jk.Process`（pid/name/path/alive），LuaBridge 类注册示例 |
| `ScriptConfirmOverlay.*` | 主窗口内的模态确认层（`Main.xml` 的浮动层），带“总是允许（本次运行有效）” |
| `ScriptDispatcher.*` | 后台结果投递队列；窗口消息只作唤醒，任务随投递器析构清空 |
| `ScriptRuntime.*` | 组合根：`ScriptGuard` + `ScriptEngine` + 确认界面，提供 `EnableScript/DisableScript/EmitEvent` |
| `App/HostBridge.*` | 原 `UserScriptBridge` 迁出：`Main::Init/UnInit`、按 `StudentMain.exe` 取 PID、打开视频 |

### 8.2 C++ → Lua

```cpp
script::ScriptRuntime& rt = script::ScriptRuntime::Get();
std::string error;

// 业务入口：加载 + 调用固定事件 OnEnable
rt.EnableScript(L"F:\\path\\demo.lua", &error);

std::vector<script::ScriptValue> results;
rt.CallModule("demo", "Tick", {script::ScriptValue(100)}, true, &results, &error);   // function M:Tick(ms)
rt.CallGlobal("GlobalAdd", {script::ScriptValue(1), script::ScriptValue(2)}, &results, &error);

// 触发脚本事件（jk.event.register 订阅的回调）
rt.EmitEvent("message", script::ScriptValue("hello"), {script::ScriptValue(7)}, &error);

// 业务出口：OnDisable + 清理订阅 + 卸载
rt.DisableScript(L"F:\\path\\demo.lua", &error);
```

* `EnableScript(filePath)`：文件主名作为模块名；加载后调用 `OnEnable`（必须存在），失败会回滚加载。
* `DisableScript(filePath)`：调用 `OnDisable`（存在时；失败也继续卸载），清理该脚本的事件订阅，再卸载。
* `OnEnable` / `OnDisable` 是模块表上的点调用函数；`LoadScript`/`UnloadScript` 保留为底层能力。
* 参数支持 nil/bool/整数/浮点/UTF-8 字符串/表（表限 16 层、1024 项）；返回值逐项转换，超过限制报错而不是截断。
* 所有入口都有重入保护：脚本正在执行时，再次 `Load/Call/RunFunction` 返回“脚本引擎正忙”。
* 错误带 `luaL_traceback`，写入 `SCRIPT` 日志标签。

### 8.3 Lua → C++

* `jk.host`：`target_pid()`、`set_target_pid(pid)`、`find_process(name)`、`injected()`、`start_inject()`、`end_inject()`、`set_feature(name, bool)`、`set_pause(bool)`、`paused()`、`set_allow_top(bool)`、`set_dont_capture(bool)`、`set_fullscreen_action(name)`、`open_video(path)`、`send_shutdown(ip, action, content, delay)`（action 为 `shutdown`/`reboot`/`close_window`）、`send_chat/open_url/open_program/lock_input/blackscreen/unlock_blackscreen`、`status()`、`log(msg)`。直接转调 `Main::*`，与 UI 行为同源。
* `jk.file`：`read(path)`、`write(path, data[, append])`、`exists(path)`、`list(dir)`；相对路径基于脚本根目录；读/写上限 16MB，目录列表上限 4096 项（每项 `{name, is_dir}`）；每次外部访问都通过 `ScriptGuard` 询问。
* `jk.net`：`http(opts, callback) -> id | nil, err`，`opts = {url, method, headers = {字符串键值}, body, timeout_ms}`；只允许 http/https；`cancel(id)`；回调 `callback(ok, response)`，`response = {ok, status, reason, body, headers, error}`。
* `jk.Process`：LuaBridge 注册的 C++ 类，`local p = jk.Process(pid); p:pid()/p:name()/p:path()/p:alive()`。
* `jk.event`：`register(eventType, callbackName)` / `unregister(eventType)`；回调是当前模块表上的函数（`function M.OnMessage(message, ...)`），C++ 用 `EmitEvent(eventType, message, args...)` 触发。
* `jk.version`、`print`。

### 8.4 高风险操作确认

1. `ScriptGuard::Authorize(kind, script, target)`：先查会话缓存，未命中调用 `IConfirmSink`。
2. `ScriptConfirmOverlay` 在主窗口内显示浮动层（不新建原生窗口），覆盖整个客户区；`MainWindow` 在确认期间拦截 `WM_CLOSE`，脚本任务队列延后。
3. 用户可选“拒绝 / 同意 / 总是允许（本次运行有效）”；“总是”只写入内存缓存，进程退出即失效。
4. 没有确认界面（如初始化失败）时 `Authorize` 直接拒绝，脚本得到 `nil, err`，不会静默放行。
5. 授权键：文件/目录用 `GetFullPathName` 规范化并转小写；网络用 host（小写）；脚本名参与键，A 脚本的授权不能被 B 脚本复用。

### 8.5 异步网络与线程

* 所有 `ScriptEngine`/`ScriptRuntime` 调用必须在 UI 线程；engine 非线程安全，用重入标志兜底。
* `jk.net.http` 在返回前完成授权，然后把请求交给 `std::thread`；HTTP 响应经 `ScriptDispatcher::PostToMainThread` 投递回 UI 线程，再执行 Lua 回调。
* 挂起请求上限 8；卸载脚本会取消该脚本的请求并释放回调引用；`ScriptRuntime::Shutdown` 先取消全部请求再 `lua_close`，后台线程只持有 `shared_ptr` 的投递器与存活标记，不会触碰已释放的 VM。

### 8.6 接入状态与限制

* 运行时默认脚本根：`<程序目录>\scripts`（可由 `ScriptEngine::Options::scriptRoot` 覆盖）。
* **不会自动加载脚本**；业务入口是 C++ 显式调用 `ScriptRuntime::Get().EnableScript(file)` / `DisableScript(file)`，
  对应脚本固定事件 `OnEnable` / `OnDisable`；`MainWindow` 只在 `InitWindow` 创建运行时。
* 脚本页（原 `UserScriptPage`）没有职责，已删除；当前没有脚本管理 UI。
* `jk.host` 直接调用 `Main::*`，不额外确认；文件/网络之外的高风险动作（远程关机、锁屏等）视为脚本被授予的宿主能力。
* `总是允许` 不落盘；确认层依赖 `Main.xml` 中 `ScriptConfirmLayer` 等控件，缺失时所有文件/网络操作被拒绝。
* HTTP 请求本身不可中断：`jk.net.cancel` 只是让结果被丢弃，后台线程仍会跑到超时/完成。
* 独立验证程序（不依赖 Main/DuiLib/Core）位于 `Temp/ScriptProbe/`，覆盖沙箱、双向调用、受限 require、文件授权缓存/拒绝、`jk.Process`、本地 HTTP 200/OK 与错误处理；`msbuild Temp\ScriptProbe\ScriptProbe.vcxproj /p:Configuration=Release /p:Platform=x64` 后运行 `bin\ScriptProbe.exe`。

### 8.7 测试脚本与验证矩阵

`Run\<Config>_<Platform>\scripts\test.lua` 是分项测试脚本（配套 `lib/helper.lua`），入口：

```lua
M.RunAll(selfPid, filePath, httpUrl) -- 返回 {total, passed, failed, skipped, items}
M.CheckHttp()                        -- HTTP 回调后检查 200/OK
```

C++ 调用方式（窗口显示后）：

```cpp
std::vector<script::ScriptValue> summary;
std::string error;
script::ScriptRuntime::Get().EnableScript(scriptPath, &error);   // 加载 + OnEnable
script::ScriptRuntime::Get().CallModule(
    "test", "RunAll",
    { script::ScriptValue((int64_t)GetCurrentProcessId()),
      script::ScriptValue(std::string("test_out.txt")),
      script::ScriptValue(std::string("http://127.0.0.1:8000/")) },
    false, &summary, &error);
// summary[0] = { total, passed, failed, skipped, items }
script::ScriptRuntime::Get().EmitEvent(
    "message", script::ScriptValue("hello"), { script::ScriptValue(7) }, &error);
script::ScriptRuntime::Get().DisableScript(scriptPath, &error);  // OnDisable + 卸载
```

覆盖与结果（probe + mock 宿主）：

| 范围 | 项数 | 结果 |
| --- | --- | --- |
| `test.lua`：沙箱、命名空间、宿主只读/可逆开关/参数校验、`jk.Process`、`load`/`require`、事件注册/取消、错误、受控文件、异步 HTTP | 76 | 71 通过，0 失败，5 跳过 |
| `ScriptProbe` 自身：引擎装配、`EnableScript/DisableScript`、`EmitEvent`、C++→Lua、受限 `require/load`、文件授权缓存/拒绝、本地 HTTP 200/OK、错误处理、元数据解析、顶层目录过滤、`ThreadTimer::trigger` | 45 | 全部通过 |

跳过项（脚本内显式 SKIP，需要真实环境/人工操作）：

* `start_inject` / `end_inject`：真实注入，需要 `StudentMain.exe`。
* `set_dont_capture`：涉及反截图，按约定不自动调用。
* `open_video`：真实画面替换，需要视频文件。
* `send_*` 成功路径：需要学生端在线；脚本只验证非法参数被拒绝，不发送真实命令。

在 Main 中运行 `test.lua` 时，文件/网络项会弹出确认层，需要人工选择；`TestHostToggles` 会短暂改变窗口置顶/暂停并恢复，应在受控环境运行。生产 `jk.host` 的真实 Core 副作用（注入、远程命令）不在自动验证范围内，需按跳过项人工验证。

### 8.8 脚本元数据与插件列表

* 元数据：脚本最顶部 `--[[ ... --]]` 块内写 `@title 标题` / `@comment 简介`；`@comment` 容忍常见拼写错误
  （`@coment`、`@commet`、`@comments` 等）；值可续写到后续行。解析见 `ScriptMetadata.{h,cpp}`，只读前 16KB；
  标题缺失显示“未命名脚本”，简介缺失显示脚本文件名（含 `.lua`）。
* 列表：`PluginList` 页只列脚本根目录顶层 `*.lua`（`ScriptCatalog.{h,cpp}`，不递归；`lib/helper.lua` 不会出现）。
  每项是 `CustomSwitch`（`DataID = PluginListItem`），标题/内容标签显示元数据；开关打开调用
  `ScriptRuntime::EnableScript`（`OnEnable`），关闭调用 `DisableScript`（`OnDisable`），失败时按引擎实际状态回写
  开关并弹错误框。`MainWindow::HandleSettingItemClick_ScriptList` 是项的事件回调。
* 实时更新：`InitWindow` 启动 1 秒 `WM_TIMER`（id `0x5343`），仅在插件列表页可见时调用 `RefreshScriptList`；
  按文件名对比新增/删除，按 `FILETIME/大小` 判断是否重读元数据并更新标签；已启用脚本被删除时先 `DisableScript`
  再移除项。`ScriptListRefreshing`、`ScriptOperationInProgress` 与确认层状态共同防止刷新/启停嵌套。
* 开关状态以 `ScriptRuntime::IsScriptEnabled(file)` 为准，可反映外部 C++ 启用/禁用后的变化。
* 搜索：`EDIT_SEARCHPLUGINBOX`（RichEdit）文本变化更新 `SearchPlugin` 并重置 250ms 防抖（`WM_TIMER` id `0x5345`），
  防抖后按标题/简介/文件名过滤列表；不匹配项仅隐藏，不清索引、不禁用脚本。进程选择页的 `_SearchProcessBox`
  文本变化同样重置 250ms 防抖（id `0x5344`），到期调用 `ThreadFetchProcess->trigger()` 立即刷新进程列表。

## 9. 资源与打包

| Main.rc | ID | 说明 |
| --- | --- | --- |
| `1 24 "Main.manifest"` | 1 | 因 `GenerateManifest=false`，这是镜像唯一清单；`requireAdministrator`、`longPathAware`、支持 Win7–11 |
| `IDI_ICON ICON "icon.ico"` | 100 | `InitIcon` 用 `LoadIconW(g_hInstance, MAKEINTRESOURCE(IDI_ICON))` |
| `IDR_ZIP_DATA ZIP "res.zip"` | 101 | **当前无代码加载**（见 12 节第 5 条） |
| `IDR_THEME THEME "Style.zip"` | 102 | `MainThread::Init` 的唯一 ZIP 来源 |
| `IDR_VERSION VERSIONINFO` | 1 | 版本 `2.0.0.0`，`ProductName=DzjsTools` |

```text
resources/lang/** ┐
resources/themes/default/** ├─ 7z a -tzip Style.zip lang themes → resources/Style.zip
                            ┘   （PreBuild，8 配置都执行）
Main.rc ── IDR_THEME ──► Style.zip 嵌入 Main.exe/Main.dll
   └─ OpenResZip(IDR_THEME,"THEME","",g_hInstance) → Startup 资源根 "themes\default"
        ├─ themes\default\MainWindow\Main.xml
        ├─ themes\default\global.xml
        └─ themes\default\public\**（png/gif 等）
MainThread ── GetZipData(L"lang/zh_CN.ini") → LoadStringTable
```

当前 `Style.zip`（53 文件/19 目录，72 KB）：`lang\{en_US.ini, zh_CN.ini, "zh_CN - 副本.ini"}` + `themes\default\{global.xml, MainWindow\Main.xml, public\**}`，**没有** `lang\gdstrings.ini`。而 `GlobalManager::Startup` 的默认语言文件名是 `gdstrings.ini`（`GlobalManager.cpp:92`），故 Startup 内的语言加载不生效，真正生效的是 `MainThread` 的显式调用；语言因此硬编码 `zh_CN`，`en_US.ini` 打包但不可切换。

## 10. 依赖关系

| 依赖 | 形式 | 用途 |
| --- | --- | --- |
| `UILib/Duilib`（`DuiLib.lib`） | 工程引用 + 库 | `WindowImplBase`、`Box/VBox/ListBox`、`WindowBuilder`、`GlobalManager`、`MutiLanSupport` |
| `UILib/ui_components` | 工程引用 + 库 | 复合 UI 组件（`ListContainerElement` 等） |
| `UILib/third_party/cef_wrapper` | 工程引用 | 仅 Release/Cpl_Release 链接 `libcef_dll_wrapper.lib`、`nim_libcef.lib` |
| `Base`（`base(_d).lib`） | 库 | `FrameworkThread`、`MessageLoop`、字符串/文件/进程/图形/网络工具 |
| `Core`（`Core.lib`） | 库 | `Main::*`：共享内存、UDP、注入、快捷键、远程命令、画面替换 |
| `Media`（`Media.lib`） | 库 | `FFPlayer`（公共头不暴露 FFmpeg 类型） |
| `libInjecter` | 库 | 远程内存 / DLL 注入 |
| `logger/LiteLog.hpp` | 仅头 | `_Logger::InitLogger`、`LOG_WARN` |
| FFmpeg、zlib、dsound | 库 | 解码/缩放/重采样、ZIP 读取、音频 |
| Lua 5.5 + LuaBridge 3.1 | 源码/头 | 见第 8 节（VM 与双向调用） |
| Base 文件/HTTP 工具 | 库（已含在 `base.lib`） | `nbase::ReadFileToString`/`WriteFile`/`FileHandle`、`nbase::HttpConnection`（脚本文件与网络 API 复用，不另造轮子） |

包含根：`$(ProjectDir)src;$(ProjectDir)third_party;.\;..\;..\UILib`，对应 `"Pages/Pages.h"`、`"lua/lua.hpp"`、`"resources/resource.h"`、`"Core/main/main.h"`、`"Duilib/UIlib.h"` 五种前缀。

## 11. 构建与部署

**构建**：`msbuild Main.vcxproj /p:Configuration=Cpl_Release /p:Platform=x64`（先决：`resources/Style.zip` 存在、`..\Lib\$(Platform)[_d]\` 下有所需 `.lib`）。产物写入 `Run\<Configuration>_<Platform>\`，中间文件与 `.cod` 在 `Temp\Main\`。

**部署**（以 `Run\Release_x64\` 为例）：`Main.exe`（或 `Main.dll`）+ `avcodec-61/avformat-61/avutil-59/swscale-8/swresample-5` + `libwebp/libwebpdecoder/libwebpdemux/libwebpmux/libsharpyuv` + `zlib1.dll`（Debug 为 `zlibd1.dll`）。`avfilter-10.dll` 是否必需取决于实际导入表（源码未调用 avfilter）。主题、语言包、图标都在 PE 内（`IDR_THEME`/`IDI_ICON`），**不需要**外部 `themes/` 目录。

`cpltest/Main.cpp` 是 CPL 的调试宿主：`LoadLibraryW("Main.dll")` + `GetProcAddress("CPlApplet")` + 以 `uMsg=5`（`CPL_DBLCLK`）调用，等价双击控制面板项。

**上传**：PostBuild 调 `$(SolutionDir)upload.exe $(Configuration)_$(Platform)`，读取仓库根 `config.txt`——按配置名拼出 `local_<Cfg>_<Plat>`/`dest_*`/`file_*` 三组键，把文件列表（FFmpeg DLL、libwebp、`Main.exe` 等）上传到 `server=192.168.3.133` 对应目录。

## 12. 注意事项与已知限制

**与 README 的差异 / README 未覆盖**

| # | README 说法 | 代码实际 |
| --- | --- | --- |
| 1 | `Bootstrap/InitZIPRes.cpp` 静态期写入 `g_hInstance` | 该文件**不存在**；`AppGlobal.cpp:5` 直接 `HINSTANCE g_hInstance = (HINSTANCE)&__ImageBase;`。工程中对应的 `<ClCompile>` 条目已移除，README 仍保留旧描述 |
| 2 | Script 提供"Lua 脚本扩展（VM、桥接、页面）" | 已重构为 `Script/*` 分层：VM/沙箱/授权/API/确认层齐全，但默认不加载任何脚本，也没有脚本管理页面；C++ 通过 `ScriptRuntime::Get().LoadScript(...)` 显式接入 |
| 3 | 预生成事件会重新生成 `Style.zip` | 正确；但 `7z a` 只追加/更新，zip 里残留已删除的 `lang\zh_CN - 副本.ini` |
| 4 | （未提）上传失败不影响构建 | PostBuild 无错误处理，`upload.exe` 非 0 会让 MSBuild 以 `MSB3073` 失败（除非它恒返回 0） |
| 5 | RC 嵌入 `res.zip`（`IDR_ZIP_DATA`） | 确在 `Main.rc:13` 嵌入，但无任何 `OpenResZip(IDR_ZIP_DATA,…)` → 死资源，只增体积 |
| 6 | 目录树列 `Main_EnableXPStyle.manifest` | 仅在工程 `None` 项中，`.rc` 与链接器都未引用 |
| 7 | `MainWindow::CreateControl` 交给 `WindowBuilder` | 实际先查内建 → `GlobalManager::CreateControl`（空回调）→ builder 回调（绑定到 `MainWindow::CreateControl`）；README 是简化 |
| 8 | （未提）语言加载 | `Startup` 找不存在的 `lang\gdstrings.ini`，实际由 `MainThread` 加载 `lang/zh_CN.ini`，不可切换 |

README 的复合控件表格、页面可见性、"纵向列表必须 `VListBox`"、"控件由 duilib 销毁"等描述与代码一致，已逐项核对。

**构建风险**

* 8 配置共用 `IntDir=..\Temp\Main\`：`obj`/`tlog`/`.cod` 同目录，交替配置构建会互相覆盖。
* Debug/Cpl_Debug 不链接 `CommCtrlBoxes.lib`、`nim_libcef.lib`、`libcef_dll_wrapper.lib`，Release/Cpl_Release 才链接；用到 CEF/CommCtrlBoxes 符号时 Debug 会先炸在链接期。
* 本工作区 `Lib\x64\CommCtrlBoxes.lib` 已存在（2026-12-08 生成）；`Debug|x64` 的 `Build` 与 `Release|x64` 的 `ClCompile` 已验证通过。Release/Cpl_Release 的完整链接未在本次验证中重跑，构建前仍应确认 `Lib\$(Platform)` 下各 `.lib` 齐全。
* `AdvancedVectorExtensions` 要求 CPU 支持 AVX；静态 CRT 故部署不需 VC 运行库；所有配置定义 `_CONSOLE` 但 `SubSystem=Windows`，只有 `_DEBUG` 才 `ShowConsole()`。
* `Cpl_Debug|Win32` 把 `_CPL_MODE` 写在 `%(PreprocessorDefinitions)` 之前、x64 写在之后，效果相同，属笔误级不一致。
* `config.txt` 的 `local_*` 指向 `F:\proj\JK2\Run\...`（与本工作区不符），且 `file_Cpl_*` 写的是 `Main.exe`，CPL 配置会漏传 `Main.dll`。

**代码层限制**

* `InitDefaultSettings()` 在 `InitElements()` 之前执行，此时 `Controls` 还空着，所以它用 `Find<CustomhKeyPanel>(_hKeyShowPanel)` 直接取控件（不用 `GetControl`）。
* "定位进程/结束进程/选择"与 `L"无"` 均为硬编码中文，未走 `textid`。
* `FilterDevices()` 用 `SearchProc_mtx` 而非 `SearchDevice_mtx` 加锁，与写入方语义不一致。
* `~MainWindow` 在 `SelectObject` 返回值不等于 `hBrush` 时 `assert(0)` 后直接 `return`，跳过 `ReleaseDC`。
* `CPL_NEWINQUIRE` 用系统图标 `IDC_ICON`，与程序图标 `IDI_ICON` 不一致。
* 脚本层只在 UI 线程执行；`ScriptEngine`/`ScriptRuntime` 没有线程锁，跨线程调用会触发重入保护或数据竞争。
* 确认层是 `Main.xml` 里的浮动控件，控件缺失时 `ScriptConfirmOverlay::IsAvailable()` 为 false，所有文件/网络操作被拒绝；修改 `Main.xml` 的 `ScriptConfirm*` 名字必须同步 `Common/CustomDefines.h` 的宏。
* `jk.net.cancel` 只丢弃结果，不能中断已发出的 HTTP 请求；后台线程数量上限 8。
* “总是允许”只在内存里，退出即失效；没有持久化权限文件。
* `jk.host` 与 UI 共享 `Main::*` 全局状态，脚本调用改变的是当前运行时的真实功能开关；不额外弹确认。

## 13. 参考文件清单

| 文件 | 关注点 |
| --- | --- |
| `Main/Main.vcxproj`、`Main.def` | 8 配置、`OutDir`/`IntDir`、宏、链接库、DelayLoad、事件；导出 |
| `Main/src/Entry.cpp` | `LoadWindow`、`wWinMain`、`CPlApplet`、`DllMain` |
| `Main/src/App/MainThread.cpp`、`MainWindow.{h,cpp}` | 初始化顺序、消息处理、`InitElements`、各 `Handle*Click` |
| `Main/src/Bootstrap/{AppGlobal.cpp,InitProtect.cpp}` | `g_hInstance`、静态期 `KillSBZMjfglzs()` |
| `Main/src/Common/{CustomDefines.h,UiHelper.h,CheckUIAccess.cpp,Logger.cpp,Console.cpp}` | 控件名/`dataid` 宏、事件模板、UIAccess、日志、控制台 |
| `Main/src/Controls/{CustomItems.h,CustomItemFactory.cpp,CustomVideoPlayer.*}` | 复合项契约、标签工厂、画面控件 |
| `Main/src/Pages/{Pages.h,Page.cpp,PageManager.cpp}` | 页面可见性规则 |
| `Main/src/Script/*` | 脚本运行时（第 8 节）：`ScriptEngine`、`ScriptSandbox`、`ScriptGuard`、`ScriptApi*`、`ScriptClasses`、`ScriptConfirmOverlay`、`ScriptDispatcher`、`ScriptRuntime`、`ScriptTypes` |
| `Main/src/App/HostBridge.*`、`Main/src/Common/Localization.h` | 宿主能力门面、`_TT` 宏 |
| `Main/resources/{Main.rc,resource.h,Main.manifest}`、`themes/default/MainWindow/Main.xml` | 嵌入资源、清单、静态界面（含脚本确认层） |
| `Temp/ScriptProbe/` | 不依赖 Main/DuiLib/Core 的脚本层验证程序（沙箱、双向调用、文件/HTTP） |
| `Main/README.md` | 工程自述（差异见 12 节） |
| `config.txt`、`cpltest/Main.cpp` | 上传清单、CPL 调试宿主 |
| `UILib/Duilib/Core/{WindowBuilder.cpp,GlobalManager.cpp}`、`Utils/WinImplBase.cpp` | 标签解析顺序、ZIP/语言加载、`delete this` |
| `Base/thread/framework_thread.cpp`、`Core/main/{main.cpp,ControleeCleanup.cpp}` | `Init→loop→Cleanup`、`Main::*`、静态期清理 |

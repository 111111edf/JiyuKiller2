# UILib/ui_components：DuiLib 扩展控件库

`UILib/ui_components` 是静态库工程 `ui_components.vcxproj`（GUID `{0149BA6E-3C0A-426D-AA0A-0B9EC7742F19}`），把建立在 DuiLib（`ui::`）与 base（`nbase::`）之上的通用界面能力收拢为可复用组件：窗口管理、模态/文件对话框、消息框与 Toast、弹出层、菜单、增强 Combo、表格、Shell 文件列表，以及 CEF / mini_blink 两种 Web 控件。C++ 命名空间统一为 `nim_comp`（`grid` 例外，见 §4）。库本身不含应用入口与主题资源，皮肤由宿主主题提供。本文以源码和 `.vcxproj` 为准，README 与代码不一致处集中在 §9。

## 1. 定位与职责

- **只做“控件 + 窗口”，不做业务**：不处理配置、网络、进程逻辑，接口形态都是“给一个 HWND 或 `ui::Window*`，还你一个能用的控件/窗口”。
- **复用 DuiLib 生命周期**：控件派生 `ui::Control`/`ui::Box`/`ui::WindowImplBase`，靠 `DoInit`/`SetWindow`/`SetPos`/`Paint` 挂接；要抢窗口消息时实现 `ui::IUIMessageFilter`。
- **两套 Web 内核并存**：`cef_control`（CEF 109 离屏 + 有窗模式）与 `mini_blink_control`（miniblink），都靠宏/动态加载接线，实际可用性由宿主决定（§3.1、§9）。
- **没有集中注册表**：不提供类工厂，控件只能靠“窗口的 `CreateControl` 回调 + 代码创建”实例化（§6）。

## 2. 在系统中的位置

```
机房工具箱2.0.sln / .Build.sln
├─ Main                     EXE，输出 Run\<Config>_<Platform>\Main.exe
├─ Core / Media / libInjecter / Hook     与本库无直接关系
├─ UILib\Duilib             DuiLib.lib        ui::     控件/窗口/渲染框架
├─ Base                     base.lib/base_d.lib nbase:: 线程/回调/单例
├─ UILib\third_party\cef_wrapper\libcef_dll_wrapper.vcxproj    CEF C++ 封装（静态库）
└─ UILib\ui_components      ui_components.lib  nim_comp:: ← 本文
        ▲ Main.vcxproj:656 用 <ProjectReference> 引用；解决方案里 DuiLib.vcxproj 反而声明了
          对本工程的构建依赖（只影响构建顺序，两者之间没有链接关系）
```

`ui_components` 目前是 Main 的“备选组件库”：Main 链接了 `ui_components.lib`/`ui_components_d.lib`（`Main\Main.vcxproj` 各配置的 `AdditionalDependencies`，Debug 用 `_d`），但 Main 源码里没有任何 `#include` 指向本库头文件，`CreateCustomControl` 也没注册 `nim_comp` 控件（§6）。结果是库被编译、被链接，**却没有任何目标文件被链接器抽出**——`Run\Debug_Win32` 与 `Run\Debug_x64` 的 `Main.exe` 里都检索不到 `FileListBox`/`CefControl`/`Toast` 字符串。这解释了为什么 §3.1、§9.3 的隐患至今没暴露。

## 3. 构建属性

| 项 | 值 | 依据 |
| --- | --- | --- |
| 工程 / 类型 | `ui_components.vcxproj`，`StaticLibrary` | vcxproj:41/47/54/60 |
| 配置 | Debug/Release × Win32/x64（解决方案的 `Cpl_*` 映射到 Debug/Release） | vcxproj:4-19 |
| 平台工具集 | `v143`；`VCToolsVersion` 条件固定为 `14.44.35207`（该版本带 `atlmfc` ATL 头，默认 14.42.34433 没有） | vcxproj:37-39 |
| 字符集 / SDK | `Unicode`；`10.0.22621.0` | vcxproj:44/26 |
| 预处理器宏 | `SUPPORT_CEF;_DEBUG;_LIB`（Debug）、`SUPPORT_CEF;NDEBUG;_LIB`（Release），Win32 另有 `WIN32` | vcxproj:112/137/164/192 |
| 编译选项 | `/std:c++17`、`ConformanceMode=false`（`/permissive`）、`/utf-8`、`/W3`、`/sdl`、`/arch:AVX` | vcxproj:107-119 |
| 预编译头 | `stdafx.h`（`Use`），`stdafx.cpp` 负责 `Create` | vcxproj:108、301-306 |
| CRT | Debug `MultiThreadedDebug`(/MTd)；Release 已统一为 `MultiThreaded`(/MT) | vcxproj:115/140/167/195 |
| 输出 | Debug `Lib\<Platform>_d\ui_components_d.lib`；Release `Lib\<Platform>\ui_components.lib` | vcxproj:84-105 |
| 中间目录 | `$(SolutionDir)Temp\ui_components\<Config>_<Platform>\` | vcxproj:86 |
| include 目录 | `.\`；`..\`（=UILib，供 `duilib/UIlib.h`）；`..\third_party\cef_wrapper\`（供 `include/cef_*.h`）；`..\..\`（=仓库根，供 `base/base.h`） | vcxproj:114 |
| 库管理器 | 只设 `AdditionalLibraryDirectories`，**没有** `AdditionalDependencies`；`/IGNORE:4006,4221` | vcxproj:126-129 |
| Release 额外 | `WholeProgramOptimization=true`（/GL） | vcxproj:50 |

输出位置有两种形态，仓库里都能看到：从解决方案构建时 `SolutionDir`=仓库根 → `<repo>\Lib\<Platform>[_d]\`；单独打开 `.vcxproj` 构建时 `SolutionDir` 退化为工程目录 → `UILib\ui_components\Lib\<Platform>[_d]\`。Main 用 `..\Lib\$(Platform)[_d]` 找库，因此**给 Main 用的是前者**。

### 3.1 `SUPPORT_CEF` 与 CEF 链接契约

四个配置都定义 `SUPPORT_CEF`，但它只是“空实现开关”，不是编译裁剪：`cef_manager.cpp` 的 `CheckCefRuntime`/`CheckCefIpcSupport`/`Initialize`/`UnInitialize` 在 `#if !defined(SUPPORT_CEF)` 分支里直接 `return`，`cef_control_base_ui.cpp:15` 只多一句 `ASSERT(FALSE && L"要使用Cef功能请开启SUPPORT_CEF宏")`；这些函数后面的代码仍然使用 `CefInitialize`/`CefShutdown`/`CefExecuteProcess`。**无论宏是否定义，`cef_control/*` 的编译单元都会编入 .lib 并留下 CEF 符号引用。**

链接契约（`UILib\third_party\cef_wrapper\README.md:55-63`，与工程设置一致）：

1. MSBuild 的 `Lib` 任务不会把导入库合并进静态库，`ui_components.lib` 自身没有任何 CEF 依赖声明；
2. 启用 CEF 的**最终 EXE** 必须自己链接 `Lib\<Platform>\libcef_dll_wrapper.lib`（C++ API 实现）+ CEF 导入库（README 写 `cef_wrapper\bin\<debug|release>\<win32|x64>\libcef.lib`，本仓库实际用 `Lib\<Platform>\nim_libcef.lib`，见 §9.2）；
3. 运行期把 `libcef.dll`、`chrome_elf.dll`、`*.pak`、`icudtl.dat`、`locales\` 放到 EXE 同目录（`deploy_runtime.ps1` 负责）；
4. 宿主入口最早期先 `CefExecuteProcess`（子进程模式），再 `CefManager::Initialize`。

## 4. 目录结构与子模块一览

```
ui_components/
├─ ui_components.h / ui_cef_control.h / public_define.h / stdafx.{h,cpp}
├─ cef_control/ · mini_blink_control/     两套 Web 控件（各自 app|handler|control 分层）
├─ comboex/ · menu/ · grid/ · filelist/ · popover/ · modal_wnd/ · msgbox/ · shadow_wnd/ · toast/
└─ windows_manager/                       窗口注册表与窗体基类
```

| 模块 | 作用 | 关键类 |
| --- | --- | --- |
| `cef_control` | CEF 浏览器封装：离屏控件、有窗控件、JS↔C++ 桥、进程与消息循环管理、OSR 拖放 | `CefControl`、`CefNativeControl`、`CefControlBase`、`BrowserHandler`、`CefManager`、`CefMessageLoopDispatcher`、`ClientApp`、`CefJSBridge`、`CefJSHandler`、`MemoryDC` |
| `mini_blink_control` | miniblink 内核控件（另一条 Web 渲染路径） | `WebViewBase`、`WkeWebView`、`WkeWebNative`、`WkeMemoryDC` |
| `comboex` | 增强下拉框：多选勾选、输入过滤、带阴影弹出窗 | `CheckCombo`、`FilterCombo`、`FilterListBox`、`ShadowCombo`、`CCheckComboWnd`/`CFilterComboWnd`/`CShadowComboWnd` |
| `filelist` | 基于 Shell `IExplorerBrowser` 的文件列表框（COM 封装 + 控件两层） | `FileListBrowser`、`FileListObserver`、`FileListBox` |
| `grid` | 表格（固定行列、可编辑、可导入 Excel；命名空间 `ui`） | `ui::Grid`、`GridBody`、`GridItem`、`GridHeaderItem`、`GridRow`、`GridSelRange` |
| `menu` | 右键/弹出菜单，支持子菜单与关闭通知 | `CMenuWnd`、`CMenuElementUI`、`ContextMenuObserver/Receiver` |
| `modal_wnd` | 模态抽象 + 独立线程跑模态 + 文件/文件夹对话框 | `ModalWndBase`、`AsyncModalRunner`、`AsyncModalRunnerManager`、`CFileDialogEx` |
| `msgbox` | 简易确认框（确定/取消回调、支持字符串资源 ID） | `MsgBox`、`ShowMsgBox()`、`MsgBoxRet` |
| `popover` | 统一弹出层：气泡、Tooltip、Alert、Notification | `PopoverLayer`、`Popover`、`PopoverHeader/Body/Footer/Arrow/Root`、`PopoverHolderLayer`、`NotificationHolderLayer`、`Notification`、`AlertFooter`、`TooltipBody` |
| `shadow_wnd` | 给无 `WS_EX_LAYERED` 的窗口附加一层带阴影的伴随窗口 | `ShadowWnd`、`ShadowWndBase` |
| `toast` | 屏幕/父窗口中部的轻提示，定时自动关闭 | `Toast` |
| `windows_manager` | 窗口注册表（类名 + id）+ 所有窗体的基类 | `WindowsManager`、`WindowEx` |

## 5. 关键控件与使用方式

### 5.1 cef_control：四层结构

层级与 README 一致，另有 `util/` 与 `handler/drag/` 两个细分子目录：

```
app/      ClientApp（CefApp + Browser/RenderProcessHandler）、CefJSBridge（JS↔C++ 双向调用）、
          CefJSHandler（CefV8Handler）、ipc_string_define
handler/  BrowserHandler（CefClient 及各 Handler，事件统一回调 HandlerDelegate）
          drag/  DropTargetWin / DataObjectWin / BytesWriteHandler（OSR 拖放，依赖 ATL）
control/  CefControlBase（导航、JS 注册/调用、19 个 Attach* 事件回调）
          CefControl（离屏渲染 + 输入转发）、CefNativeControl（有窗模式）
manager/  CefManager（初始化/销毁、消息派发、浏览器计数、DropTarget 表）、CefMessageLoopDispatcher
util/     MemoryDC、AutoUnregister / UnregistedCallbackList、util.h
```

- `CefControl` 同时是 `ui::Control` 与 `ui::IUIMessageFilter`；`Init()` 里 `m_pWindow->AddMessageFilter(this)`，输入在 `cef_control_ui.cpp` 的 `MessageHandler` 中按 `WM_*` 分发（鼠标、键盘、`WM_TOUCH`、`WM_POINTER*`）。
- `Init()` **不创建浏览器**：XML 挂载阶段控件尺寸是 0×0，CEF 109 在 0×0 视图上创建浏览器会触发 CHECK 直接退出；浏览器推迟到 `SetPos()` 拿到非空尺寸后由 `ReCreateBrowser()`（`SetAsWindowless`）创建。
- `OnPaint` 把 BGRA 位图 `memcpy` 进 `MemoryDC`（`dc_cef_`，popup 用 `dc_cef_popup_`）再 `Invalidate()`，由控件 `Paint` 贴屏。
- `CefNativeControl` 走有窗模式，`cef_native_control.cpp:32` 断言宿主不能是 `WS_EX_LAYERED`，并给宿主追加 `WS_CLIPSIBLINGS|WS_CLIPCHILDREN`。

```cpp
// 进程级：入口早期初始化（子进程会在此返回 false，应直接退出）
CefSettings settings;
if (!nim_comp::CefManager::GetInstance()->CheckCefRuntime()) { /* 提示缺少 libcef.dll */ }
nim_comp::CefManager::GetInstance()->Initialize(app_data_dir, settings, /*is_enable_offset_render=*/true);
nim_comp::CefManager::GetInstance()->UnInitialize();   // 退出前

// 控件级：代码创建，或由窗口的 CreateControl 按标签返回
auto* cef = new nim_comp::CefControl;
cef->SetFixedWidth(800); cef->SetFixedHeight(600);
box->Add(cef);                                          // 进入布局后才 SetPos → 创建浏览器
cef->AttachTitleChange([](const std::wstring& t) { /* ... */ });
cef->LoadURL(L"https://example.com/");
cef->RegisterCppFunc(L"save", [](const std::string& params, nim_comp::ReportResultFunction cb) {
    cb(false, R"({"ok":true})"); });
```

`CefManager::Initialize` 内部先跑 `CefExecuteProcess`：返回 `false` 既可能是子进程退出，也可能是 `CefInitialize` 失败，调用方无法区分，只能按“结束程序”处理。

### 5.2 filelist：COM 层 + 控件层

```
file_list_browser.{h,cpp}  FileListBrowser / FileListObserver：封装 IExplorerBrowser，不依赖 duilib，
                           负责创建、导航、视图配置、选中项查询
file_list_box.{h,cpp}      FileListBox：ui::Control + ui::IUIMessageFilter，只把浏览器绑定到控件
                           生命周期（窗口句柄/位置/可见性/禁用/销毁时机）
```

`DoInit()` 里创建浏览器，`SetPos`/`SetVisible_`/`SetInternVisible`/`SetEnabled` 只做转发；宿主 `WM_DESTROY` 时通过消息过滤器**抢先**调 `IExplorerBrowser::Destroy()`（窗口销毁后再 Destroy 会阻塞消息循环），宿主已失效时退化为 `Unadvise + Release`；换宿主窗口会重建浏览器，只恢复目录，不保留选中项与滚动位置。

```xml
<FileListBox name="files" folder="D:\logs" viewmode="details"
             flags="showselalways,fullrowselect" options="noborder"/>
```

```cpp
// 必须在窗口的 CreateControl 回调里按标签注册（Main 当前没有注册）
ui::Control* MainWindow::CreateControl(const std::wstring& cls) {
  if (cls == L"FileListBox") return new nim_comp::FileListBox;
  return CreateCustomControl(cls);
}
auto* files = new nim_comp::FileListBox;
files->SetAttribute(L"folder", L"D:\\logs");        // 创建前设置会记入待导航路径
files->GetBrowser().NavigateToPath(L"D:\\other");
std::vector<std::wstring> sel = files->GetBrowser().GetSelectedPaths();
```

### 5.3 窗口族：windows_manager / shadow / toast / modal / msgbox / popover

```
WindowsManager（单例，类名→id→WindowEx* 的表）
  └─ WindowEx（ui::WindowImplBase 派生；Create 时自注册，WM_DESTROY 时反注册）
       ├─ ShadowWndBase ── 内部 new ShadowWnd 并 AddMessageFilter(shadow_wnd_)
       │      └─ ShadowWnd：独立顶层窗 WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW，在
       │         主窗 WM_MOVE/WM_PAINT/WM_ACTIVATE 时同步位置（被 EnableWindow(FALSE)，只画阴影）
       ├─ Toast    ShowToast(content, duration=0, parent=NULL)：居中、ESC/双击关闭，
       │           duration>0 时 PostDelayedTask(kThreadUI) 定时 Close
       ├─ MsgBox   ShowMsgBox(hwnd, cb, content="", content_is_id=true, title="STRING_TIPS", …,
       │           yes="STRING_OK", …)；皮肤 msgbox/msgbox.xml 或 msgbox.zip
       └─ CMenuWnd Init(xml, skin_type, point, popup_pos, no_focus, owner) + Show()

modal_wnd（不继承 WindowEx）：ModalWndBase（纯接口 SyncShowModal）之下
  ├─ AsyncDoModal(dlg)：新起 nbase::Thread 跑模态，所有权转移；退出前 CancelAllAsyncModalDialogs()
  └─ CFileDialogEx：包装 OPENFILENAME，Aync*（原文拼写）开/存/选目录，回调 (BOOL, wstring)

popover（挂在某窗口的控件树上，不是独立“窗口类”）：PopoverLayer 是 ui::Box + ui::IUIMessageFilter，
  必须挂 root 最上层；DoInit() 建 HolderLayer（Notification 每锚点一层 / Popover / Alert）；
  静态工厂 CreatePopover / CreateAlert / CreateNotification / CreateToolltip（原文拼写）；
  PopoverRoot、PopoverHolderLayer 关闭 DelayedDestroy（依赖 AttachLastEvent）
```

```cpp
nim_comp::Toast::ShowToast(L"已保存", 2000, m_hWnd);
nim_comp::ShowMsgBox(m_hWnd, [](nim_comp::MsgBoxRet r) { /* MB_YES / MB_NO */ });
nim_comp::WindowsManager::SingletonShow<MyWindow>(L"唯一id");   // 已存在则 ActiveWindow
auto* layer = new nim_comp::PopoverLayer;                       // 放到 root 最上层
m_pRoot->Add(layer);
auto* pop = nim_comp::PopoverLayer::CreateAlert(btn, L"确认", L"要删除吗？");
layer->ShowAlert(pop);
```

## 6. 与 DuiLib 的集成

DuiLib 只有一个全局创建回调，由 `GlobalManager::Startup` 注入：

```cpp
// Main/src/App/MainThread.cpp:9
ui::GlobalManager::Startup(L"", CreateControlCallback(), false);
// Main/src/App/MainWindow.cpp:99 → Main/src/Controls/CustomItemFactory.cpp:6-16（只识别 Custom* 与 VideoPlayer）
Control* MainWindow::CreateControl(const std::wstring& pstrClass) { return CreateCustomControl(pstrClass); }
```

- 要用 `FileListBox`（`GetType()` 返回 `L"FileListBox"`），必须在 `CreateCustomControl` 之前按标签返回实例；`Popover` 系列、`Toast`、`MsgBox`、`CMenuWnd`、`CFileDialogEx` 都**由代码创建**（`PopoverRoot`/`PopoverLayer` 的 `GetType()` 只是内部类型标识）。
- `CefControl`/`CefNativeControl` 没有重写 `GetType()`，不能指望按标签被自动识别，只能在 `CreateControl` 里显式 `return new nim_comp::CefControl`，或纯代码 `Add()` 进布局。

消息过滤是同一套机制（`UILib\Duilib\Core\Window.h:40/586/593`）：

| 场景 | 实现 | 注册点 |
| --- | --- | --- |
| 控件要窗口消息（CEF/Web/FileList/Popover 层） | `class X : public ui::IUIMessageFilter` + `MessageHandler` | `m_pWindow->AddMessageFilter(this)`，析构/换窗口时 `RemoveMessageFilter` |
| 伴随窗口跟随主窗 | `ShadowWnd` 实现 `MessageHandler` | `ShadowWndBase` 构造函数 `AddMessageFilter(shadow_wnd_)` |
| 窗体级 pre-message | `WindowEx` 自身 | `WindowsManager::RegisterWindow` 里的 `ui::GlobalManager::AddPreMessage(wnd)`，反注册时 `RemovePreMessage` |

资源/皮肤：窗口类重写 `GetSkinFolder()`/`GetSkinFile()`（`Toast`→`toast/toast.xml`、`MsgBox`→`msgbox/msgbox.xml`、`CMenuWnd`→`menu/<xml>`、`ShadowWnd`→`shadow/shadow.xml`）。当前主题 `Main/resources/themes/default` 只有 `global.xml`、`MainWindow/Main.xml` 和 `public/`，上述皮肤均不存在（§9.6）。

## 7. 依赖关系

| 阶段 | 依赖 | 说明 |
| --- | --- | --- |
| 编译 | DuiLib 头（`duilib/UIlib.h`） | 几乎所有头/源都需要；`stdafx.h:30` 统一包含 |
| 编译 | base 头（`base/base.h`） | `nbase::Bind`、`Thread`、`ThreadManager`、`WaitableEvent`、`SINGLETON_DEFINE`、`SupportWeakCallback` |
| 编译 | CEF 公开头 `cef_wrapper\include\cef_*.h` | 仅 `cef_control/*`；不得包含 `libcef_dll/` 内部头 |
| 编译 | `third_party/libxl/include/libxl.h` | 仅 `grid/GridBody.cpp`（`LoadExcel`） |
| 编译 | `third_party/mini_blink/include/wke.h` | 仅 `mini_blink_control/*`（函数以全局函数指针声明） |
| 编译 | ATL（`atlcomcli.h`） | `cef_control/handler/drag/*.cc`；这是固定 `VCToolsVersion=14.44` 的原因 |
| 链接（EXE 侧） | `DuiLib.lib`、`base.lib`/`base_d.lib`、`Shell32/Ole32/Comdlg32.lib` | 本库不声明依赖，由最终 EXE 提供（Main 已提供） |
| 链接（EXE 侧，可选） | `libcef_dll_wrapper.lib` + CEF 导入库 | 仅当 EXE 引用到 `cef_control` 符号时（§3.1） |
| 链接（EXE 侧，可选） | libxl 库 | 仅当用 `Grid::LoadExcel`；仓库只有 libxl 头，没有 `.lib` |
| 运行 | `libcef.dll`/`chrome_elf.dll`/`*.pak`/`icudtl.dat`/`locales/` | 与 EXE 同目录；当前 `Run\*` 下没有 `libcef.dll` |
| 运行 | miniblink（`third_party/mini_blink/dll/{x64,x86}`） | 本库内未见 `LoadLibrary`，加载/初始化由宿主负责 |
| 运行 | COM（STA）、`lang/zh_CN.ini`、`themes/default` | `filelist` 要求 STA；`MutiLanSupport` 取字符串 ID |

## 8. 构建与验证

```powershell
msbuild "机房工具箱2.0.sln" /t:ui_components /p:Configuration=Debug /p:Platform=x64 /m   # 只编本库
msbuild "机房工具箱2.0.sln" /p:Configuration=Release /p:Platform=x64 /m                    # 全量
```

1. **产物**：核对 `Lib\<Platform>_d\ui_components_d.lib` 与 `Lib\<Platform>\ui_components.lib`（Debug 的目录名和文件名都带 `_d`）。
2. **CEF 单元确实在库里**（静态库不删未引用单元）：`lib /list Lib\x64\ui_components.lib | findstr /i "cef_control filelist grid popover"`。
3. **符号未泄漏到 Main**：在 `Run\Debug_x64\Main.exe` 里检索 `FileListBox`/`CefControl`/`Toast` 均未命中，说明当前没有任何组件目标文件被链接。
4. **CEF 冒烟**：按 `cef_wrapper\README.md:92-101`，用 `deploy_runtime.ps1` 部署后以临时程序验 API hash、`CefInitialize`/`CefShutdown` 与离屏 `OnPaint`。
5. **主题自检**：凡走 `GetSkinFile()` 的窗口（Toast/MsgBox/Shadow/CMenuWnd），先确认主题里有对应 xml。

## 9. 注意事项

- **9.1 CEF 未启用是“三重”的。** `ui_components.h:15-22` 的 CEF 头被 `#if 0` 关掉（注释说需要时从模块直接引入）；Main 源码不引用任何 CEF 控件；`Run\*` 八个输出目录都没有 `libcef.dll`。启用时三件事都要做：改用 `ui_cef_control.h`、补 include 路径、补链接与运行期部署。
- **9.2 静态库链接约定与命名差异。** 本库不合并任何导入库，CEF 的两个库由 EXE 自己链。文档写的是 `cef_wrapper\bin\<config>\<platform>\libcef.lib`，`Main.vcxproj` 实际链的是 `nim_libcef.lib`（在 `Lib\<Platform>\`，Debug 为 `nim_libcef_d.lib`）。两者都是 `libcef.dll` 的导入库，改名不影响使用，但**换内核时要一起换**。
- **9.3 启用 CEF 前必须补的缺口。** `Main.vcxproj` 的**四个 Debug 配置都没有** `libcef_dll_wrapper.lib`/`nim_libcef.lib`（只有 Release/Cpl_Release 有）；Main 的 include 路径里也没有 `UILib\third_party\cef_wrapper`，而 `ui_cef_control.h` 会往里包含 `include/cef_base.h`。这两条不改，Debug 下一引用 `CefControl` 符号就会链接失败。
- **9.4 CRT 已统一。** 本库 Debug `/MTd`、Release `/MT`，与 Main 的静态 CRT 一致（原先 Release 为 `/MD`，已修正）；但如果继续使用修正前的旧 `Lib`，仍可能触发 `LNK2038`，重建前请清理 `Lib`/`Temp`。
- **9.5 线程与窗口管理。** 所有控件接口都要在宿主窗口的 UI 线程上调用；`filelist` 还要求该线程以 STA 初始化 COM。`Toast::SetDuration` 依赖 `kThreadUI`（`public_define.h` 里唯一的线程 id）。`AsyncDoModal` 把模态窗口丢到独立线程以避免嵌套模态，程序退出前必须 `CancelAllAsyncModalDialogs()`。`CefManager` 用 `multi_threaded_message_loop=true` + `no_sandbox=true`，此时 `CefMessageLoopDispatcher` 不参与派发；改成单线程消息循环则必须把 `GetMessageDispatcher()` 挂到 UI 循环上。`WindowsManager::DestroyAllWindows()` 先 `SetStopRegister()` 再逐个 `DestroyWindow`，此后不要再建窗。原生子窗口类控件（`CefNativeControl`、`FileListBox`）不参与 DuiLib 裁剪与滚动，不要放进可滚动容器，宿主也不能是 `WS_EX_LAYERED`。
- **9.6 主题缺皮肤。** `Toast`、`MsgBox`、`ShadowWnd`、`CMenuWnd` 都靠 `GetSkinFolder/GetSkinFile` 取 xml，但主题里没有 `toast/`、`msgbox/`、`shadow/`、`menu/` 目录，直接调用会取不到 `content_`/`close_button_` 等控件。`Popover` 系列在代码里自建控件树，不受影响。
- **9.7 头文件自包含性差。** `toast.h`、`popover/*.h` 等不含 `duilib/UIlib.h`，单独 `#include` 会因找不到 `ui::WindowImplBase` 失败；请通过 `ui_components.h` 引入，或先包含 DuiLib。
- **9.8 README 与代码不一致。** `filelist/README.md:115` 称源码“已加入 `CMakeLists.txt`”，但该 CMake 只收集 8 个子目录，缺 `cef_control`/`filelist`/`grid`/`popover`/`mini_blink_control`；`cef_control/README.md` 的四层描述没提 `util/`；`cef_wrapper/README.md:94` 声称四个配置均可构建，而仓库里 `Run\Release_*` 没有 `Main.exe`（只有依赖 DLL）。

## 10. 参考文件

- 工程与聚合头：[ui_components.vcxproj](../UILib/ui_components/ui_components.vcxproj)、[ui_components.h](../UILib/ui_components/ui_components.h)、[ui_cef_control.h](../UILib/ui_components/ui_cef_control.h)、[CMakeLists.txt](../UILib/ui_components/CMakeLists.txt)
- 子模块说明：[cef_control/README.md](../UILib/ui_components/cef_control/README.md)、[filelist/README.md](../UILib/ui_components/filelist/README.md)
- CEF 契约：[cef_wrapper/README.md](../UILib/third_party/cef_wrapper/README.md)
- CEF 源码：`cef_control/manager/cef_manager.cpp`、`cef_control/control/cef_control_ui.cpp`、`cef_control/control/cef_control.cpp`、`cef_control/control/cef_native_control.cpp`、`cef_control/app/client_app.h`
- 文件列表：`filelist/file_list_browser.h`、`filelist/file_list_box.cpp`
- 窗口族：`windows_manager/window_ex.cpp`、`windows_manager/windows_manager.cpp`、`shadow_wnd/shadow_wnd.cpp`、`toast/toast.cpp`、`msgbox/msgbox.cpp`、`modal_wnd/async_modal_runner.h`、`popover/popover.cpp`
- 宿主侧集成：`Main/Main.vcxproj`、`Main/src/App/MainThread.cpp`、`Main/src/App/MainWindow.cpp`、`Main/src/Controls/CustomItemFactory.cpp`；DuiLib 侧契约见 `UILib/Duilib/Core/Window.h`（`IUIMessageFilter`/`AddMessageFilter`）与 `UILib/Duilib/Core/GlobalManager.h`（`AddPreMessage`/`CreateControlCallback`）

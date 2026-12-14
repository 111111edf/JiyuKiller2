# Main（机房工具箱 2.0 主程序）

本工程是机房工具箱的主程序（EXE），同时可用 `_CPL_MODE` 编译为控制面板项（DLL）。
工程依赖同解决方案下的 `UILib`（Duilib / ui_components / cef wrapper）、`Core`、`Base`、`logger`。

## 目录结构

```
Main/
├─ Main.vcxproj / .filters / .user   工程文件
├─ Main.def                          控制面板模式导出（CPlApplet）
├─ README.md
└─ src/                              本工程自有 C++ 代码
   ├─ Entry.cpp                      入口：LoadWindow / wWinMain / CPlApplet
   ├─ App/                           应用层：主线程与主窗口
   │  ├─ HostBridge.{h,cpp}          宿主能力门面（Main::Init/UnInit、取控制端 PID、打开视频）
   │  ├─ MainThread.{h,cpp}          UI 线程，加载主题与语言包
   │  └─ MainWindow.{h,cpp}          主窗口，组装页面与控件
   ├─ Bootstrap/                     启动初始化：全局状态、进程保护、资源句柄
   │  ├─ AppGlobal.{h,cpp}           g_hInstance / EnabledDebug / __ImageBase
   │  ├─ InitProtect.cpp             静态初始化期清理同名进程
   │  └─ InitZIPRes.cpp              静态初始化期写入 g_hInstance
   ├─ Common/                        公共定义与基础工具
   │  ├─ CustomDefines.h             页面 ID、控件名宏（对应 Main.xml 的 name）、功能项 dataid 宏
   │  ├─ Localization.h              _TT 本地化宏（界面文本 id → 语言包）
   │  ├─ UiHelper.h                  AsCtrl / WithSwitch / AddCustomItem 等模板工具
   │  ├─ Logger.{h,cpp}              日志
   │  ├─ Console.{h,cpp}             调试控制台
   │  └─ CheckUIAccess.{h,cpp}       UIAccess 权限初始化
   ├─ Controls/                      复合项（Duilib 之上的复合组件）
   │  ├─ CustomItems.h               复合项契约 + 模板容器 + 各类复合项声明
   │  ├─ CustomItemFactory.{h,cpp}   XML 标签 → 复合项实例
   │  ├─ CustomVideoPlayer.{h,cpp}   视频画面控件
   │  └─ Custom*.cpp                 各类复合项实现
   ├─ Pages/                         页面框架
   │  ├─ Pages.h                     Page / PageManager
   │  ├─ Page.cpp
   │  └─ PageManager.cpp
   └─ Script/                        Lua 脚本扩展（详见 docs/07-main.md 第 8 节）
      ├─ ScriptEngine.{h,cpp}        VM 生命周期、载入/执行、C++→Lua 调用
      ├─ ScriptSandbox.{h,cpp}       标准库裁剪、受限 require
      ├─ ScriptGuard.{h,cpp}         高风险操作授权（会话内缓存，不落盘）
      ├─ ScriptApi.{h,cpp}           内置 API 注册入口（jk 命名空间）
      ├─ ScriptApiHost.{h,cpp}       jk.host：宿主能力
      ├─ ScriptApiFile.{h,cpp}       jk.file：受控文件访问
      ├─ ScriptApiNet.{h,cpp}        jk.net：受控异步 HTTP(S)
      ├─ ScriptApiEvent.{h,cpp}      jk.event.register/unregister（固定函数）
      ├─ ScriptEvents.{h,cpp}        事件类型表、OnEnable/OnDisable、事件扩展点
      ├─ ScriptEventBus.{h,cpp}      事件订阅、C++ 触发、回调分发
      ├─ ScriptEventTemplate.{h,cpp} 新增事件类型模板（默认不启用）
      ├─ ScriptApiTemplate.{h,cpp}   新增 API 模块模板（默认不注册）
      ├─ ScriptCatalog.{h,cpp}       脚本根目录顶层 *.lua 枚举（插件列表数据源）
      ├─ ScriptMetadata.{h,cpp}      脚本顶部 @title/@comment 元数据解析
      ├─ ScriptClasses.{h,cpp}       jk.Process：Lua 可见的 C++ 类
      ├─ ScriptConfirmOverlay.{h,cpp} 主窗口内的模态确认层（不新建原生窗口）
      ├─ ScriptDispatcher.{h,cpp}    后台结果投递到 UI 线程
      ├─ ScriptRuntime.{h,cpp}       组合根与 C++ 载入入口
      └─ ScriptTypes.{h,cpp}         C++/Lua 跨边界值类型

运行目录 `Run\<Config>_<Platform>\scripts\` 下的 `test.lua` + `lib/helper.lua` 是脚本层分项测试脚本，
入口与验证矩阵见 `docs/07-main.md` 第 8.7 节；插件列表的逻辑与元数据格式见第 8.8 节。

third_party/                         第三方源码（随工程编译，勿改）
├─ lua/                              Lua 5.5 源码（*.c 直接参与编译）
└─ luabridge/                        LuaBridge 3.1 头文件库

resources/                           运行时资源与嵌入资源（会被打包/嵌入）
├─ Main.rc                          RC 脚本；嵌入 icon.ico、res.zip、Style.zip
├─ resource.h                       资源 ID
├─ icon.ico                         程序图标（IDI_ICON）
├─ res.zip                          嵌入 ZIP 资源（IDR_ZIP_DATA）
├─ Style.zip                        主题+语言包（IDR_THEME，由预生成事件产生）
├─ Main.manifest / Main_EnableXPStyle.manifest
├─ 0                                res.zip 的原始内容
├─ lang/                            en_US.ini / zh_CN.ini
└─ themes/default/                  界面主题（xml + png）

design/                              界面美术源文件（psd/png、TabItem 片段），不参与构建
tools/                               构建工具：7z.exe / 7z.dll / ResEd.exe / zlibcompress.exe / file_to_obj.exe
```

## 包含（include）约定

包含根（`AdditionalIncludeDirectories`）按优先级依次为：

| 根 | 用途 | 示例 |
| --- | --- | --- |
| `$(ProjectDir)src` | 本工程自有源码 | `#include "Pages/Pages.h"` |
| `$(ProjectDir)third_party` | 第三方库 | `#include "lua/lua.hpp"`、`#include "luabridge/LuaBridge.h"` |
| `$(ProjectDir)` | 工程根（资源头） | `#include "resources/resource.h"` |
| `$(ProjectDir)..` | 兄弟工程头文件 | `#include "Core/main/main.h"`、`#include "Media/media/media.h"`、`#include "logger/LiteLog.hpp"` |
| `$(ProjectDir)..\UILib` | Duilib | `#include "Duilib/UIlib.h"` |

书写规则：

1. 同一目录内的头文件用裸文件名：`#include "Pages.h"`。
2. 跨目录的本工程头文件用**相对 `src` 的路径**：`#include "Common/Logger.h"`。
3. 第三方库用**相对 `third_party` 的路径**：`#include "lua/lua.hpp"`。
4. 系统头文件用尖括号：`#include <Windows.h>`。
5. 不再使用 `util/`、`Window/`、`PageManager/`、`CustomControls/`、`Lua/` 等旧前缀；
   本地 `Base/Global.h` 已改名为 `Bootstrap/AppGlobal.h`，避免与兄弟工程 `base/` 混淆。

## 构建

* 配置：`Debug` / `Release`（EXE）与 `Cpl_Debug` / `Cpl_Release`（控制面板 DLL），各含 Win32 / x64。
* 输出：`..\Run\$(Configuration)_$(Platform)\`，中间文件：`..\Temp\Main\`。
* 预生成事件：`cd resources` 后调用 `tools\7z.exe` 把 `lang`、`themes` 打包为 `Style.zip`，
  供 `Main.rc` 以 `IDR_THEME` 嵌入；因此 `resources/Style.zip` 必须存在才能编译 RC。
  首次构建（或删除了 Style.zip）时预生成事件会重新生成它。
* 依赖库：`..\Lib\$(Platform)[_d]\`（DuiLib、Core、Media、base、ui_components 等）；
  FFmpeg 导入库、`Media.lib`、`dsound.lib` 由 `Main.vcxproj` 链接。
* 命令行独立编译（不编译工程引用）示例：

```powershell
msbuild Main.vcxproj /p:Configuration=Debug /p:Platform=Win32
```

## 复合组件（Controls/）

复合组件 = 由多个 duilib 控件组合而成、对外表现为一个控件的组件。

* 自身就是 duilib 容器：`template <class BoxT> class CustomBaseItem : public BoxT`，
  `BoxT` 取 `Box` / `VBox` / `HBox` / `ListBox` / `ButtonTemplate<VBox>` / `CheckBoxTemplate<VBox>` 等，
  排列方向、按钮容器、复选容器、列表能力都由模板参数表达（原来运行期的 `BoxType` 枚举已删除）。
  常用形态有别名：`CustomHBox`、`CustomVBox`、`CustomListBox`、`CustomCheckVBox`、`CustomButtonVBox` 等。
* 子控件管理与布局全部复用 duilib：复合项不再自建子控件列表，也不手工 `new/delete` 子控件，
  子控件挂在 duilib 容器上由 `Box` 负责销毁（`Add` / `Remove` / `RemoveAt` / `RemoveAll` / `GetCount` / `GetItemAt`）。
* `CustomItem` 只承担复合项自己的职责：运行期类型（`GetItemType`）、事件回调（`SetEvent` / `CtrlEventArgs`）、
  整型标志（`GetFlag` / `SetFlag`）、自身控件指针（`GetControl`）。控件名用 duilib 的 `name`，
  功能标识用 duilib 的 `dataid`（动态列表项可重复，不会与 `name` 的查找表冲突）。
* 各类复合项只在构造时组合内部控件，并按 XML 属性配置：

| 标签 | 类 | 专有属性 |
| --- | --- | --- |
| `CustomCommonItem` | `CustomCommonItem` | `titletext` / `titletextid`、`contenttext` / `contenttextid`、`icon` |
| `CustomSwitch` | `CustomSwitch` | `selected` |
| `CustomButton` | `CustomButton` | `buttontext` / `buttontextid` |
| `CustomCombo` | `CustomCombo` | `itemsid`（本地化文本按空格分词）、`items`（按 `\|` 分词）、`cursel` |
| `CustomEdit` | `CustomEdit` | `edittext` / `edittextid`、`editwidth`、`inputtype`（`number`/`letter`/`alnum`/`all`）、`caretpos`（转给内部 `RichEdit`，`x,y`，默认 `2,2`） |
| `CustomhKeyPanel` | `CustomhKeyPanel` | 继承 `CustomCommonItem` 的属性 |
| `CustomTitleBar` | `CustomTitleBar` | `titletext` / `titletextid`、`backbutton` |
| `CustomListItem` | `CustomListItem`（`CustomBaseItem<CheckHBox>`） | `text`（行文本）；运行期 API：`DoEdit`/`ApplyEdit`/`RemoveEdit`/`FocusEdit`、`SetCheckIconVisible`/`SetCheckIconStatus`、`SetEnableToolButton`、`SetEditCommitCallback`、`SetDeleteCallback` |
| `VideoPlayer` | `VideoPlayerControl` | — |

* `VideoPlayer` 的画面由 `CustomVideoPlayer.cpp` 自己摆放：先画控件黑底，再按 `videosize` 的宽高比把
  外部 HDC 的画面居中 `StretchBlt` 到控件内（`CalcDestRect`），多余部分即黑边；目标矩形在每次 `Paint`
  时按当前控件矩形算，所以缩放窗口 / 滚动列表不会出现错位或多余黑框。
  验证程序：`Temp/videopreview/build.cmd`（`CalcDestRect` 用例 + 不变量扫描）。

* XML 标签由 `Controls/CustomItemFactory.cpp` 登记，经 `MainWindow::CreateControl`（`WindowImplBase::CreateControl`）
  交给 `WindowBuilder`；新增可在 XML 使用的控件只需在该工厂登记。
* 属性顺序约定：`class` 必须是元素的第一个属性（duilib `WindowBuilder::_Parse` 有断言）。
* `caretpos` 是 `RichEdit` 自带的 XML 属性（`UILib/Duilib/Control/RichEdit.cpp::SetAttribute`，格式 `x,y`，
  非法值忽略；对应 API `SetCaretPos`），`CustomEdit` 只负责转发；`CustomEdit` 默认值为旧版沿用的 `2,2`。
  验证程序：`Temp/carettest`（`build.cmd` 一键编译运行）。
* `CustomListItem` 的两种“选中”互不联动：`Selected`/`IsSelected` 是行选择状态（`ListItem` class 的
  `selectednormalimage`），`SetCheckIconStatus`/`GetCheckIconStatus` 是内嵌复选检查框的状态。
  两条回调都是 `CtrlEvent`（`CtrlEventArgs&`，事件来源是本组件）：
  `SetEditCommitCallback` 在输入框失焦时调用，输入框文本放在 `Param1`（`const std::wstring*`），
  返回 true 写回行文本并销毁输入框，返回 false 丢弃本次编辑、保留输入框（需要时可再 `FocusEdit`）；
  `SetDeleteCallback` 决定能否删除，返回 false 取消删除，未设置回调时点击删除按钮直接删除本项。
  行内编辑用的是新建的单行 `RichEdit`：`SetWinStyle(ES_LEFT | ES_AUTOHSCROLL)` 必须在 `AddAt` 之前调用——
  `RichEdit` 的原生窗口在挂进窗口时才按 `m_lTwhStyle` 创建，晚设置会按默认 `ES_MULTILINE` 变成多行输入框。

## XML 界面

* 静态界面全部写在主题 XML 中：`resources/themes/default/MainWindow/Main.xml`
  （标题栏、选项卡、各页面的标题栏与内容容器、各功能项、高级功能的工作区/设备列表）。
* 纵向列表容器必须用 `VListBox`（`WindowBuilder` 对 `ListBox` 传的是空 `Layout`，不会纵向排列）。
* `MainWindow` 只做绑定：控件名全部用 `Common/CustomDefines.h` 的宏（与 `Main.xml` 的 `name` 一一对应，
  代码里不写字面量），绑定期一次性取用用 `Find<T>(name)`；运行期要改属性/取值的控件先用
  `AddControl<T>(name)` 登记进 `ControlMap Controls`（顺带校验类型），之后统一 `GetControl<T>(name)` 查表，
  不再为单个控件保留成员；此外还负责挂事件、设置运行期依赖（热键项的目标 `CustomhKey`、视频画面 `VideoPlayer`）。
* 数据驱动的动态控件（进程列表项、设备列表项）仍由代码创建：进程项用 `AddCustomItem<CustomCheckVBox>`，
  这是数据而非布局，不在 XML 中声明；设备列表末尾的「添加设备」项是 XML 声明的 `ITEM_ADDDEVICEITEM`
  （宏 `_ItemAddDeviceItem`），代码按这个 `name` 判定保留。
* 页面可见性：`Page` 只记录「标题栏 + 内容」控件指针（不拥有控件），
  由 `PageManager` 统一隐藏其它页面；`MainWindow::InitElements` 在显示默认页前先把所有页面隐藏，
  避免多个页面同时显示。

## 本次整理说明

* 复合组件改为 duilib 容器派生：`CustomBaseItem<BoxT>` 直接是 `BoxT`（删除运行期 `BoxType` 枚举、
  删除重复的子控件列表与 `SetVisible/SetHeight/GetTag` 等转发包装），子控件与布局完全复用 duilib；
  新增 `Controls/CustomItemFactory` 负责「XML 标签 → 复合项实例」，`MainWindow::CreateControl` 只需转发。
* 静态界面迁入 `resources/themes/default/MainWindow/Main.xml`（原 `InitSettingPage` /
  `InitBasicFeaturePage` / `InitHackerFeaturePage` 的控件创建代码全部移除）；`Page` / `PageManager`
  不再创建或销毁控件，只负责页面切换；删除已无用的 `Controls/Tool.cpp`（`AddSpaceControl`）。
* 目录按“应用 / 启动 / 公共 / 控件 / 页面 / 脚本 / 第三方 / 资源 / 设计稿 / 工具”重新分类；
  `CustomControls/src/` 与 `PageManager/src/` 的“头文件在外、实现在 src”结构已拉平，头文件与实现同目录。
* 包含结构统一为 `src` 与 `third_party` 两个根，删除了失效的 `.\build`、`..\Core\include\`。
* 削减包含耦合：`MainThread.h` 改为前置声明 `MainWindow`；`MainWindow.h` 不再传递包含
  脚本头文件（Lua/LuaBridge 头不再泄漏进 UI 头）；`_TT` 本地化宏从脚本头移到
  `Common/Localization.h`；`Entry.cpp` 去掉未使用的 `MainWindow.h`、`resource.h`；
  `UiHelper.h` 补齐 `<string>/<tuple>/<type_traits>`。
* 清理：RC 中间文件 `RCa02424`、`RCa33316`、`RCb02424`、`Style.zip.tmp`；
  重复的 7z 工具；工程中失效的 `..\Upload.cmd` 引用。
* 删除完全被注释的死文件 `CustomTitleBar_old.cpp`、`CustomToolBar.cpp`（内容仍保留在整理前的备份中）。
* 原工作区备份：`%TEMP%\Main_backup_before_reorg.zip`。

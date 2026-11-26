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
   │  ├─ MainThread.{h,cpp}          UI 线程，加载主题与语言包
   │  └─ MainWindow.{h,cpp}          主窗口，组装页面与控件
   ├─ Bootstrap/                     启动初始化：全局状态、进程保护、资源句柄
   │  ├─ AppGlobal.{h,cpp}           g_hInstance / EnabledDebug / __ImageBase
   │  ├─ InitProtect.cpp             静态初始化期清理同名进程
   │  └─ InitZIPRes.cpp              静态初始化期写入 g_hInstance
   ├─ Common/                        公共定义与基础工具
   │  ├─ CustomDefines.h             页面/控件 ID、功能项名称宏
   │  ├─ UiHelper.h                  AddChildPage / MakeControl 等模板工具
   │  ├─ Logger.{h,cpp}              日志
   │  ├─ Console.{h,cpp}             调试控制台
   │  └─ CheckUIAccess.{h,cpp}       UIAccess 权限初始化
   ├─ Controls/                      自定义控件（Duilib 之上）
   │  ├─ CustomItems.h               控件类型总头文件
   │  ├─ CustomVideoPlayer.{h,cpp}   视频画面控件
   │  └─ Custom*.cpp                 各类控件实现
   ├─ Pages/                         页面框架
   │  ├─ Pages.h                     Page / PageManager
   │  ├─ Page.cpp
   │  └─ PageManager.cpp
   └─ Script/                        Lua 脚本扩展
      ├─ UserScript.{h,cpp}          脚本虚拟机与调用封装
      ├─ UserScriptBridge.cpp        脚本可调用的宿主功能
      └─ UserScriptPage.cpp

third_party/                         第三方源码（随工程编译，勿改）
├─ lua/                              Lua 5.4 源码（*.c 直接参与编译）
└─ luabridge/                        LuaBridge 头文件库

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

## 本次整理说明

* 目录按“应用 / 启动 / 公共 / 控件 / 页面 / 脚本 / 第三方 / 资源 / 设计稿 / 工具”重新分类；
  `CustomControls/src/` 与 `PageManager/src/` 的“头文件在外、实现在 src”结构已拉平，头文件与实现同目录。
* 包含结构统一为 `src` 与 `third_party` 两个根，删除了失效的 `.\build`、`..\Core\include\`。
* 削减包含耦合：`MainThread.h` 改为前置声明 `MainWindow`；`MainWindow.h` 不再传递包含
  `Script/UserScript.h`（Lua/LuaBridge 头不再泄漏进 UI 头）；`Entry.cpp` 去掉未使用的
  `MainWindow.h`、`resource.h`；`UiHelper.h` 补齐 `<string>/<tuple>/<type_traits>`。
* 清理：RC 中间文件 `RCa02424`、`RCa33316`、`RCb02424`、`Style.zip.tmp`；
  重复的 7z 工具；工程中失效的 `..\Upload.cmd` 引用。
* 删除完全被注释的死文件 `CustomTitleBar_old.cpp`、`CustomToolBar.cpp`（内容仍保留在整理前的备份中）。
* 原工作区备份：`%TEMP%\Main_backup_before_reorg.zip`。

# 排除项说明

本文逐条说明**不参与生成程序**的部分：为什么排除、它们是什么、以及需要时如何单独使用。
判定原则见 `docs/00-overview.md` 第 1 节。

---

## 1. 从解决方案中移除的工程：Cpl-Test

| 项 | 内容 |
| --- | --- |
| 路径 | `cpltest/cpltest.vcxproj`（工程名 `Cpl-Test`） |
| 类型 | Win32 控制台/窗口程序（`SubSystem=Windows`，自带 `main`） |
| 源码 | `cpltest/Main.cpp`，仅 37 行 |
| 作用 | 加载 `Main.dll`，取 `CPlApplet` 导出，然后调用 `CPlApplet(NULL, 5, NULL, NULL)`（`CPL_DBLCLK`），用于在不注册控制面板项的情况下启动 CPL 形态的主程序 |
| 链接 | `libInjecter.lib`、`base_d.lib`（Debug），以及 ntdll/ws2_32/iphlpapi/snmpapi/Netapi32 |
| 为什么排除 | 它不是最终程序的一部分，只是调试 CPL 模式的临时启动器；不参与 `Main.exe`/`Main.dll`/`Hook.dll` 的任何生成步骤 |
| 影响 | 移除后不影响任何最终产物；原 `机房工具箱2.0.sln` 仍保留该工程 |

如需继续使用：

```powershell
# 直接构建工程（注意它引用 ..\Lib 下的静态库）
msbuild cpltest\cpltest.vcxproj /p:Configuration=Debug /p:Platform=x64
# 或用原解决方案
msbuild 机房工具箱2.0.sln /t:Cpl-Test /p:Configuration=Debug /p:Platform=x64
```

`cpltest/Main.cpp` 的内容包含一段被 `#if FALSE` 包裹的 Python 伪代码，仅为说明同一逻辑，不参与编译。

---

## 2. 不在解决方案中的独立工程

### 2.1 `Drv/` —— KMDF 驱动原型

| 项 | 内容 |
| --- | --- |
| 工程 | `Drv/Drv.vcxproj`（`ConfigurationType=Driver`），未加入任何 `.sln` |
| 源码 | `Drv/Main.cpp`、`Drv/Main.h`、`Drv/Drv.inf` |
| 现状 | `DriverEntry` 创建 `\Device\StudentTool`，初始化 `DEVICE_EXTENSION` 的自旋锁/共享内存字段，`DriverUnload` 删除设备；`IOCTL_DATA_CHANGED` 只是宏，未实现队列/IOCTL |
| 应用侧引用 | 在 `Main`/`Core`/`Hook`/`Base` 中检索 `DeviceIoControl`、`\\.\`、`IOCTL_`、`Drv.sys` 均**无引用**（2026-12 代码状态） |
| 依赖 | WDK 10.0.26100（`packages.config` 引用 `Microsoft.Windows.SDK/WDK`），需要 WDK 环境单独编译 |
| 为什么排除 | 原型阶段，未接入应用；不是 `Main.exe`/`Hook.dll` 的构建输入 |

若将来启用：需要给 `Drv` 单独建解决方案/构建脚本，并在 `Core`/`Main` 中增加设备打开与 IOCTL 调用，同时处理驱动签名与安装。

### 2.2 `utils/examples/` —— HTTP 示例

- `http_example.cpp` + `local_http_server.h`：演示 `nbase::HttpConnection::Get`；
- `build_and_run.cmd`：独立编译运行；
- 与最终程序无关，仅用于验证 `Base/network/http_util`。

### 2.3 `utils/CommCtrlBoxes/` —— 消息框小工具（遗留链接）

- `Main.cpp` 提供 `CustomMessageBox`（`MessageBoxIndirectW`）与 `ShowAdvancedTaskDialog`（`TaskDialogIndirect`）；
- `Main` 的 **Release** 配置链接 `CommCtrlBoxes.lib`（`Main.vcxproj:297`、`:337`、`:448`、`:488`），但全仓库源码中未检索到这两个函数的调用；
- 该工程 `utils/CommCtrlBoxes/CommCtrlBoxes.vcxproj` 未加入解决方案，库文件在 `Lib/<Platform>/CommCtrlBoxes.lib` 预置；
- 结论：**遗留依赖**，不影响生成程序的逻辑；若后续确认无用，可从 `Main` 的链接项中移除并删除库文件。

---

## 3. 分析与逆向资料

| 路径 | 内容 | 说明 |
| --- | --- | --- |
| `Core/temp/` | 第三方极域教师端模拟器（Python，含 `test.py`、`packdata.txt`、`StudentMain.exe`、IDA 数据库、README） | 协议研究/抓包分析资料；`Core/README.md` 引用了其中的 `get_session_endpoint`、报文布局证据 |
| `Temp/TDDesk2.disasm.txt` | `libTDDesk2.dll` 反汇编导出（约 4.5 MB） | 分析资料 |
| `Temp/*.png` | UI 对比截图 | 验证/设计资料 |
| `Hook/original_dll/` | `Hook/README.md` 提到的原始 DLL 与 IDA 数据库 | **当前工作区中不存在该目录**；README 描述已过期，不影响构建 |
| `Temp/mvstest/backup_originals/Core.vcxproj` | 旧工程文件备份 | 不参与构建 |

这些资料对理解协议/特征码有价值，但**不进入任何编译单元**。保留它们不会影响构建，删除也不影响产物。

---

## 4. 测试与验证程序

| 路径 | 用途 | 是否参与构建 |
| --- | --- | --- |
| `Media/Temp/video_verify/` | `test_video.cpp` + `build_test.cmd` + 测试素材，验证 FFPlayer/DirectSound | 否 |
| `Temp/comdparse/` | 报文逐字节比对 + 真实收发测试（`test.cpp`、`live_test.cpp`、`*.py`、抓包 `.inc`） | 否 |
| `Temp/e2e/` | Hook 端到端测试（假 `libTDDesk2.dll`、`Hook_test.dll`、`ShareMemory.obj`） | 否 |
| `Temp/carettest/` | `RichEdit` 光标位置测试（验证 `caretpos`） | 否 |
| `Temp/colortest/`、`Temp/d3ddump/`、`Temp/d3dprobe/`、`Temp/render_test/`、`Temp/uitest/` | 渲染/界面验证 | 否 |
| `Temp/udpchat/`、`Temp/probe/`、`Temp/unit/`、`Temp/history/` | 协议/单元/历史验证 | 否 |
| `libInjecter/tests/pattern_test.cpp` | 特征码/E8 改写回归测试（`libInjecter/README.md`） | 否（手工编译） |
| `Base/Temp/encrypt_verify/`、`Base/Temp/base/` | 加密验证脚本、Base 中间文件 | 否 |

这些程序**会调用**最终程序的库（例如 `Temp/e2e` 链接 `Hook_test.dll`），但不会被 `Main.exe`/`Hook.dll` 引用，因此不纳入构建解决方案。

---

## 5. 设计稿与运行时资源

| 路径 | 内容 | 说明 |
| --- | --- | --- |
| `Main/design/` | 界面 PSD/PNG、切图、TabItem 片段 | `Main/README.md` 明确"不参与构建" |
| `Main/resources/` | `Main.rc`、`res.zip`、`Style.zip`、`themes/`、`lang/`、manifest、icon | **参与构建**（嵌入 EXE/DLL），不在本文排除范围 |
| `Main/tools/` | `7z.exe`、`7z.dll`、`ResEd.exe`、`zlibcompress.exe`、`file_to_obj.exe` | 构建工具（预生成事件用），不是程序代码 |

---

## 6. 构建产物与缓存

| 路径 | 性质 | 说明 |
| --- | --- | --- |
| `Run/` | 最终输出 | 可重新生成；当前包含各配置的 `Main.exe`/`Main.dll`/`Hook.dll`/PDB/运行期 DLL/日志 |
| `Temp/` | 中间文件 + 验证程序 | `.obj`、`.tlog`、`.pdb`、`*.exe`；约 1.7 GB |
| `Lib/` | 预编译库 | **链接必需**，不要删除；但它不是"源码部分"，其中部分是其它工程的产物 |
| `Base/Temp/` | Base 中间文件与验证资产 | 可重新生成 |
| `.vs/` | VS 缓存 | 可删除，VS 会重建 |
| `packages/` | WDK/NuGet 包（约 1.7 GB） | 仅 `Drv` 需要；不参与主程序构建 |
| `build.log` | 旧构建日志（来自 `D:\proj\JK2` 的另一份工作区） | 仅参考，已过期 |

> `Temp/` 与 `Run/` 目前被纳入 Git 跟踪（`git status` 可见大量 `.tlog` 改动），这是仓库历史遗留问题；
> 它们不应作为源码审阅对象，也不应作为"参与生成程序"的部分。

---

## 7. 根目录散落文件

| 文件 | 性质 |
| --- | --- |
| `main.obj`、`NetWork.obj`、`NetWork_old.obj`、`icmp_probe.obj`、`net_scan_logic_test.obj`、`net_scan_test.obj`、`wrap_test.obj` | 历史手工编译产物 |
| `tool.e`、`tool.bak` | 预处理/备份文件（约 0.9 MB） |
| `defines.txt` | 约 160 MB 的宏/源码行 dump（含 `bak\...` 路径） |
| `build.log` | 旧构建日志 |
| `upload.exe` | 构建后上传工具（被 `Main.vcxproj` 的 `PostBuildEvent` 调用） |
| `config.txt` | 上传目标与文件清单（`server`、`local_*`、`dest_*`、`file_*`） |
| `UpdateTheme.cmd` | 手工重新打包 `Style.zip` 的脚本 |
| `.gitattributes`、`.gitignore`、`LICENSE.txt` | 仓库配置/许可证 |

这些文件不参与编译；`upload.exe`/`config.txt`/`UpdateTheme.cmd` 属于构建/部署流水线。

---

## 8. 边界项：保留在"参与"一侧

以下内容容易误判，特此说明：

1. **`libcef_dll_wrapper`**：`Main` 目前未启用 CEF 控件，但 Release 配置显式链接 `libcef_dll_wrapper.lib`、`nim_libcef.lib`，且 `ui_components` 以 `SUPPORT_CEF` 编译。删掉工程会导致 Release 链接失败，因此保留。
2. **`Public/ShareMemory.*`、`Logger/LiteLog.hpp`**：没有独立工程，但源码被编入 `Core.lib`/`Main.exe`，见 `docs/10-shared-source.md`。
3. **`CommCtrlBoxes.lib`**：链接项仍在，但源码未调用；属于"参与链接、不参与逻辑"的遗留项。
4. **`UILib/third_party/libxl`、`mini_blink`**：不是独立工程，但被 `ui_components` 的头文件包含（`grid/GridBody.cpp`、`mini_blink_control/web_view_base.h`），属于编译输入。
5. **`Base/third_party/openssl`**：OpenSSL 3.5.9 源码树 + 按 CRT 预编译的静态库（`dist/<arch>/<release_mt|release_md|debug_mtd>`），`Directory.Build.props` 把它加入所有工程的包含/库路径，`base` 的加密模块依赖它。

---

## 9. 清理建议（可选，不影响本次文档）

若目标是缩小工作区：

- 可安全删除/移出 Git 跟踪：`Temp/`、`Run/`、`.vs/`、根目录 `*.obj`、`tool.e`、`tool.bak`、`build.log`、`defines.txt`；
- 确认不再需要 `Cpl-Test` 后，可从原 `机房工具箱2.0.sln` 一并移除；
- `Lib/`、`packages/`、`Base/third_party/openssl`、CEF 运行时**不要**随意删除，它们是构建/运行输入；
- 删除 `Temp/` 前注意其中有些验证程序（`comdparse`、`e2e`）是当前唯一的协议/Hook 回归手段。

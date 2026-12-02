# 08 Hook：注入式画面替换与窗口过滤

`Hook` 是注入到极域电子教室（Mythware）学生端进程里的模块（`Hook.dll`）。
它不创建进程、也不创建共享内存；被控制端 `Core` 通过 `libInjecter` 远程加载后，靠导出函数
`Init` / `UnInit` / `Refush` 接受控制，改写学生端的采集、窗口与部分远程控制行为。
## 1. 定位与职责

| 职责 | 实现位置 | 说明 |
| --- | --- | --- |
| 替换采集画面 | `Hooks.cpp` `Hook_BitBlt` | 把学生端采集到的内存 DC 内容换成共享内存里的帧 |
| 改写脏矩形 | `Hooks.cpp` `InitPattern` / `LoadCalls` / `Hook_sub10020710` | 两处 `call sub_10020710` 改为“整屏一个矩形” |
| 过滤显示变化 | `WindowFilter.cpp` | 吞掉本进程顶层窗口的 `WM_DISPLAYCHANGE` |
| 拦远程动作 | `Hooks.cpp` 各 `Hook_*` | 置顶、锁键鼠、远程控制/关机/执行命令、进程/窗口过滤 |
| 生命周期 | `exports.cpp`、`hook_guard.hpp` | `Init` 安装、`UnInit` 还原、卸载时等在途调用归零 |

边界：只面向极域（Mythware）学生端；控制端 UI、注入动作本身都不在本模块；不负责共享内存的创建与写帧。
## 2. 在系统中的位置

```text
Main.exe（控制端 UI）
  └─ Core（静态库，编入 Main.exe）
       ├─ 创建共享内存 Global\ShareData（sizeof(ShareMain) + 64 MB），用 CreateDIBSection 写 24bpp 帧
       └─ 注入：RemoteLoadLibrary(Hook.dll) → RemoteCall Init / UnInit / Refush
                                   │
                                   ▼
StudentMain.exe（极域学生端，被注入进程）
  ├─ Hook.dll：打开共享内存映射为 pPixelData（不创建）、MinHook 改 API、
  │            特征码改 libTDDesk2 两处 call、子类化顶层窗口吞 WM_DISPLAYCHANGE
  ├─ libTDDesk2.dll   采集 → 脏矩形 → 编码 → 发送教师端
  └─ libTDMaster.dll  锁定输入 / 模拟输入
```

- 数据流：Core 只写帧与开关，Hook 只读；Hook 回写的只有 `ShareMain.pid` 和（`Refush(0)`）`StudentMain` 代码段的 1 个字节。
- 采集链被 Hook 后仍在跑，只是“采到的像素”和“要编码的区域”都换成了控制端给的内容。
- `Hook.dll` 必须与 `StudentMain.exe` 同位数（见 §12）。
## 3. 构建属性

| 项 | 值（`Hook/Hook.vcxproj`） |
| --- | --- |
| 工程 / 类型 | `Hook`，`DynamicLibrary`，产物 `Hook.dll` |
| 工具集 / 语言 | `v143`，`stdcpp17`，`ConformanceMode`，Unicode；导出函数使用 `extern "C"` + `__stdcall` |
| 平台 | `Win32` / `x64` × `Debug` / `Release`（`Hook.sln` 中 `x86` 映射到 `Win32`） |
| 预处理器 | `HOOK_EXPORTS`、`_WINDOWS`、`_USRDLL`；Debug 加 `_DEBUG`，Release 加 `NDEBUG`；Win32 另加 `WIN32` |
| 输出 / 中间 | `Run\$(Configuration)_$(Platform)\`、`Temp\$(Configuration)_$(Platform)\` |
| 编译选项 | `/MP /utf-8`，`WarningLevel=3`，`SDLCheck`，`RuntimeLibrary=MultiThreaded[Debug]`（静态 CRT） |
| 包含目录 | `.\`、`..\`、`.\3rdparty\minhook\include`；MinHook 的 `.c` 在工程内编译（PCH 为 `NotUsing`） |
| 链接库 | `dwmapi` `shlwapi` `Psapi` `DbgHelp` `Ntdll`、`base(_d).lib`、`libInjecter.lib` |
| 导出 / 后置 | `ModuleDefinitionFile=Hook.$(Platform).def`（Win32 用 `Hook.Win32.def`，x64 用 `Hook.x64.def`）；`PostBuildEvent` 调 `upload.exe $(Configuration)_$(Platform)h` |
| 仅 Debug\|Win32 | `CustomBuildStep`：`taskkill /f /im StudentMain.exe` |

Release 开 `WholeProgramOptimization`；工程导入了 `masm.props/targets`，但没有 `.asm` 文件。
## 4. 目录结构

```text
Hook/
├─ Hook.vcxproj / .filters / .user      工程（Win32/x64 × Debug/Release）
├─ Hook.Win32.def / Hook.x64.def        导出表（Init / UnInit / Refush，按平台选择）
├─ dllmain.cpp                         DllMain：只保存 hInst
├─ exports.cpp                         导出函数实现
├─ Hooks.h / Hooks.cpp                 加载卸载、模块地址、特征码、API Hook、call 改写
├─ apidefines.h / .cpp                 函数原型、Original* 指针、UpdateRects、特征码结果
├─ ProcessFilter.h                     SystemProcessInformation 结果缓冲区的就地条目删除
├─ WindowFilter.h / .cpp               顶层窗口子类化（WM_DISPLAYCHANGE）
├─ helper.h / helper/helper.cpp        屏幕尺寸、脏矩形填充
├─ hook_guard.hpp                      Lifecycle 在途计数
├─ 3rdparty/minhook/                   MinHook 源码
└─ original_dll/                       仅 README 提及，本快照中不存在
```
## 5. 加载 / 卸载流程
### 5.1 `Init()` → `Load()`

```text
Init()  exports.cpp
 └─ Load()  Hooks.cpp
     1 InitModuleAddress()      取 StudentMain / libTDMaster / libTDDesk2 模块句柄
     2 OpenSharememory()        Open+OpenView "Global\ShareData"，校验 magic == 0x12345678
     3 InitPattern()            StudentMain 广播窗口化；libTDDesk2 的 call1 / call2
     4 InitDC()                 CreateCompatibleDC(NULL)
     5 InithBitmapVideoFrame()  CreateDIBSection(共享内存) → pPixelData
     6 InitGlobalHooks()        MH_Initialize + 39 个 API Hook（+ libTDMaster 3 个）
     7 WindowFilter::Install()  枚举本进程顶层窗口，挂过滤过程
     8 LoadCalls()              读两处 call 目标，改成 Hook_sub10020710
     9 pSharememoryData->pid = GetCurrentProcessId(); markLoaded(); Loaded = true
```

各步失败时的行为（代码事实）：

| 步骤 | 失败时 |
| --- | --- |
| `OpenSharememory` | 返回 false；内部 `CloseSharememory` 清理，但**不写** `Lasterror` |
| `InitPattern` | 只校验模块非空；特征码没命中也返回 true（地址留 `nullptr`） |
| `InitDC` / `InithBitmapVideoFrame` | 返回 false；已创建的 DC 不回滚 |
| `InitGlobalHooks` | `assert(0)`（Debug）、`Lasterror=1002`；已建的 MinHook 状态不回收 |
| `WindowFilter::Install` / `LoadCalls` | 恒返回 true（内部失败被忽略） |

结论：`Load()` 是“顺序执行 + 提前返回”，没有统一回滚；除第 6 步外失败都不写 `Lasterror`，
所以 `Init()` 可能返回 0（成功）。而 Core 只把 0 当成功（`Core/main/Injecter.cpp`），
共享内存或位图失败时控制端会误判注入成功。
### 5.2 MinHook 安装

- `MH_Initialize()` → 逐个 `MH_CreateHook()`（ntdll 用 `MH_CreateHookApi`）→ 最后一次性 `MH_EnableHook(MH_ALL_HOOKS)`。
- 任一步失败跳到 `FAILED`：Debug 下 `assert(0)`，置 `Lasterror=FAILED_TO_HOOK(1002)`，返回 false。
- 失败路径不调 `MH_Uninitialize()`，重试会因 `MH_ERROR_ALREADY_INITIALIZED` 一直失败。
- `libTDMaster` / `libTDDesk2` 任一存在时，把 `pSharememoryData->type` 覆盖为 `ControlerType::Mythware`。
### 5.3 `UnInit()` → `UnLoad()`

```text
UnInit()  exports.cpp（恒返回 TRUE）
 └─ UnLoad()  Hooks.cpp
     1 WindowFilter::Uninstall()    还原仍在过滤的窗口过程
     2 Mythware_only::UpdateRect = nullptr
     3 UnLoadCalls()                两处 call 目标还原
     4 UnInitGlobalHooks()          MH_DisableHook(ALL) → MH_Uninitialize → 清 Original* → disableAndDrain()
     5 UnInithBitmapVideoFrame()    解绑并删除 DIB
     6 UnInitDC()                   DeleteDC
     7 CloseSharememory()           CloseView/Close，pSharememoryData、pPixelData 置空
```

每个 detour 入口都用 `EXTERN_GUARD`（`hookrt::Lifecycle::Guard`：构造时 `in_flight_+1` 并记下 `active`（即 `loaded_`），析构减一），卸载时不会在调用中途释放 DLL；但 `disableAndDrain()` 在 `MH_Uninitialize()` **之后**才等待归零，
与 `hook_guard.hpp` 注释要求的“先摘 detour、再 drain、最后释放”相反；`UnLoad()` 也不复位 `Loaded`（见 §12）。
### 5.4 导出函数

| 导出 | 签名 | 语义 |
| --- | --- | --- |
| `Init` | `DWORD __stdcall Init()` | `Load()` 成功返回 0；失败返回 `Lasterror`（可能仍是 0） |
| `UnInit` | `BOOL __stdcall UnInit()` | 执行 `UnLoad()`，恒返回 TRUE |
| `Refush` | `ULONG_PTR __stdcall Refush(RemoteArg*)` | `type` 见 `Public/ShareMemory.h`：`REFLUSHALLOWWINDOW(0)` 把 `AllowWindowed` 写进 StudentMain 特征码 +16 处；`UPDATEMODIFYVIDEORECT(1)` 重设全屏脏矩形并重建 DIB；`PUSHFILTERPROCESS(2)` 追加 `arg1` 指向的过滤进程名；`GETFILTERPROCESS(3)` 返回 `arg1` 索引的过滤项；`REMOVEFILTERPROCESS(4)` 目前仍走 `GetFilterProcessName`，不会删除（§12.14） |

`RemoteArg{ type, arg1, arg2 }` 由 Core 在目标进程分配后以指针传入（`RemoteCall(..., "p", ...)`）。

导出名必须固定为 `Init`/`UnInit`/`Refush`（`Core` 按这三个字符串 `GetProcAddress`）。
`exports.cpp` 用 `extern "C"` 取消 C++ 名字修饰，工程再按平台选择 `.def`：

| 平台 | 实际符号 | `.def` 导出名 |
| --- | --- | --- |
| Win32 | `_Init@0` / `_UnInit@0` / `_Refush@4` | `Init=_Init@0 @1` 等别名 |
| x64 | `Init` / `UnInit` / `Refush` | 原名 `Init @1` 等 |

这样既避免 `.def` 的 `Init` 同时匹配 `base.lib` 里 `FrameworkThread::Init` 等符号（LNK4022/LNK2001），又保证两种位数下导出名一致。
## 6. 已安装 Hook 一览

代码实际安装 39 个 API Hook（38 个 `MH_CreateHook` + 1 个 `MH_CreateHookApi`），
`libTDMaster` 存在时再加 3 个；此外有 2 处 `E8 call` 改写和 1 个窗口过程子类化。
README 的表只列了其中 5 项。

| 目标 | 方式 | 作用（开关） | 特征 / 偏移 |
| --- | --- | --- | --- |
| `gdi32!BitBlt` | MinHook | 源为屏幕 DC、目标为内存 DC 时，改从共享帧 BitBlt（`EnableModifyVideoStream`） | — |
| `libTDDesk2` 两处 `call sub_10020710` | 特征码 + `SetCallTarget` | `UpdateRects` 改成整屏一个矩形 | `call1`+44、`call2`+50（IDA 标注 `0x264`/`0x2C4`） |
| `user32!CreateWindowExW/A` / `SetWindowLongW/A` | MinHook | 新顶层窗口补挂过滤；`GWLP_WNDPROC` 交 `WindowFilter`，`GWL_EXSTYLE` 去 `WS_EX_TOPMOST` | — |
| `user32!SetWindowPos` | MinHook | 阻止置顶（`DisableControlerWindowTopmost`）；全屏子窗口贴合父客户区 | — |
| `user32!MoveWindow` | MinHook | `AllowWindowed` 时把全屏尺寸改成 1280×720 | — |
| `user32!SetForegroundWindow` / `SetFocus` / `BringWindowToTop` | MinHook | `DisableControlerWindowTopmost` 时返回成功但不生效 | — |
| `user32!SetCursorPos` / `mouse_event` / `SendInput` | MinHook | `DisableRemoteControl` 时吞掉 | — |
| `libTDMaster!HookLocalInputToRemoteHost` / `LockLocalInput` / `BeginSimulate` | MinHook（按导出名取址） | `DisableBlockInput` / `DisableRemoteControl` | 见 §12.8 |
| `kernel32!CreateProcessW` / `WinExec`、`user32!ExitWindowsEx` | MinHook | `DisableRemoteRun` 拦执行；`DisableRemoteShutdown` 时关机/重启/注销弹确认框 | — |
| `user32!EnumWindows` / `EnumChildWindows` / `GetWindow` / `GetTopWindow` / `WindowFromPoint` / `WindowFromPhysicalPoint` / `GetForegroundWindow` / `GetCapture`、`kernel32!CreateToolhelp32Snapshot` | MinHook | `FilterCheckedProcesses` 非 `ShowAll` 时按“窗口所属进程”过滤：`HideAll` 返回空 / NULL；`ShowList` / `HideList` 只放行 / 只隐藏 `FiltedProcess` 中的进程（见 §6.1） | — |
| `kernel32!Process32FirstW/NextW`、`Process32First/Next` | MinHook | 遍历 toolhelp 快照时跳过当前模式下应隐藏的进程条目；全部隐藏时返回 FALSE + `ERROR_NO_MORE_FILES`（见 §6.2） | — |
| `ntdll!NtQuerySystemInformation` | MinHook（`MH_CreateHookApi`） | `FilterCheckedProcesses` 为 `HideAll` 时直接 `STATUS_ACCESS_DENIED`；`ShowList` / `HideList` 时删改 `SystemProcessInformation` 结果链（见 §6.1） | — |
| `user32!SendMessageA/W` / `PostMessageA/W`、`kernel32!TerminateProcess` | MinHook | `DisableCloseProgram` 时吞 `WM_CLOSE` / `WM_DESTROY` / `WM_SYSCOMMAND+SC_CLOSE`，或让 TerminateProcess 返回 TRUE | — |
| `gdi32!CreateDCW`、`kernel32!LoadLibraryW/ExW`、`dwmapi!DwmEnableComposition` | MinHook | 前两个只转发；`DwmEnableComposition` 加载后恒返回 0 | — |
| 本进程顶层窗口过程 | `SetWindowLongPtr(GWLP_WNDPROC)` | 吞 `WM_DISPLAYCHANGE` | `WindowFilter`，非 API Hook |

所有 detour 先判 `IS_LOADED`（`Lifecycle::active() && pSharememoryData && pPixelData`），未加载时直接转原函数。
`Hook_BitBlt` 的递归保护 `bitBltHookActive` 已声明但从未置 true，实际是空操作。
### 6.1 进程过滤（FilterCheckedProcesses）

`ShareMain::FilterCheckedProcesses` 控制“受控端软件能看到哪些进程 / 窗口”：

| 模式 | 语义 |
| --- | --- |
| `ShowAll` | 全部显示，各 Hook 直接转发 |
| `ShowList` | 只显示 `FiltedProcess` 中列出的进程，其余隐藏 |
| `HideList` | 只隐藏 `FiltedProcess` 中列出的进程 |
| `HideAll` | 全部隐藏（沿用原来的空 / NULL / `STATUS_ACCESS_DENIED`） |

- 过滤表 `FiltedProcess`（`Hook/Hooks.cpp` 全局变量）由 `Refush(PUSHFILTERPROCESS, arg1)` 追加；`REMOVEFILTERPROCESS` 目前仍误调 `GetFilterProcessName`（§12.14）。Main 侧只有列表控件，还没有推送逻辑；`ShareMain` 构造函数把模式初始化为 `ShowAll`。
- 匹配规则：过滤值允许带路径（先用 `FilePathApartFileName` 取文件名），再与进程名做大小写不敏感的完整比较（`CompareStringOrdinal`），不做子串匹配。进程名统一走 `win32::GetProcessName`（`Base/win32/process_util.cpp`，本次修正了它返回带 NUL 填充、`size()` 不对的问题）。
- 进程列表：`Hook_NtQuerySystemInformation` 只处理 `SystemProcessInformation`；删除条目由 `Hook/ProcessFilter.h` 的 `ProcessFilter::RemoveEntries` 完成（改链 + 修正 `ImageName.Buffer` + 同步 `ReturnLength`）。过滤后没有任何条目时返回 `STATUS_ACCESS_DENIED`（`ShowList` 没有命中时也走这里）。
- 窗口：`EnumWindows` / `EnumChildWindows` 用过滤回调跳过隐藏窗口；`GetTopWindow` 与 `GetWindow`（`GW_HWNDNEXT` / `GW_HWNDPREV` / `GW_HWNDFIRST` / `GW_HWNDLAST` / `GW_CHILD`）会沿链继续找下一个可见窗口，避免调用方的遍历被隐藏窗口截断；`WindowFromPoint` / `WindowFromPhysicalPoint` / `GetForegroundWindow` / `GetCapture` 命中隐藏进程时返回 NULL。窗口按其所属进程的**进程名**判定（`GetWindowThreadProcessId` + `GetProcessName`），没有窗口级过滤。
- toolhelp：`CreateToolhelp32Snapshot` / `Process32First*` / `Process32Next*` 见 §6.2。
- 取不到进程名（权限不足、进程已退出等）按“空名字”处理：`ShowList` 会隐藏它，`HideList` 会放行它。
- 当前进程不特殊对待：`ShowList` 下列表里没有 StudentMain 时，它自己的窗口也会从自己的枚举里消失（会连累依赖这些 API 的自身逻辑），需要时把 StudentMain 加进列表或改用 `HideList`。
- `FiltedProcess` 没有同步保护，而这些 Hook 可能在任意线程被调用；Core 接入推送前需要补锁（§12.14）。
### 6.2 Toolhelp 快照（CreateToolhelp32Snapshot / Process32First/Next）

- `Hook_CreateToolhelp32Snapshot`：`HideAll` 直接返回 `NULL`；列表模式下，**指定单个进程**的快照命中隐藏进程时返回 `INVALID_HANDLE_VALUE`，全量快照（`th32ProcessID == 0`）照常创建。
- 全量快照的条目由 `Hook_Process32FirstW/NextW`（`Process32First/Next`）在遍历时逐条过滤：命中隐藏的条目不返回；全部被隐藏时 `Process32First*` 返回 FALSE 并置 `ERROR_NO_MORE_FILES`（`ShowAll` 直接转发，`HideAll` 直接返回 FALSE）。`Process32First` 被隐藏后必须改用 `Process32Next` 继续找，不能重复调用 `Process32First`（它永远返回同一条）。
- `CreateToolhelp32Snapshot` 内部会通过 `NtQuerySystemInformation(SystemProcessInformation)` 取进程列表，而这个函数同样被 Hook 过滤。因此 `ShowList` 下一个进程都不匹配时，创建全量快照本身就会失败（`ERROR_ACCESS_DENIED`）；能匹配时快照可能已经是过滤后的子集，`Process32*` 会再过滤一次（结果相同）。
- 单进程快照的 `Thread32*` / `Module32*` 等不属于“进程列表”范围，没有做过滤。
## 7. 采集编码链与脏矩形改写

```text
sub_100157C0（采集线程主循环）
  ├─ 事件分支 sub_10021AC0 → sub_100144D0(Rect)
  ├─ 超时分支 sub_10020710(UpdateRects) → sub_100144D0
  └─ 旁路    sub_10013870
sub_100144D0（编码入口）→ sub_10013B40（脏矩形求交/并集 → 逐块编码）
       └─ 帧头 CopyRect(frame+0x0C, this+0xF0)
```

| 改动点 | 做法 | 结果 |
| --- | --- | --- |
| `sub_100157C0+0x264`、`+0x2C4` 两处 `call sub_10020710` | `GetPatternAddr(libTDDesk2, call1, 44)` / `(call2, 50)`，再 `SetCallTarget` 指向 `Hook_sub10020710` | 不调原函数，把 `UpdateRects` 覆盖为 `{count=1, rects[0]={0,0,屏宽,屏高}}` |

- `UpdateRects` 定义在 `apidefines.h`：`{ DWORD count; RECT rects[200]; }`，`sizeof = 3204 (0xC84)`；`count == 0` 时编码器直接跳过。全屏矩形由 `helper/helper.cpp` 的三级探测（`GetScreenSizeByDC` → `Enum` → `Enum2`）算出，`FillDispDXGIFullRefresh` 只写 `rects[0]` 并置 `count=1`。
- 代码里没有 `0x264`/`0x2C4` 常量，它们是 README/IDA 对 `sub_100157C0` 的标注；实际定位靠特征码 + 44/50。
- 两处用不同特征码是必须的：`call1+50` 落在下一条指令上（libInjecter 回归用例断言该处不是 `E8`），`SetCallTarget` 会静默失败。
- 屏幕尺寸变化后 Core 调 `Refush(1,0,0)`：重设全屏矩形 + 按新宽高重建 DIB（`pPixelData` 随 `CreateDIBSection` 重新指向共享内存）。
## 8. WindowFilter 机制

- **安装与挂接**：`Load()` 中在 API Hook 启用之后、`markLoaded()` 之前调 `Install()`，`EnumWindows` 按本进程 PID 过滤后逐个挂接。此时 `EnumWindows` 已被 Hook，但 `Lifecycle` 尚未 `markLoaded`，detour 走原函数，枚举正常；挂接时先读旧过程 → 登记到 `g_windows` → `SetWindowLongPtrW(GWLP_WNDPROC, &FilterWindowProc)`，并发被改则以实际返回的旧过程为准。之后新建的窗口由 `Hook_CreateWindowExW/A` 成功后 `OnWindowCreated` 补挂（只处理顶层窗口）。
- **防顶掉**：`Hook_SetWindowLongW/A` 遇到 `GWLP_WNDPROC` 交给 `OnSetWindowProc`：记录对方过程但不真正替换，返回 TRUE；对方过程仍会收到其它消息。
- **语义**：`WM_DISPLAYCHANGE` 直接返回 0（不调原过程）；`WM_NCDESTROY` 先注销再转发；其它消息 `CallWindowProcW` 转发。
- **范围**：只处理 `GWL_STYLE & WS_CHILD == 0` 的顶层窗口（系统只向顶层窗口广播该消息）。
- **卸载与限制**：`Uninstall()` 快照后逐个还原，当前过程已不是 `FilterWindowProc` 的直接注销，还原失败则保留登记并继续转发（窗口不会被打死）；不经过 `CreateWindowEx*` 创建的窗口（部分 `CreateDialog*`）不会补挂；`SetWindowProcRaw` 用 `OriginalSetWindowLongW` 绕开自身 Hook，避免回环。
## 9. 共享内存帧契约

```text
偏移 0                            ShareMain（x86 36 字节 / x64 40 字节）
偏移 (sizeof(ShareMain)+3)&~3    像素：Width × Height × 24bpp，BGR，自上而下
总容量 = sizeof(ShareMain) + SHMSIZE(0x4000000)，由 Core 创建
```

- 名字 `Global\ShareData`、`magic = 0x12345678`；Hook 只 `Open` 不 `Create`，打不开或 magic 不符即 `Init` 失败。
- Hook 用 `CreateDIBSection(hVideoFrameDCMem, &bmi, DIB_RGB_COLORS, &pPixelData, SharedMemory.Get(), align4(sizeof(ShareMain)))` 直接把共享内存当像素缓冲，`SelectObject` 后 `BitBlt` 从这里取图；位图参数固定 24bpp、`BI_RGB`、`biHeight = -Height`（自上而下），行距为 4 字节对齐的 `((Width*3+3)&~3)`，与 Core 的 `ShareFrameStride` 一致。
- Hook 只消费 `Width`、`Height` 和开关；`format`、`dataSize`、`generation`、`Stride` 不读（帧始终按 24bpp RGB 解释）。
- `Load()` 末尾把 `pSharememoryData->pid` 写成被注入进程自己的 PID；`Public/ShareMemory.h` 的字段注释却写作“控制端进程 ID”，两者语义不同，见 `docs/10-shared-source.md` 第 1.2 节。

开关的消费方：

- **画面**：`EnableModifyVideoStream` → BitBlt；`AllowWindowed` → `Refush(0)`、`SetWindowPos`、`MoveWindow`。
- **窗口 / 置顶**：`DisableControlerWindowTopmost` → `SetWindowPos`、`SetWindowLong*`、`SetForegroundWindow`、`SetFocus`、`BringWindowToTop`。
- **输入 / 远程**：`DisableBlockInput` → libTDMaster 三个 detour；`DisableRemoteControl` → `SetCursorPos` / `mouse_event` / `SendInput` / `BeginSimulate`；`DisableRemoteRun` / `DisableRemoteShutdown` → `CreateProcessW` / `WinExec` / `ExitWindowsEx`。
- **进程 / 关闭**：`DisableCloseProgram` → `SendMessage*` / `PostMessage*` / `TerminateProcess`；`FilterCheckedProcesses` → `Enum*` / `GetWindow*` / `WindowFrom*` / `GetForegroundWindow` / `GetCapture` / `CreateToolhelp32Snapshot` / `Process32First*` / `Process32Next*` / `NtQuerySystemInformation`，按模式只显示 / 只隐藏 / 全部隐藏（§6.1、§6.2）。
## 10. 与其他模块的接口

| 对方 | 接口 | 约定 |
| --- | --- | --- |
| Core / Main | `RemoteLoadLibrary` + `RemoteGetProcAddress` + `RemoteCall` | 导出 `Init`/`UnInit`/`Refush`；注入失败由 Core 的 `CleanInjectControler` 回滚 |
| Core（共享内存） | `Global\ShareData`、`Refush(1,0,0)` | Core 创建并写帧；Hook 只读并回写 `pid`；屏幕尺寸变化后由 Core 触发重建 |
| `Public/ShareMemory.h` | `SHMNAME`、`SHMSIZE`、`MAGIC`、`ShareMain`、三段特征码宏 | 字段顺序/类型一变，Core 与 Hook 必须同时重编译 |
| `libInjecter` | `GetPatternAddr` / `GetCallTarget` / `SetCallTarget` / `LocalWriteMemory` | 只用这 4 个；`IAT.*` 当前未被调用（仅 include） |
| `libTDDesk2.dll` | 两处 `E8 call` | 特征码 + 偏移定位，版本一变即失效 |
| `libTDMaster.dll` | 3 个导出（按名字取址） | 不存在则跳过，不影响其它 Hook |
## 11. 构建与验证

```bat
MSBuild Hook.sln /t:Hook /p:Configuration=Release /p:Platform=x86
MSBuild Hook.sln /t:Hook /p:Configuration=Debug   /p:Platform=x64
```

`Hook.sln` 的平台名是 `x86`/`x64`（工程内为 `Win32`/`x64`），并包含 `Base`、`libInjecter` 两个依赖工程。
端到端用例在 `Temp\e2e\`：假 `libTDDesk2.dll` + `Local\ShareData` + 改过共享内存名的 `Hook_test.dll`，
`test.exe` 依次调用 `Init()` / `UnInit()`，覆盖：载入前窗口被过滤、载入后新窗口被过滤、
应用自行 `SetWindowLongPtr(GWLP_WNDPROC)` 后过滤保持且新过程仍收到其它消息、卸载后窗口过程还原且新窗口不再被过滤。

```text
Init() = 0 (0 = ok)
loaded   : display=0 ret=0     // 载入前创建的窗口，载入后 WM_DISPLAYCHANGE 被拦截
unloaded : display=1 ret=123   // 卸载后原窗口过程恢复、消息恢复投递
RESULT: PASS
```

导出自查：`dumpbin /exports Run\Debug_Win32\Hook.dll` 和 `Run\Debug_x64\Hook.dll` 都应看到导出名 `Init`、`UnInit`、`Refush`（Win32 内部别名为 `_Init@0`/`_UnInit@0`/`_Refush@4`，x64 为原名）。
## 12. 注意事项与风险

1. **版本特征码**：三段特征码都是极域特定版本的字节序列。学生端升级后 `GetPatternAddr` 返回 `nullptr`，而 `InitPattern` / `LoadCalls` 仍返回 true → `Init()` 报成功、实际什么都没改；`Refush(0)` 会因地址为空返回 FALSE，可当弱信号。
2. **失败不置错**：`Lasterror` 只在 `InitGlobalHooks` 失败时置 1002；`FAILED_TO_OPEN_SHAREDMEMORY(1001)` 定义了却从未使用，共享内存/DC/位图失败都会让 `Init()` 返回 0。
3. **无回滚**：`Load()` 中途失败不清理已开的共享内存、已建的 DC、已建的 MinHook；`MH_Initialize` 未 `MH_Uninitialize` 会让重试永远失败。
4. **卸载顺序**：`MH_Uninitialize()` 早于 `disableAndDrain()`，若另一线程正停在 trampoline 里，可能在 trampoline 释放后继续执行。
5. **`Loaded` 不复位**：`UnLoad()` 结束后仍为 true，第二次 `Init()` 直接返回 true（不再开共享内存、不再装 Hook）；`UnInit()` 恒返回 TRUE，调用方无法感知。
6. **`CurrentProcessID` 从未赋值**（恒 0）：`Send/PostMessage*` 里 `pid != CurrentProcessID` 恒真，`DisableCloseProgram` 打开后连本进程窗口的 `WM_CLOSE` 也会被吞。
7. **`ScreenW`/`ScreenH` 从未赋值**（恒 0）：`IsFullScreen` 退化成 `x==0 && y==0`，`Hook_MoveWindow` 会把任何位于 (0,0) 的窗口改成 1280×720（`AllowWindowed` 打开时）；`Hook_SetWindowPos` 的窗口化分支还带 `type != Mythware` 判断，被写死的 `type = Mythware` 短路。`bitBltHookActive` 同样从未置 true，递归保护是空操作。
8. **libTDMaster detour 复用**：三个 detour 都指向 `Hook_TDMaster_LocalInputToRemoteHost`，`LockLocalInput` / `BeginSimulate` 在“未禁用”时调用的也是 `OriginalTDMaster_LocalInputToRemoteHost`，行为与名字不符（疑似复制粘贴漏改）。
9. **`Refush` 无 `EXTERN_GUARD`**：卸载竞态下 `type==1` 分支会解引用空的 `pSharememoryData`（`type==0` 分支有判空）。
10. **窗口判定**：`IsChildFilled` 的容差实为 72 像素（注释写“±1 像素”）；`Hook_SetWindowPos` 中 `X+Y+cx+cy <= 512` 的调用被直接吞掉（用于压 1×1 隐藏窗口，也会误伤小窗口）。
11. **32/64 位**：导出层已按平台拆分 `.def`，两种位数都导出 `Init`/`UnInit`/`Refush`；但 `WindowFilter` 与 `SetWindowLongW/A` Hook 仍是 32 位写法（x64 的 `SetWindowLongW` 只接受 32 位新值），x64 目标需改用 `SetWindowLongPtrW`；`ShareMain` 布局不同（x86 36 / x64 40 字节），Core 与 Hook 必须同位数。
12. **构建副作用**：四个配置的 `PostBuildEvent` 都调用 `upload.exe <配置>_<平台>h`（文件缺失会导致构建失败）；`Debug\|Win32` 还会 `taskkill /f /im StudentMain.exe`。
13. **占位与死代码**：`CreateDCW`、`LoadLibraryW/ExW` 只转发；`GetVideoSize`、`OriginalSetWindowLongPtr` 无调用方。
14. **过滤实现的范围**：`FiltedProcess` 没有同步保护，由 `Refush`（远程线程）增删、各 Hook 在任意线程读取，Core 接入 `PUSHFILTERPROCESS` 前需要补锁（可参考 `WindowFilter` 的 `CRITICAL_SECTION` 写法）。另外：`REMOVEFILTERPROCESS` 分支实际调用的是 `GetFilterProcessName`（`Hook/exports.cpp`），并不会删除；`RemoveFilterProcessName` 的索引从 1 开始，与 `GetFilterProcessName` 的 0 基不一致；进程名取自 `GetProcessName`，权限不足时会退化成“空名字”（`ShowList` 隐藏、`HideList` 放行），因此对高完整性进程的过滤不保证生效；`CreateToolhelp32Snapshot` 只过滤进程列表，`Thread32*` / `Module32*` 等不在范围内（§6.2）。
## 13. 参考文件

- `Hook/Hooks.cpp`、`Hook/Hooks.h`：`Load`/`UnLoad`、`InitGlobalHooks`、各 detour、`InitPattern`/`LoadCalls`
- `Hook/ProcessFilter.h`：`SystemProcessInformation` 结果缓冲区的就地条目删除
- `Hook/exports.cpp`、`Hook/Hook.Win32.def`、`Hook/Hook.x64.def`、`Hook/WindowFilter.cpp`、`Hook/hook_guard.hpp`
- `Hook/apidefines.h/.cpp`、`Hook/helper.h`、`Hook/helper/helper.cpp`、`Hook/Hook.vcxproj`、`Hook.sln`
- `Public/ShareMemory.h`、`Public/ShareMemory.cpp`、`docs/10-shared-source.md`
- `libInjecter/README.md`、`libInjecter/RemoteMem/{Pattern,call,IAT,remotememoryIO}.h`
- `Core/main/Injecter.cpp`、`Core/main/modifyvideostream.cpp`、`Core/main/main.cpp`、`Temp/e2e/{test,fake}.cpp`
## 附录：README / docs 与代码的差异

1. README 的 Hook 表只有 5 项；代码实际装 39 个 API Hook（+3 个 libTDMaster），输入、进程枚举、关机、消息等 Hook 均未列出。
2. README 说“特征码扫描、IAT 改写、E8 call 改写复用 libInjecter”；当前 Hook 只用 Pattern / call / `LocalWriteMemory`，`IAT.*` 未被调用（仅 include）；README 称“卸载时还原”，但 `Loaded` 不复位、`Init()` 失败仍可能返回 0、`Refush` 无守卫，校验章节只覆盖成功路径。
3. README 目录树里的 `original_dll/` 在本快照中不存在；另有未提及的空目录 `asm/`。
4. README 的 `sub_100157C0+0x264/+0x2C4` 只是 README/IDA 标注，代码中不存在这两个常量（实际是特征码 +44/+50）。
5. `Public/ShareMemory.h` 的 `pid` 注释是“控制端进程 ID”，实际写入的是被注入进程 PID；`docs/10-shared-source.md` 已按实际写入说明。

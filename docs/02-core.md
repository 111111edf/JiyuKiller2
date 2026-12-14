# Core 模块技术文档

> 基线：工作区当前源码（`机房工具箱2.0.sln`，VS2022 / v143）。结论以代码为准；`Core/README.md` 的过时描述在 §9.2 单列。

## 1. 定位与职责

`Core` 是机房工具箱 2.0 的**公共核心静态库**（`StaticLibrary` → `Core.lib`），由 `Main` 链接进 `Main.exe`。它把"对电子教室（极域）受控端的操作"集中在一处：共享内存与注入会话、功能开关、画面改写、Mythware 报文收发，以及一批通用工具。

| 属于 Core | 不属于 Core |
| --- | --- |
| 共享内存 / 注入会话的建立与清理（`main/Injecter.cpp`） | 注入 DLL 的内部实现（`Hook/` → `Hook.dll`） |
| 功能开关、服务停止、全屏窗口处理（`main/main.cpp`） | 视频解码、音频输出（`Media/` 的 `FFPlayer`） |
| 画面改写：把替代画面写进共享内存帧（`main/modifyvideostream.cpp`） | 界面、设备列表、配置持久化（`Main/`） |
| Mythware COMD / MESS 报文组装与 UDP 发送（`main/NetWork.cpp`） | 抓包资料与反向工程脚本（`Core/temp/`） |
| 工具：路径、快捷键、字符串表、ZIP、ICMP 扫描、定时器、VM 检测 | 第三方 zip/unzip 实现（`Core/third_party/miniz`） |

## 2. 在系统中的位置

```text
Main.exe（UI 进程，Win32 / x64）
 ├─ 链接 Core.lib
 │    ├─ Media.lib ─────────────── FFPlayer（Core 不直接持有 FFmpeg）
 │    ├─ Base.lib / Base 源文件 ── win32、network、util 基础设施
 │    ├─ libInjecter.lib ───────── RemoteMemory：远程加载 DLL / 远程调用
 │    ├─ Logger/LiteLog.hpp ────── header-only 日志
 │    ├─ Public/ShareMemory.cpp ── 直接编入 Core.lib
 │    └─ Core/third_party/miniz ── zip/unzip 编入 Core.lib
 ├─ 运行期 RemoteLoadLibrary(<模块目录>\Hook.dll) 注入学生端进程（Hook.dll 不链接 Core）
 └─ 运行期通过 Core 的 UDP 端点向学生机发 COMD / MESS 报文
```

跨进程只有两条通道：共享内存 `Global\ShareData`（`ShareMain` 配置 + 24bpp 帧，Core 写 / Hook 读），以及 Win32 消息（`WM_ONVIDEOFRAME` 等，Core → `Main::hWnd`）。`Hook` 与 `Core` 只共享 `Public/ShareMemory.h` 的布局和 `Core/build/defines.h` 的消息号，不存在链接关系；改动布局或消息值必须同时重编译两侧。

## 3. 构建属性

| 项目 | 取值 | 出处 |
| --- | --- | --- |
| 工程 / GUID | `Core/Core.vcxproj`，`{79ba7704-13ed-40b3-ab6a-88c056cfa3dd}` | `Core.vcxproj:24` |
| 配置类型 / 平台 | `StaticLibrary`；Debug·Release × Win32·x64 | `Core.vcxproj:3-54` |
| 工具集 / SDK | `v143`，`WindowsTargetPlatformVersion 10.0` | `Core.vcxproj:26,32` |
| C++ 标准 / 字符集 | `stdcpp17`；`Unicode` | `Core.vcxproj:97,33` |
| 运行库 | Debug `MultiThreadedDebug`；Release `MultiThreaded`（静态 CRT） | `Core.vcxproj:96,116` |
| 输出 | Debug `$(SolutionDir)Lib\$(Platform)_d\`；Release `$(SolutionDir)Lib\$(Platform)\` | `Core.vcxproj:74-88` |
| 产物 | `Lib\Win32\Core.lib`、`Lib\Win32_d\Core.lib`、`Lib\x64\Core.lib`、`Lib\x64_d\Core.lib` | 同上 |
| 中间目录 | `$(SolutionDir)Temp\Core\$(Platform)\$(Configuration)\` | `Core.vcxproj:75` |
| 包含目录 / 宏 | `.\`、`..\`、`.\third_party\miniz`；Win32 带 `WIN32`，Debug 带 `_DEBUG`、Release 带 `NDEBUG`，均带 `_CONSOLE` | `Core.vcxproj:95,93` |
| 编译选项 | `/utf-8`、`/W3`、`SDLCheck`、`ConformanceMode`、`StreamingSIMDExtensions`；Release 另有 `WholeProgramOptimization`、`IntrinsicFunctions` | `Core.vcxproj:89-164` |

静态库没有链接步骤，`<SubSystem>Console` 不影响最终产物；`build/` 是配置头目录，不是产物目录。四种组合的 `Core.lib` 当前均存在于 `Lib/`（Debug Win32 2026-12-02，x64_d 2026-12-01）；本文未重新构建，以免写 `Lib/`、`Temp/`。

## 4. 目录结构

| 路径 | 内容 | 备注 |
| --- | --- | --- |
| `Core.vcxproj` / `.filters` / `.user` | 工程、筛选器、本地调试设置 | `.user` 不入库 |
| `base_config.h` / `base_export.h` / `core.h` / `Strdef.h` | 配置入口 / 导出宏 / 聚合头 / 混淆字符串与 `DLLNAME` | `core.h` 全库无引用 |
| `build/` | `build_config.h`（OS 判定）、`defines.h`（错误码、`WM_*`、缩放宏）、`winsdk_config.h`、`stdafx.h/.cpp` | 预编译头未启用 |
| `main/main.h` | 对外接口、全局状态、`ShareFrameStride`、`Mythware::*` 报文结构 | 契约集中处 |
| `main/main.cpp` / `vars.cpp` | `kFeatureBindings`、功能开关、服务停止、提权、全屏窗口 / 全部全局变量与默认值 | 见 §6.1/6.2 |
| `main/CallBacks.cpp` | 低级键盘钩子、快捷键匹配、2500ms 复位定时器 | `WH_KEYBOARD_LL` |
| `main/ControleeCleanup.h/.cpp` | `KillSBZMjfglzs()`：残留进程与 `zmserv` 服务清理 | 注入前可用 |
| `main/ErrorText.h/.cpp` | `CORE_*` / Windows 异常码 → 中文文案 | 全局函数 |
| `main/Injecter.cpp` / `NetWork.cpp` / `modifyvideostream.cpp` | 共享内存与注入 / UDP 与报文 / 画面改写 | 见 §6.3-6.5 |
| `main/custom_util.h` | 兼容聚合头（转发 Cleanup、ErrorText、System） | 新代码用具体头 |
| `utils/Tool`、`System`、`UIAccess`、`FilePath` | 键名/时间/`CalcRect`、窗口枚举、提权与令牌、已知文件夹 | 见 §6.1/6.9 |
| `utils/CustomhKey`、`stringtable`、`NetWork_util`、`Protect`、`ThreadTimer`、`ZipUtils` | 快捷键序列、字符串表、ICMP 扫描、VM 检测、定时器线程、内存 ZIP | 见 §6.6/6.8/6.9 |
| `image/picture_util` / `third_party/miniz` / `temp/` | 缩放与裁剪 / zip-unzip 源码 / 抓包与分析资料 | miniz 只读 |

## 5. 核心数据与跨模块契约

### 5.1 `ShareMain` 与共享内存帧布局

`Public/ShareMemory.h:44` 的 `ShareMain` 依次为：`magic`（`0x12345678`）、`pid`、`generation`（`volatile LONG`）、`Stride`（`volatile LONG`）、`type`、`EnableModifyVideoStream`、`VideoStreamType`、`format`、`Width`、`Height`、`dataSize`（`UINT_PTR`）、`DisableControlerWindowTopmost`、`AllowWindowed` 及 6 个 `Disable*` 开关（含义见 §5.2）。

```text
共享内存名  Global\ShareData                 SHMNAME
容量        sizeof(ShareMain) + SHMSIZE       SHMSIZE = 0x4000000（64 MB）
偏移 0                             ShareMain
偏移 (sizeof(ShareMain) + 3) & ~3   24bpp 帧（CreateDIBSection 映射该文件映射）
每行字节数  ShareFrameStride(Width) = (Width * 3 + 3) & ~3
```

- 行距只有一处实现：`Main::ShareFrameStride(int)`（`main/main.h:100`）；`ShareMain::Stride` 只是记录值，读取方必须重算。`Hook` 侧用同一偏移创建 DIB（`Hook/Hooks.cpp:697`），两端行规则一致。
- `magic` 不匹配时 Core 用 placement new 重建 `ShareMain` 并写入屏幕宽高与 `Stride`（`Injecter.cpp:31-39`），随后 `InitBitmap()` 建 DIB 并清零整帧。
- 换尺寸（`ReLoadModifyVideoStreamTargetSize`）：`player.begin_resize()` → `generation` 自增（奇 = 写入中）→ 改宽高、重建 DIB、重绘静态图 → `generation` 自增（偶 = 稳定）+ `MemoryBarrier()` → `CustomRemoteCallRefush(1, ...)` 通知远端。
- `dataSize` 是 `UINT_PTR`，**32/64 位布局不同**；`Hook.dll` 必须与目标进程同位数，否则字段偏移错位。

### 5.2 `FeatureType` 与功能开关

`main/main.h:29` 定义 6 个功能；映射表 `kFeatureBindings` 只在 `main/main.cpp:60` 写一份：

| `FeatureType` | `ShareMain` 字段 | 本地状态 |
| --- | --- | --- |
| `DisableRemoteControl` | `DisableRemoteControl` | `Main::DisableRemoteControl` |
| `DisableBlockInput` | `DisableBlockInput` | `Main::DisableBlockInput` |
| `DisableControlerTopmost` | `DisableControlerWindowTopmost` | `Main::DisableControlerTopmost` |
| `DisableRemoteShutdown` / `DisableRemoteRun` | 同名字段 | 同名 |
| `DisableCloseProgram` | 同名字段 | 同名 |

新增功能只加一行：`SetFeatureofControler()`（`bool`/`DWORD` 两个重载）与 `ResumeSettings()` 都遍历此表。前置条件是 `TargetPID != 0` 且 `pShareProps != nullptr`，否则分别置 `CORE_CONTROLER_NOT_OPENED(201)` / `CORE_CONTROLER_NOT_INJECTED(202)` 并返回 false。

“进程过滤”不再走 `FeatureType` 表：`SetFilterCheckedProcessesMode(mode)`（`main/main.cpp`）把 `fcpsmode` 直接写进 `pShareProps->FilterCheckedProcesses`，Main 的下拉框 `cbFilterCheckedProcesses` 切换时调用它。四种模式（`ShowAll` / `ShowList` / `HideList` / `HideAll`）及其过滤表 `FiltedProcess` 的消费方都在 Hook 侧，见 `docs/08-hook.md` §6.1；Main 的过滤列表目前只有控件，尚未把勾选结果通过 `Refush(PUSHFILTERPROCESS, ...)` 推给 Hook。

### 5.3 COMD 报文（`Mythware::COMDPack*`）

信封固定 40 字节，`#pragma pack(push,1)` + `static_assert` 锁定：

| 偏移 | 字段 | 值 / 含义 |
| --- | --- | --- |
| `+0x00` | `magic` | `COMD = 0x434F4D44`（线上 `"DMOC"`） |
| `+0x04` / `+0x08` | `version` / `size` | `0x00010000` / guid 之后的字节数 = `payload_size + 13` |
| `+0x0C` | `guid` | 16 字节会话 GUID，每条事务由 `CoCreateGuid` 生成 |
| `+0x1C` | `protocol` | 常量 `20000`（`0x4E20`），含义未确认 |
| `+0x20` | `src_ip` | 发送端 IPv4，**网络字节序原始 4 字节**（`htonl(LocalIPv4For(target))`） |
| `+0x24` | `payload_size` | payload 字节数；`+0x28` 起为 payload，末尾 1 字节 `0x00` |

payload 以 12 字节公共前缀 `COMDPackPayloadPrefix`（`total_size` / `category` / `flags`）开头，之后按 `category` 分叉：

| 结构体 | `sizeof` | 关键偏移 | 说明 |
| --- | --- | --- | --- |
| `COMDPackShutdownPayload` | 541 | `cmdId` 0x0C、`delay` 0x10、`text_utf16` 0x1C（`WCHAR[256]`）、`pad` 0x21C | 关机/重启抓包（整包 582） |
| `COMDPackChatPayload` | 913 | `text_len` 0x0C、`text_utf16` 0x10（`WCHAR[448]`）、`pad` 0x390 | 第 4 字段是**字符数**，非命令号 |
| `COMDPackUrlPayload` | 1048 | `url_utf16` 0x14（`WCHAR[512]`）、`tail_pad[4]` 0x414 | `OpenUrl` |
| `COMDPackProgramPayload` | 860 | `path_utf16` 0x14、`args_utf16` 0x214、`show` 0x354、`tail_pad[4]` 0x358 | `OpenProgram` |
| `COMDPackLockInputPayload` | 40 | `lock_input` 0x10、`timer_flag` 0x14、`timeout` 0x18、`has_text` 0x1C、`pad[8]` 0x20 | `LockInput` |

`COMDcmdID`：`CloseWindow 0x02`、`LockInput 0x06`、`OpenProgram 0x0F`、`KillProgram 0x12`、`Reboot 0x13`、`ShutDown 0x14`、`ExitStud 0x15`、`OpenUrl 0x18`、`Force 0x10000000`（可与命令号或运算）。发送由 `static SendCOMDEnvelope()`（`NetWork.cpp:117`）统一组装，各 `SendCOMD*` 只填 payload；单个 UDP 报文上限 `kMaxUdpPayload = 1472`（`Base/network/socket.h:37`）。

URL / 程序 / 锁键鼠的字段顺序取自 `Core/temp/test.py` 的 `send_open_url` / `send_run_program` / `_send_comd_blackscreen_lock`，但那些函数用的是旧信封 `build_comd_command_ex`（GUID 后 16 字节：`cmd_code/cmd_id/payload_len/reserved`），与 Core 按抓包实现的 12 字节（`protocol/src_ip/payload_size`）不是同一版本；Core 还在这些 payload 前补了 `total_size`。逐字节回归时不要混用两套信封。

### 5.4 MESS 报文、黑屏与解锁

| 结构体 | `sizeof` | 说明 |
| --- | --- | --- |
| `MESSPackHeader` | 16 | `magic = MESS` / `sender_id = 1` / `rcpt_count = 1` / `dest_ip`（**网络字节序**，接收者过滤用） |
| `MESSPayloadMessage` / `MESSPack` | 848 / 864 | 聊天：`total_size / msg_type / category / field_1` + `WCHAR[416]` |
| `MESSPayloadBlackscreenBase` / `NoText` | 36 / 结构体 40、**线上 39** | `msg_type 0x20`、`start_flag`、`lock_input`、`timer_flag`、`timeout` 等；`NoText` 多 `pad[3]`，长度用 `offsetof(pad)+3` |
| `MESSPayloadBlackscreenStop` | 13 | `#pragma pack(1)`：`total_size 13 / msg_type 0x20 / start_flag 0x90000000 / tail 0x01` |

黑屏是**双路径**（见 `Core/temp/README.md` 的"黑屏命令的双路径之谜"）：MESS `msg_type=0x20` + `start_flag=0x80000000` 设置学生端黑屏窗口与 bit 0x20；COMD `case 0x06`（`SendCOMDLockInput`）真正锁键鼠。`Main` 的"黑屏"按钮两条一起发（`MainWindow.cpp:901-902`），解除只发 MESS 停止包（`start_flag=0x90000000`）。`SendMESSBlackscreen()`（`NetWork.cpp:278`）先**单播**到 `ipaddr : 5000+频道*512`（实测生效），再**组播**一份到频道会话端点，组播前 `SetMulticastInterface(目标同网段本机地址)` + `SetMulticastTTL(64)`；两个包内容相同且幂等，频道非法直接 false。

### 5.5 频道公式

`GetChannelEndpoint(BYTE channel, UINT32* mcastIp, WORD* port)`（`NetWork.cpp:51`）：

```text
channel ∈ [1, 32]
地址 = 225.2.{channel + 1}.1        0xE1020001 + (channel + 1) * 0x100
端口 = 5000 + channel * 512         kSessionBasePort 5000，步长 0x200
```

频道 1 → `225.2.2.1:5512`，2 → `225.2.3.1:6024`，32 → `225.2.33.1:21384`（`Temp/comdparse/test.cpp:200-205` 逐项断言）。`SetChannel(DWORD)` 只接受 1..32 并写入 `Mythware::Channel`（`vars.cpp:53` 默认 1），越界返回 false。聊天（`SendRemoteChat`）也发到会话端口，不再走 COMD 的 4705。

### 5.6 `WM_ONVIDEOFRAME`

`Core/build/defines.h:33`：`#define WM_ONVIDEOFRAME (WM_USER + 0x102)`（同处还有 `WM_SETOWNER = +0x100`、`WM_CONTROLERCRASH = +0x101`、`WM_ONFETCHDEVICE = +0x103`）。`OnModifyVideoStreamVideoFrame()` 每帧 `frameSeq++` 后 `PostMessageW(hWnd, WM_ONVIDEOFRAME, (WPARAM)Main::OnModifyVideoStreamVideoFrame, NULL)`（`modifyvideostream.cpp:237`）；`Main` 用 `wParam` 比对函数地址后刷新预览（`MainWindow.cpp:260-265`）。`Main/src/Common/CustomDefines.h:154` 只留注释、不重复定义。

## 6. 主要子系统

### 6.1 初始化与提权

- `Init()` 安装 `WH_KEYBOARD_LL` 钩子并返回 `hHook`；`UnInit()` 先 `DestroyModifyVideoStreamVideo()` 再卸载钩子。
- `StartBySystem(const wchar_t* = nullptr)`：要求当前已提权，`CreateSystemToken(MAXIMUM_ALLOWED)` 后 `CreateProcessWithTokenW(..., LOGON_NETCREDENTIALS_ONLY, GetCommandLineW() + L" --set-system", ...)`，以系统身份重启自身。
- `PrepareForUIAccess()`（`utils/UIAccess.cpp:29`）：无 UIAccess 时建 UIAccess 令牌并 `CreateProcessAsUserW` 重启、`ExitProcess(0)`；`Main` 在 `--set-system` 参数下调用（`Main/src/Common/CheckUIAccess.cpp:21-25`）。相关原语还有 `EnablePrivilege`、`HasSeTcbPrivilege`、`DuplicateWinloginToken`、`CheckForUIAccess`。
- `SetPauseControler(bool)`：`OpenProcess` → `ZwSuspendProcess` / `ZwResumeProcess`，成功才写 `Paused`。

### 6.2 功能开关与服务控制

- `SetFeatureofControler(type, bool|DWORD)`：查表、校验 `TargetPID`/`pShareProps`、写共享内存与本地状态；`ResumeSettings()` 按本地状态重发 7 个开关 → `SetEnableModifyVideoStream` → 必要时重载 `VideoSrc`。
- `SetTargetPID(DWORD)`：已注入先 `EndInjectControler()`；PID 无效（非 0）回滚；PID 0 表示取消；正常路径 `StartInjectControler()` 成功后 `ResumeSettings()`。
- `StopControlerService()`：停止并禁用 `TDFileFilter`、`TDNetFilter`，再结束 `MasterHelper.exe`、`ProcHelper64.exe`、`GATESRV.exe`；返回第一个真实失败码，全成功返回 `ERROR_SUCCESS`。
- `OnFullScreenWindowShow`：0 无动作 / 1 窗口化（1280×720）/ 2 `WM_CLOSE`（失败则隐藏）/ 3 挂起 / 4 结束；`SetOnFullScreenWindowShow` 同步 `ShareMain::AllowWindowed = !(val == 1)` 并启停 `EscapeCtrlRunner`。`SetDontCapture`、`SetSelfAllowTop` 分别调 `SetWindowDisplayAffinityEx`、启停 `AllowtopRunner`。
- `CloseControlWindow()` → `CustomEnumWindows(EnumWindowsProc)`：跳过自身、`explorer.exe`、`taskmgr.exe` 与非全屏窗口，按 `OnlyKillControler` 过滤；关闭项被禁用的全屏窗口进入 `OnControlerWindowShow()` 并调用 `KillSBZMjfglzs()`。

### 6.3 注入与远程调用

```text
SetTargetPID(pid) → StartInjectControler()
  Shm.Create(Global\ShareData, sizeof(ShareMain)+SHMSIZE)，失败则 Open
  → ShmView.OpenView(&Shm, true) → magic 校验/placement new
  → InitDC() → InitBitmap()（CreateDIBSection 映射帧）
  → OpenProcess(PROCESS_ALL_ACCESS) → hControler
  → RemoteLoadLibrary(<模块目录>\Hook.dll) → hRemoteDll
  → RemoteGetProcAddress("Init"/"UnInit"/"Refush") → CustomRemoteCallInit()（远端 0 = 成功）
```

失败时统一回滚到 `CleanInjectControler()`（DC/位图失败直接调用，注入或远程调用失败走 `_clean` 标签）：`CustomRemoteCallUnInit`、`UnInitBitmap/UnInitDC`、`ShmView.CloseView/Shm.Close`、清 `pShareProps` 与函数指针、`Injected = false`、必要时 `RemoteFreeLibrary` 并关闭 `hControler`。`CustomRemoteCallRefush(type,arg1,arg2,ret)` 在目标进程分配 `RemoteArg` 后 `RemoteCall(..., "p", 1, ...)`；`CustomRemoteCallInit(DWORD*)` 先用 `void*` 接返回值再截断，避免 64 位写栈越界。

### 6.4 屏幕改写

```text
来源：FFPlayer 解码帧 / 静态图片(GDI+) / 窗口截图(win32::CaptureWindow)
  → PixelData（32bpp BGRA）→ 24bpp BGR → CropImage → ScaleImage（1 = 拉伸，2 = 等比居中）
  → 整帧清零后按真实行距写入共享内存 DIB（letterbox 为黑）
```

- `WriteFrameToShare()`（`modifyvideostream.cpp:21`）要求 `TargetPID != 0`、`pShareProps`、`bits`、宽高 > 0、`type ∈ {1,2}`；像素数上限 20M；`ScaleImage` 只按 `dstW*3` 写，行距不等时先写紧凑缓冲再逐行 `memcpy`。
- 视频：`SetModifyVideoStreamVideoFromFile()` 设置 `FFPlayer::Options`（`BGR24`、共享内存宽高、`letterbox`、`DownloadToSystem`、`sync_to_pts`、`loop`、`enable_audio = false`、`external_buf = bits`、`external_stride = ShareFrameStride(Width)`、`external_size = stride*Height`），再回调/`open`/`start`。
- 静态图：GDI+ 解码后缓存原始 `PixelData`（`g_static_image` + `std::mutex`），换尺寸时重绘；截图路径清缓存。解码器：`SetEnableModifyVideoStream(true)` 用 `LoadLibraryW(<模块目录>\avcodec-61.dll)` 探测 `bDecoderAllExist` 后立即释放，缺失时 `CORE_MISSING_DECODER(304)` 并回退到静态图。

### 6.5 UDP 端点与报文发送

| 函数 | 职责 | 关键点 |
| --- | --- | --- |
| `InitSocket()` / `UnInitSocket()` | 创建 → `Bind(INADDR_ANY, DestPort)` → `Start()` / 停止线程并 `delete Socket` | 幂等；失败时 `Socket` 为 `nullptr`；**不调用 `WSACleanup`** |
| `BindPort(WORD)` | 未初始化只记录；运行中停→绑→启，失败回滚 | 现有旧端口缺陷，见 §9.1 |
| `SendUDPData` | 交给 `SendUDPPackageAsync` | 返回 false 时查 `Socket->GetSocketLastError()` |
| `SendCOMDEnvelope` / `SendMESSEnvelope`（均 static） | 40 字节头 + payload + 尾 / 16 字节头 + payload | 前者 `src_ip`、后者 `dest_ip` 用网络字节序 |
| `SendRemoteShutdown` / `SendCOMDChat` / `SendRemoteChat` | 关机重启、COMD 聊天、MESS 聊天 | 文本容量 256 / 448 / 416，超长直接 false |
| `SendCOMDOpenUrl` / `SendCOMDOpenProgram` / `SendCOMDLockInput` | 打开网页、运行程序、锁键鼠 | 路径 512、参数 160，单播到 `DestPort` |
| `SendRemoteBlackscreen` / `SendRemoteUnlockBlackscreen` | MESS 黑屏 / 解除 | 单播 + 组播双投递（§5.4） |

`LocalIPv4For(target)`（`NetWork.cpp:31`）选同网段本机地址，否则退回第一个；`SetDest()` 的 ip 是 `InetStringToNumber()` 的**主机字节序数值**，报文字段才是网络字节序，不可混用。`DestPort == 0` 时发送返回 `WSAEDESTADDRREQ`（`Base/network/datagram.cpp:224`）。

### 6.6 网段扫描（`utils/NetWork_util`）

`IsHostAlive(ip, timeout = 3000)` 做单地址 ICMP；`ScanIPRangeParallel(start,end,onHostAlive,onComplete,cancelFlag,threadCount)` 扫描闭区间，`threadCount == 0` 按 CPU 核数（上限 64，不超过地址数），工作线程复用 ICMP 句柄，`onComplete` 恰好一次；`ScanSubnet(ip, netmask, ...)` 排除网络/广播地址，`/31`、`/32` 直接 `onComplete(false)`，用 64 位运算避免回绕。单地址超时 200ms。`Main` 的设备扫描（`MainWindow.cpp:1076`）即调用 `ScanSubnet`，结果通过 `WM_ONFETCHDEVICE` 回 UI。

### 6.7 进程 / 服务清理

`KillSBZMjfglzs()`（`ControleeCleanup.cpp:37`）遍历进程快照：路径的"祖父目录"为 `Program Files (x86)` 且"祖父目录名 4 字符 + 文件名 9 字符"的进程，或其他位置文件名含 `jfglzs` / `przs` 的进程（跳过自身）；随后停止、禁用并删除 `zmserv` 服务。返回 false 只表示快照或服务管理器不可用，不代表没有清理。

### 6.8 保护与定时器

- `utils/Protect.*`：`GetHypervisorVendor`（CPUID 0x40000000）、`IsVMware`、`IsVirtualBox`、`IsVMwareByPCIDevice`（`VEN_15AD` / `VEN_80EE`）、`IsVMwareByProcess`（`vmtoolsd.exe` 等）、`IsVMBySMBIOSDirect`（`GetSystemFirmwareTable('RSMB')` 的 Type 1）。`IsVM()` 见 §9.1。
- `ThreadTimer`：构造即起线程，`interval` **单位毫秒**（默认 5），`pause/resume/setWorkStatus` 用条件变量，析构置 `stop` 并 `join`；`trigger()` 立即唤醒工作线程执行一次回调并重置周期等待（用于搜索防抖后的主动刷新）。`AllowtopRunner = ThreadTimer(WindowOnTop)`、`EscapeCtrlRunner = ThreadTimer(CloseControlWindow)`（`vars.cpp:22-23`），均为默认间隔。

### 6.9 ZIP / 字符串 / 路径工具

- `ZipUtils`：`ziputils_load_from_memory` / `_from_rc_resource` / `_extract_file`（`outData` 由 `malloc` 分配，调用方 `free`）/ `_add_file` / `_get_data`，底层 miniz + 自定义内存流 `ourmemory_t`。
- `StrTable` / `StrTableGroup`：按行解析 `表名 key="值"`，`Load` 有宽/MBCS 重载，`Get` 支持按名与按下标。`FilePath.cpp` 的 `_GetKnownFolderPathAlloc` 用 `SHGetKnownFolderPath` + `malloc`，返回缓冲由调用方 `free`。
- `Tool.h/.cpp`：`GetKeyNameByCode`、`GetCurrentTimeUs`、`MakeHash`（`std::hash` + `swprintf_s`，非加密）、`NormalizePath`（`GetFullPathNameW` + 小写）。

## 7. 依赖关系

| 方向 | 对象 | 用途 |
| --- | --- | --- |
| Core → | `Base/win32/*`（`process_util`、`services_util`、`win_util`、`dwm_util`、`picture_util`、`winntEx`） | 进程、服务、窗口、像素 |
| Core → | `Base/network/*`（`socket`、`datagram`、`network_util`） | `CustomDatagram`、`InetStringToNumber`、`EnsureNetworkInitialized` |
| Core → | `Media/media/media.h` | `FFPlayer`（只含头，不链 FFmpeg） |
| Core → | `libInjecter`（`libInjecter.h`、`RemoteMem/remotememoryIO.h`） | 远程加载、`RemoteCall`、远程内存 |
| Core → | `Logger/LiteLog.hpp` / `Public/ShareMemory.{h,cpp}` / `Core/third_party/miniz` | 日志（header-only）/ 共享内存（`.cpp` 编入本库）/ ZIP（5 个 `.c` 编入本库） |
| → Core | `Main`（`Main.vcxproj:215` 等含 `Core.lib`） | 全部对外接口，唯一链接方 |
| ≠ Core | `Hook`（只链 `base`/`libInjecter` 及系统库） | 只共享布局与消息号，不共享代码 |

## 8. 构建与验证

### 8.1 构建

```bat
call "F:\Program\MSVS\2022\Community\VC\Auxiliary\Build\vcvarsall.bat" x64
MSBuild Core\Core.vcxproj /p:Configuration=Release /p:Platform=x64
```

在 `机房工具箱2.0.sln` 中构建时 `$(SolutionDir)` 非空，产物落 `Lib\<Platform>[_d]\Core.lib` 与 `Temp\Core\<Platform>\<Config>\`；单独构建 `.vcxproj` 时落到 `Core\Lib\`、`Core\Temp\`。`Directory.Build.props` 只追加 OpenSSL 目录，Core 不使用 OpenSSL。

### 8.2 验证工具（`Temp/` 下）

| 工具 | 入口 | 覆盖内容 |
| --- | --- | --- |
| `Temp/comdparse` | `build.cmd` → `comd_test.exe` | 结构体尺寸、关机/聊天抓包逐字节比对、频道端点、各发送接口实际报文、超长拒绝 |
| `Temp/comdparse` | `build_live.cmd` → `live_test.exe` | 联机实测，编译**真实** `Core/main/NetWork.cpp` 与 `Base/network`，不复制逻辑 |
| `Temp/udpchat` | `build.cmd` / `build_before.cmd` | 早期 UDP 会话测试与旧 `NetWork.cpp` 对照（`before_NetWork.cpp`） |
| `Temp/mvstest` | — | 画面改写回归资料（含 `backup_originals`） |

```bat
Temp\comdparse\build_live.cmd <ip> <port> probe|chat|mchat|url|lock|black|blackmess|cycle|unlock|shutdown|reboot|replay [观察秒数] [频道]
```

`Temp/comdparse/final4.txt` 为"通过 88 项，失败 0 项"；`Temp/udpchat/out3.txt` 记录 `[FAIL] 套接字本地端口 == recvPort`，即 §9.1 的 `BindPort` 缺陷。注意 `live_test.cpp:127` 与 `Temp/udpchat/test.cpp` 仍引用已改名的 `Main::Port`、已删除的 `Mythware::Chat`，直接重建会失败。

### 8.3 回归检查点

1. 编译期 `static_assert`：`COMDPackHeader == 40`、`COMDPackShutdownPayload == 541`、`MESSPack == 864`、`MESSPayloadBlackscreenStop == 13`。
2. 频道 1/2/32 端点与 §5.5 一致；`SetChannel(0)`、`SetChannel(33)` 返回 false；COMD 头 `size == payload_size + 13`、`src_ip` 为本机同网段地址；MESS `dest_ip` 为网络字节序。

## 9. 注意事项与已知限制

### 9.1 代码层面的限制 / 缺陷

1. **`BindPort()` 运行中换端口绑的是旧端口**（README 的"待确认"仍成立，且可判定为缺陷）：`NetWork.cpp:94-98` 先 `Stop()`，再 `Bind(INADDR_ANY, DestPort)`，成功后才 `DestPort = port`，所以本机实际绑定的是**旧值**（首次多为 0 → 内核临时端口），只有发送目标端口变成新值；失败回滚时 `Bind(INADDR_ANY, oldPort)` 在旧值为 0 时还会换一个临时端口。抓包里的 63216 是教师端源端口，`main.h:149` 的"本机绑定端口固定 63216"在代码中不存在。修复方向：先按 `newPort` 绑定、成功后再写 `DestPort`，回滚用 `oldPort`；`Temp/udpchat/out3.txt` 已记录该失败。
2. **"同步发送"名不副实**：`SendUDPData()` 走 `SendUDPPackageAsync()`（IOCP 投递，`datagram.cpp:256`），true 只表示已提交内核；队列满时 `WSAEWOULDBLOCK`。界面/日志不应把返回值当作"对端已收到"。
3. **`SendCOMDPack` 并不存在**：`main.h:407,420` 与 `Core/README.md` 提到它，实际只有 `NetWork.cpp:117` 的 `static SendCOMDEnvelope()`；外部入口是 `SendRemoteShutdown` 与 `SendCOMD*` 系列。
4. **未建模命令**：`CloseWindow(0x02)`、`KillProgram(0x12)`、`ExitStud(0x15)` 无布局证据，但 `SendRemoteShutdown` 允许任意 `type` 并按 541 字节关机 payload 发送；`Main` 的 `REMOTE_CLOSEPROGRAM` 正是 `SendRemoteShutdown(ip, CloseWindow)`（自动补 `Force`），该组合未经抓包验证。
5. **黑屏 payload 细节**：`MESSPayloadBlackscreenNoText::pad` 默认仍是旧样本 `{0xA0,0x05,0x20}`，`SendRemoteBlackscreen` 发送前覆盖为 `01 00 00`（`NetWork.cpp:317-319`）；结构体 `sizeof` 为 40 而线上 39，长度必须用 `offsetof(pad)+3`。
6. **`static_assert` 未覆盖所有结构**：`MESSPayloadBlackscreenBase/NoText/Text`、`MESSPayloadMessage` 没有尺寸断言（README 说"所有尺寸与偏移"属过度表述），改动时需人工核对线上长度。
7. **`ThreadTimer` 默认间隔是 5 毫秒**：`AllowtopRunner` / `EscapeCtrlRunner` 用默认值构造，`resume()` 后每 5ms 调一次窗口置顶 / 全窗口枚举，CPU 与闪烁风险需注意，调用方应显式传毫秒值（`Main` 的 `new ThreadTimer(..., 1000, false)` 即为正确用法）。
8. **`IsVM(int type)` 返回值与探测结果无关**：`Protect.cpp:152-162` 使 `abs(ret)` 恒为 3/4，最终返回 `type == 114514`；判断虚拟机请直接用 `IsVMware*` / `IsVMBySMBIOSDirect` 系列。
9. **缩放模式宏与 `CalcRect` 编号相反**：`defines.h:16-18` 是 `不缩放 1`、`等比例缩放 2`、`拉伸 3`，`Tool.cpp:39-75` 却是 1 = 拉伸、2 = 等比、3 = 不缩放；三个宏全库无引用，画面路径只接受 1、2。
10. **`ShareMain` 的 32/64 位 ABI 差异**：`UINT_PTR dataSize` 之后的字段偏移随位数变化，跨位数注入必须在加载 `Hook.dll` 前校验目标进程位数（当前只校验 PID 有效性）。
11. **单例状态与线程假设**：全局只有一份 `Socket`/`Shm`/`pShareProps`，`Send*` 假设都在 UI 线程调用（`NetWork.cpp:17-18` 注释）；`BindPort` 重建套接字期间正在发送的报文可能丢失。`SetPauseControler` 失败时未 `CloseHandle(hProcess)`（`main.cpp:141-153`）。
12. **`UnInitSocket()` 不 `WSACleanup` 是刻意设计**：`EnsureNetworkInitialized()` 用 `std::call_once` 且无复位接口，任何 `WSACleanup` 都会让后续套接字永久 `WSANOTINITIALISED(10093)`。
13. **杂项**：`main\NetWork.cpp` 的 `<ClCompile>` 放在 `<ClInclude>` 的 ItemGroup 中（`Core.vcxproj:191`，构建无影响）；`core.h`、`CRASHEVENT`、`ZipUtils`、`StrTable`、`Protect` 在仓库内没有外部调用点。

### 9.2 `Core/README.md` 与代码不一致之处（以代码为准）

| README 说法 | 代码事实 |
| --- | --- |
| `BindPort()` 写入 `Main::Port`，运行中按新端口重建 | 符号是 `Main::DestPort`；运行中绑的是旧 `DestPort`（§9.1-1） |
| 目录树 `utils/NetWork.h/.cpp` | 实际为 `utils/NetWork_util.h/.cpp`（`Core.vcxproj:176,202`） |
| `Hook/helper/helper.cpp` 用 `CreateDIBSection` | 实际在 `Hook/Hooks.cpp:697` 的 `LoadBitmapFromShareMem()`；`Hook/helper/helper.cpp` 只负责刷新区域 |
| README 称 `SendCOMDPack()` 负责组装，又把它列入"只填 payload"的接口 | 无此符号；实际组装是 `static SendCOMDEnvelope()`，各 `SendCOMD*` 只填 payload（同一段里 `SendCOMDEnvelope` 与 `SendCOMDPack` 并存，自相矛盾） |
| "`static_assert` 锁定了所有尺寸与偏移" | 仅 COMD 各结构、MESS 头/聊天/解锁有断言，黑屏 payload 无 |
| "不使用 `.\`、`.\miniz` 这类隐式搜索路径" | 工程 include 目录就是 `.\;..\;.\third_party\miniz`（等价写法） |

另：`temp/` 是第三方研究资料而非 Core 自身文档；`Temp/comdparse`、`Temp/udpchat` 是验证工具，其中部分测试源码未跟上 `Main::Port → Main::DestPort`、`Mythware::Chat → MESS*` 的重命名。

## 10. 参考文件清单

- 工程与配置：`Core/Core.vcxproj`、`Core/Core.vcxproj.filters`、`Core/base_config.h`、`Core/Strdef.h`、`Core/build/defines.h`、`Core/build/build_config.h`、`Core/build/winsdk_config.h`。
- 业务主干：`Core/main/main.h`、`main.cpp`、`vars.cpp`、`Injecter.cpp`、`NetWork.cpp`、`modifyvideostream.cpp`、`CallBacks.cpp`、`ControleeCleanup.h/.cpp`、`ErrorText.h/.cpp`、`custom_util.h`。
- 工具与图片：`Core/utils/Tool.h/.cpp`、`System.h/.cpp`、`UIAccess.cpp`、`FilePath.cpp`、`CustomhKey.h/.cpp`、`stringtable.h/.cpp`、`NetWork_util.h/.cpp`、`Protect.h/.cpp`、`ThreadTimer.h/.cpp`、`ZipUtils.h/.cpp`、`Core/image/picture_util.h/.cpp`。
- 跨模块契约：`Public/ShareMemory.h`、`Public/ShareMemory.cpp`、`Hook/Hooks.cpp`、`Main/src/App/MainWindow.cpp`、`Main/src/Common/CheckUIAccess.cpp`、`docs/10-shared-source.md`。
- 分析与验证：`Core/temp/README.md`、`Core/temp/test.py`、`Core/temp/packdata.txt`、`Temp/comdparse/`（`build.cmd`、`build_live.cmd`、`test.cpp`、`live_test.cpp`、`final4.txt`）、`Temp/udpchat/`（`test.cpp`、`before_NetWork.cpp`、`out3.txt`）、`Base/network/datagram.cpp`、`Base/network/socket.h`。

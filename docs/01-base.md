# Base 模块技术文档

> 适用工程：机房工具箱 2.0（MSBuild / VS2022 / v143）。事实基准：`Base\base.vcxproj`、`Directory.Build.props` 与 `Base` 源码；与 README 冲突处一律以代码为准，见 9.2 节。
> 维护约定：修改 `Base` 的工程配置、公开头文件或第三方版本后，必须同步本文。

## 1. 定位与职责

`Base` 是机房工具箱 2.0 的最底层**静态库**，只提供与业务无关的机制：平台抽象、消息循环与任务模型、线程与同步、IOCP 网络 / HTTP / WebSocket、加密与 TLS、文件与路径、JSON 与 ZIP、Win32 系统封装、内存与生命周期工具。

- 命名空间统一为 `nbase`，Win32 专属 API 位于 `nbase::win32`（`Base\win32\process_util.h:13`）。
- 导出宏 `BASE_EXPORT` 在未定义 `COMPONENT_BUILD` 时展开为空（`Base\base_export.h:7-19`），即本库按静态库设计，没有 `dllexport` 语义。
- 本库不含任何业务概念：无 UI、无注入策略、无机房策略，只提供可被全仓库复用的机制。
- 聚合头 `Base\base.h` 按字母序列出 50 余个子模块头文件；但工程内**多数模块按需包含具体头文件**（如 `Main\src\App\MainThread.h:3` 只包含 `Base/thread/thread_manager.h`），目前只有 `UILib\ui_components\stdafx.h:27` 使用聚合头。

## 2. 在系统中的位置

### 2.1 上游依赖

| 上游 | 版本 / 形式 | 说明 |
| --- | --- | --- |
| MSVC v143 + Windows SDK | `10.0.22621.0` | `Base\base.vcxproj:236`、`:243` |
| C++ 标准库 / CRT | C++17，静态 CRT | `/MTd`（Debug）、`/MT`（Release） |
| OpenSSL | 3.5.9（vendored，静态库） | `Base\third_party\openssl\dist\<Platform>\<release_mt 或 release_md 或 debug_mtd>`；版本见 `opensslv.h:90` |
| zlib / minizip-ng / nlohmann json | 1.3.2 / 4.2.2 / 3.12.0 | `zlib.h:44`、`mz.h:17`、`json.hpp:62` |
| chrome atomicops / convert_utf / modp_b64 | 源码内嵌 | `Base\third_party\` 下同名目录 |
| Windows 系统库 | `ws2_32`、`iphlpapi`、`snmpapi`、`Netapi32`、`ntdll`、`Gdi32`、`Shell32`、`Comdlg32`、`Psapi`、`Ole32`、`OleAut32`、`Advapi32` | `Base\base.vcxproj:328` |

### 2.2 下游消费方

| 消费方 | 工程类型 | 与本模块的关系 | 证据 |
| --- | --- | --- | --- |
| `base` 自身 | StaticLibrary | 自身**不**消费 `base.lib`，只在目录内互相包含头文件 | — |
| `Core` | StaticLibrary | 使用 base 头文件与符号；作为静态库**不在自身构建期链接 base** | `Core\Core.vcxproj` 无 `base(_d).lib` 依赖项 |
| `Main` | Application / DynamicLibrary | 链接 `Core.lib` + `base_d.lib`(Debug) / `Base.lib`(Release) | `Main\Main.vcxproj:215`、`:297` |
| `Hook` | DynamicLibrary | 链接 `base_d.lib` / `base.lib` | `Hook\Hook.vcxproj:109`、`:140` |
| `cpltest` | Application | 链接 `base_d.lib` | `cpltest\cpltest.vcxproj:103` |
| `utils\examples` | Application | 链接 `base_d.lib` / `base.lib`，并显式列出 `libssl`/`libcrypto` | `utils\examples\examples.vcxproj:87-88` |
| `ui_components` | StaticLibrary | 仅包含 `base/base.h` 头文件 | `UILib\ui_components\stdafx.h:27` |

> 更正：任务描述中的“被 base、Core、Main、Hook 使用”不准确。`base` 不消费自身；`Core` 是静态库，只在最终链接（`Main`）时与 `base` 一起出现；显式链接 `base(_d).lib` 的是 `Main`、`Hook`、`cpltest`、`examples`。

### 2.3 调用关系

```text
   third_party(zlib/minizip-ng/json/openssl/modp_b64/convert_utf/chrome atomicops)
                              │ 编译进 base.lib
   Windows SDK / CRT / 系统库 ─┴─► Base (base.lib / base_d.lib)
                                    │
        ┌──────────────┬────────────┴─────────┬──────────────┐
        ▼              ▼                      ▼              ▼
      Core          Hook                 cpltest        examples
    (静态库)     (DLL，直接链接)      (EXE，直接链接)  (EXE，直接链接)
        │
        ▼
      Main (EXE/DLL) ── 同时链接 Core.lib 与 base(_d).lib
```

## 3. 构建属性

| 属性 | 值 | 位置 |
| --- | --- | --- |
| 工程文件 / 类型 | `Base\base.vcxproj` / `StaticLibrary` | `:240`、`:247`、`:254`、`:262` |
| 平台与配置 | `Win32`、`x64` × `Debug`、`Release` 共 4 组 | `:3-19` |
| 工具集 / SDK | `v143` / `10.0.22621.0`；字符集 `Unicode` | `:236`、`:243`、`:242` |
| 语言标准 | `stdcpp17`，附加 `/utf-8` | `:321`、`:320` |
| CRT / 预编译头 | `MultiThreadedDebug`、`MultiThreaded`；**未启用 PCH**（`<PrecompiledHeader>` 为空，`build\stdafx.cpp` 仍编译） | `:319`、`:375`、`:311`、`:129` |
| 警告 | `Level4`，`TreatWarningAsError=false`，屏蔽 4100/4127/4244/4245/4310/4355/4505（Release 另加 4189） | `:313`、`:316`、`:318`、`:374` |
| 优化 / SIMD | Debug `Disabled`；Release `MaxSpeed` + 函数级链接 + 内建函数 + `WholeProgramOptimization`；`StreamingSIMDExtensions` | `:314`、`:256`、`:368-370`、`:322` |
| 安全 | `SpectreMitigation=false`、`SDLCheck=true` | `:244`、`:323` |
| 预处理定义 | `WIN32;_DEBUG/NDEBUG;_LIB;NOMINMAX;CURL_STATICLIB;HAVE_ZLIB;ZLIB_COMPAT;HAVE_PKCRYPT;HAVE_WZAES;_CRT_SECURE_NO_WARNINGS` | `:315` |
| 包含目录 | `$(OpenSslIncludeDir)`、`third_party\zlib`、`third_party\minizip-ng`(`\compat`)、`third_party\json`、`Base\`(`.\`)、仓库根(`..\`) | `:317` |
| Debug 输出 | `$(SolutionDir)Lib\$(Platform)_d\base_d.lib`（`TargetName=$(ProjectName)_d`） | `:286`、`:291`、`:295` |
| Release 输出 | `$(SolutionDir)Lib\$(Platform)\base.lib` | `:299`、`:306` |
| 中间目录 | `$(SolutionDir)Temp\base\<Configuration>_<Platform>\` | `:290`、`:296`、`:303`、`:307` |
| 规模 | 105 个 `ClInclude`、102 个 `ClCompile`（其中 `third_party` 32 个） | `:21-231` |

`$(OpenSslIncludeDir)` / `$(OpenSslLibDir)` 由仓库根 `Directory.Build.props` 按平台与配置计算：`OpenSslVariant` 在 Debug 取 `debug_mtd`，其余取 `release_mt`（`/MD` 工程用 `/p:OpenSslVariant=release_md`）。

## 4. 目录结构

| 目录 | 编译单元 | 职责 | 代表接口 |
| --- | --- | --- | --- |
| `build` | 1 | 平台/编译器/架构宏、WinSDK 基线 | `Base\build\build_config.h`、`winsdk_config.h` |
| `callback` | 0（纯头文件） | `StdClosure`、弱回调、成员函数 `Bind` | `Base\callback\callback.h` |
| `encrypt` | 13 | 摘要/HMAC、AES/3DES/ChaCha20、RSA、TLS | `Base\encrypt\digest.h`、`aes.h`、`rsa.h`、`encrypt.h` |
| `file` | 3 | 路径类型与运算、一次性读写、流式 `FileHandle` | `Base\file\file_util.h`、`file_path.h` |
| `framework` | 7 | 消息泵、消息循环、任务、代理、观察者 | `Base\framework\message_loop.h`、`message_pump.h` |
| `hardware` | 1 | CPUID 探测（厂商串、SSE 家族） | `Base\hardware\cpu.h` |
| `memory` | 0（纯头文件） | 块缓冲、单例、延迟初始化、删除器 | `Base\memory\blockbuffer.h`、`singleton.h`、`lazy_instance.h` |
| `network` | 10 | IOCP Socket/Server/Client、HTTP、WebSocket | `Base\network\socket.h`、`http_util.h`、`wss_util.h` |
| `synchronization` | 6 | 临界区锁、信号量、可等待事件（`_win`/`_posix` 双实现） | `Base\synchronization\lock.h`、`waitable_event.h` |
| `thread` | 6 | 底层线程、带消息循环的 `FrameworkThread`、线程托管 | `Base\thread\thread.h`、`framework_thread.h`、`thread_manager.h` |
| `time` | 3 | `TimeDelta` / `Time` / `TimeTicks` | `Base\time\time.h` |
| `util` | 7 | 字符串与编码、Base64、JSON、ZIP、命令行、退出回调 | `Base\util\string_util.h`、`json_util.h`、`zip_util.h` |
| `win32` | 13 | 进程/服务/窗口/GDI/共享内存/安全/显示/DWM 封装 | `Base\win32\process_util.h`、`win_util.h`、`picture_util.h` |
| `third_party` | 32 | zlib、minizip-ng、json、chrome atomicops、convert_utf、modp_b64、openssl（源码树） | — |

`_posix` 实现（`file_util_posix.cpp`、`lock_posix.cpp`、`thread_posix.cpp`、`time_posix.cpp` 等）在 Windows 构建中仍参与编译，但整体被 `#if defined(OS_POSIX)` 包住，实际是空翻译单元（`Base\file\file_util_posix.cpp:14`）。

## 5. 核心模块与关键接口

### 5.1 build：平台与 SDK 基线

- `Base\build\build_config.h`：`OS_WIN`/`OS_POSIX`、`COMPILER_MSVC`、`ARCH_CPU_X86_64`/`ARCH_CPU_X86`、`WCHAR_T_IS_UTF16`、字节序宏；`Base\base_config.h:11-16` 引入 `port.h` 与 `<windows.h>`，`:17-20` 定义 `DATA256`/`DATA512`/`DATA1K`/`DATA1M`。
- `Base\build\winsdk_config.h`：统一 `WIN32_LEAN_AND_MEAN`、`VC_EXTRALEAN`、`WINVER=_WIN32_WINNT_WIN7`、`_WIN32_IE=_WIN32_IE_IE80`，关闭 MSVC 4996。
- `Base\base_types.h`：定长整型与上下界常量、`DISALLOW_COPY_AND_ASSIGN`、`arraysize`、`bit_cast`、`Ownership`、`nbase::LinkerInitialized`。

### 5.2 framework：消息循环与任务模型

- `nbase::MessageLoop`（`Base\framework\message_loop.h:48`）：`Run`/`RunAllPending`/`Quit`/`QuitNow`，任务投递 `PostTask`、`PostDelayedTask`、`PostNonNestableTask`、`PostNonNestableDelayedTask`（`:107-110`），类型 `kDefaultMessageLoop`/`kUIMessageLoop`/`kIOMessageLoop`/`kCustomMessageLoop`（`:52-58`）。
- `nbase::MessageLoopProxy`（`message_loop_proxy.h:24`）：跨线程投递入口，`PostTaskAndReply<T1,T2>`（`:37-47`）。
- `nbase::MessagePump`（`message_pump.h:25`）：任务/空闲/睡眠三态抽象，`Delegate::DoWork`/`DoDelayedWork`/`DoIdleWork`（`:34-41`）；Windows 派生 `WinUIMessagePump`（`win_ui_message_pump.cpp:135` `DoRunLoop`）、`WinIOMessagePump`、`WinMessagePump::Dispatcher`。
- `DefaultMessagePump`（`default_message_pump.h:13`）：基于 `WaitableEvent` 的无线程消息泵，为 `kDefaultMessageLoop` 的默认实现（`message_loop.cpp:32-33`）。
- 观察者：`DestructionObserver`、`TaskObserver`（`message_loop.h:132-154`）、`ObserverList<T>`（`observer_list.h`）。

### 5.3 thread / synchronization：线程与锁

- `nbase::Thread`（`Base\thread\thread.h:43`）：`Create`/`Close`/`Terminate`、`Sleep`、`YieldThread`、`CurrentId`，子类重写 `Run`（`:80`）。
- `nbase::FrameworkThread`（`framework_thread.h:36`）：在线程内建立 `MessageLoop`，`Start`/`StartWithLoop`/`Stop`/`StopSoon`/`message_loop()`（`:65`、`:74`、`:100`、`:113`、`:123`）；保护钩子 `Init`/`Run`/`Cleanup`/`CleanUpAfterMessageLoopDestruction`（`:150-161`）。
- `nbase::ThreadManager` + `ThreadMap`（`thread_manager.h:19`、`:39`）：`RegisterThread`/`UnregisterThread`、按 id 投递 `PostTask`/`PostDelayedTask`/`PostNonNestableTask`、`PostRepeatedTask`（`:63`）、`Await`（`:72`）。
- 同步原语：`NLock`/`NAutoLock`/`NAutoUnlock`（`lock.h:19`、`:51`、`:71`）、`Semaphore`（`semaphore.h:18`）、`WaitableEvent`（`waitable_event.h:28`）。

### 5.4 memory / callback：对象生命周期

- `BlockBuffer` / `ForwardBuffer`（`blockbuffer.h:66`、`:243`）定长块顺序缓冲；`DeleterFree` / `DeleterFileClose`（`deleter.h:16`、`:23`）提供 `unique_ptr` 删除器。
- `SINGLETON_DEFINE`（`singleton.h:10`，函数内静态实例）与 `Singleton<T, bool release_atexitmanager>`（`:22`，`std::call_once` + `AtExitManager` 释放）；`LazyInstance<T>`（`lazy_instance.h:17`）提供 `Get()`/`Pointer()`，底层 `atomicops`。
- `StdClosure = std::function<void(void)>`（`callback.h:8`）、`SupportWeakCallback`（`:67`）、`nbase::Bind`（`:129`）；对成员函数重载返回 `WeakCallback`，对象析构后调用自动失效。

### 5.5 network：IOCP 与协议层

- `nbase::Iocp`（`Base\network\socket.h:46`）：`Create`/`Attach`/`Associate`/`Destroy`，区分 Win32 错误与 WSA 错误（`ErrorType`）。
- `CustomSocket`（`:223`）及派生 `CustomConnLike`（`:277`）、`CustomConnection`（`:325`）、`CustomDatagram`（`:392`）、`CustomServer`（`:452`）、`CustomClient`（`:510`）；事件回调 `SocketEvent`（`:99`），I/O 上下文 `SocketIoContext`（`:103`）及其收发/接受/连接特化（`:132-221`）。
- 默认 TCP 协议为“4 字节大端长度前缀 + 负载”，由 `EncodeMessage`/`PopMessage` 钩子可替换（`:321-366`）；上限常量 `kMaxTcpMessage`、`kMaxPendingSends`、`kMaxSendQueueSize`（`:33-41`）。
- HTTP：`HttpHeaders`（`http_util.h:19`）、`HttpUrl`（`:68`）、`HttpRequest`/`HttpResponse`（`:88`、`:115`）、客户端 `HttpConnection`（`:146`）、服务端 `HttpServer`（`:233`，pimpl）。
- WebSocket：`WebSocketClient`（`wss_util.h:66`）、`WebSocketServer` + `WebSocketServerConnection`（`:150`、`:124`），支持 `ws/wss`、子协议、permessage-deflate、心跳、广播。
- 工具：`EnsureNetworkInitialized`（`network_util.h:14`）、`GetIpAddressList`、`GetIpAddressListWithMask`（`:36`）、`GetMacAddress`、`InetStringToNumber`、`AnalyzeNetAddress`、`AnalyzeNetDomain`。

### 5.6 encrypt：密码学与 TLS

- 摘要核心 `Digest`/`Hmac`（`digest.h:37`、`:44`），`HashAlgorithm`（`:21`）含 MD5/SHA1/SHA224/SHA256/SHA384/SHA512；`md5.h`、`sha1.h`、`sha256.h`、`sha512.h`、`hmac_sha256.h` 只是薄封装。
- 对称核心 `symmetric_cipher.h`，对外 `AesCbcEncrypt/Decrypt`、`AesGcmEncrypt/Decrypt`（`aes.h:23-51`）、3DES（`des.h`）、ChaCha20-Poly1305（`chacha20.h`）；结果统一写入 `CryptoBuffer`（原始字节 / 十六进制 / Base64）。
- 非对称：`RsaKey`（`rsa.h:31`），`LoadPrivateKeyPem`（`:51`）、`Encrypt`/`Decrypt`、`MaxPlaintextSize`（`:71`），填充 `RsaPadding`（`:25`）。
- TLS：`TlsClient`（`encrypt.h:45`）、`TlsServerContext`（`:83`）、`TlsServerSession`（`:100`），选项 `TlsClientOptions`/`TlsServerOptions`。
- 自动链接：`openssl_link.h:10-19` 用 `#pragma comment(lib, ...)` 声明 `libssl`/`libcrypto` 与 `ws2_32`/`crypt32`/`advapi32`/`user32`/`gdi32`/`bcrypt`。

### 5.7 file / util：文件、文本与归档

- 路径类型 `PathString`/`PathChar`（`file_path.h:10-25`，Windows 下为 `std::wstring`/`wchar_t`）；路径运算 `FilePathApartDirectory`、`FilePathApartFileName`、`FilePathCompose`、`CreateDirectory`（`file_util.h:27-68`）。
- `FileHandle`（`file_util.h:106`）：`Open`/`Read`/`Write`/`WriteAll`/`Seek`/`Tell`/`Flush`/`HasError`/`LastError`，模式 `FileOpenMode`（`:78`）、定位原点 `FileSeekOrigin`（`:87`）；另有一次性 API `ReadFile`、`ReadFileToString`、`WriteFile`、`CopyFile`、`DeleteFile`、`GetFileSize`、`PathToUtf8`。
- 文本与编码：`StringPrintf`/`StringAppendF`（`string_util.h:33`、`:84`）、`StringTokenize`、`StringReplaceAll`、`BinaryToHexString`（`:194`）、`UTF8ToUTF16`/`UTF16ToUTF8`（`:330`、`:338`）、`ValidateUTF8Stream`。
- Base64：`Base64Encode`/`Base64Decode`（字符串与调用方缓冲两种形式）、`Base64EncodedLength`/`Base64DecodedLength`（`base64.h:16-47`）。
- JSON：`JsonValue`（pimpl，`json_util.h:55`）、`JsonParse`/`JsonParseFile`（`:175`、`:186`）、`JsonSerializeFile`（`:191`）、`JsonType`（`:40`）；ZIP：`ZipOptions`（`zip_util.h:54`）、`ZipReader`（`:106`）、`ZipCompression`/`ZipEncryption`/`ZipAesStrength`（`:35-52`）。
- 其它：`AtExitManager`（`at_exit.h:29`）、`CmdLineArgs`（`cmd_line_args.h:11`）、`ValueMap`（`valuemap.h:14`）。

### 5.8 win32 / hardware：系统封装

- 进程：`GetProcessPath`/`GetProcessName`/`GetParentProcess`、`GetProcessIdByName`（支持忽略大小写与模糊匹配，`process_util.h:15-19`）、`GetProcessList`、`TerminateProcessByProcessID`、`NtTerminateProcessByProcessID`、`IsCriticalProcess`/`SetCriticalProcess`（`:36-63`）。
- 启动与窗口：`RunApp`/`RunAppWithCommand`/`RunAppWithRedirection`、`OpenResource`、`GetLastErrorStringW`（`win_util.h:23-45`）；`OpenFolderAndSelectItem(s)`（`Shell_util.h:10-11`）。
- 服务与安全：`OpenServiceControlManager`、`InstallService`、`StartServiceByName`、`StopServiceByName`、`DeleteServiceByName`、`GetServiceStatus`（`services_util.h:59-92`）；`SetObjectToLowIntegrity`、`IsUserAdmin`、`IsUserNonElevatedAdmin`、`GetProcessIntegrityLevel`（`security_util.h:18-39`）。
- 图形与显示：`ScopedHBitmap`/`ScopedHIcon`（`picture_util.h:58-59`）、`PixelData`（32bpp BGRA，`pixel_data.h:26`）、`PremultiplyAlpha`/`UnpremultiplyAlpha`/`ApplyMaskAlphaToColor`（`:88-100`）、`GetScreenSizeByDC`/`GetScreenSizeByEnum`（`display_util.h:9-11`）、`DwmSetMargin`/`SetWindowDisplayAffinityEx`/`IsAeroEnabled`（`dwm_util.h:11-16`）。
- 句柄与 IPC：`ScopedWinHandle`（`scoped_win_handle.h:16`）、`SharedMemory` + `MappedView`/`MappedViewOf`（`shared_memory.h:19-43`）、`ObjectWatcher`（`object_watcher.h:41`，把可等待 `HANDLE` 接到消息循环）、`CPU`（`cpu.h:13`）。

## 6. 关键实现要点

### 6.1 消息循环与线程托管

- 跨线程投递进入 `incoming_queue_`，加锁、判空，仅在队列由空变非空时调用 `pump_->ScheduleWork()` 唤醒（`message_loop.cpp:207-225`）。
- 运行线程用 `ReloadWorkQueue()` 以**内存交换**把输入队列整体换到 `work_queue_`，避免逐条加锁搬运（`:234-246`）。
- `RunTask` 执行期间临时关闭嵌套标志（`:261-273`）；非嵌套任务在嵌套循环中进入 `deferred_non_nestable_work_queue_`，回到顶层后由 `DoIdleWork` 执行（`:248-259`、`:364`）。
- 定时任务放在 `std::priority_queue<PendingTask>`，`PendingTask::operator<` 反转比较实现小顶堆，`sequence_num` 作为同时刻次序键（`message_loop.h:197-239`、`message_loop.cpp:497`）。
- UI 泵使用消息专用窗口 + `WM_TIMER`，循环顺序为“窗口消息 → 即时任务 → 定时任务 → 空闲任务 → 等待”，等待用 `MsgWaitForMultipleObjectsEx`（`win_ui_message_pump.cpp:160-206`）。
- 每线程最多一个 `MessageLoop`，构造时用 `LazyInstance<ThreadLocalPointer<MessageLoop>>` 断言并登记（`message_loop.cpp:18-38`）；`ThreadManager` 把线程编号映射到 `FrameworkThread*` 与 `MessageLoopProxy`，`ThreadMap` 用 `NLock` + `std::map` 保护（`thread_manager.h:19-35`），`FrameworkThread` 用 `WaitableEvent event_` 保证 `Start()` 返回时 `message_loop()` 已就绪（`framework_thread.h:199-200`）。

### 6.2 网络：IOCP 完成包路由

- 每个 `CustomSocket` 持有一个 `Iocp` 与监听线程；`OVERLAPPED` 必须是 `SocketIoContext` 首成员，完成包经 `&ov` 回传后由 `FromOverlapped` 还原，`static_assert(offsetof(...)==0)` 在编译期守住该约定（`socket.h:101-130`）。
- 共享完成端口时优先按 `SocketIoContext::self` 路由到具体 `Connection`，其次才用完成键；`Server`/`Client` 与各自连接共用一个端口（`socket.h:5-6`、`:110`）。
- TCP 默认按 4 字节大端长度前缀拆包，`RecvStream_` 累积到完整消息才回调 `RECV_DATA`；设置 `SocketEvent` 时通过 `GetCurrentMessage()` 取消息，否则调用虚函数 `OnMessage`（`socket.h:320-369`）。
- HTTP 客户端每次 `Execute` 建立独立 TCP/TLS 连接，支持代理、重定向、chunked 响应、gzip/deflate 自动解压；服务端支持 keep-alive 与流水线请求（`http_util.h:138-145`、`:198-200`）。

### 6.3 加密与压缩

- 所有摘要/HMAC 收敛到 `digest.cpp`，对称算法收敛到 `symmetric_cipher.cpp`，算法头文件只做参数校验与转发；结果统一为 `CryptoBuffer`，十六进制复用 `BinaryToHexString`、Base64 复用 `Base64Encode`。AEAD 解密失败（tag/AAD/密文被篡改）返回 `false` 且不修改输出。OpenSSL 只在 `.cpp` 内可见，公开头文件不含 `openssl/*.h`（已核查全部 `Base\encrypt\*.h`）。
- `zip_util` 不实现压缩与密码算法：格式交给 minizip-ng，deflate 交给 zlib，ZipCrypto/WinZip AES 的 PBKDF2-HMAC-SHA1、AES-CTR、HMAC-SHA1 由 `mz_crypt_openssl.c` 调用 OpenSSL（`Base\third_party\minizip-ng\mz_crypt_openssl.c:21`、`:135`）。本层负责来源/目标编排、归档名合法性与路径穿越校验（`zip_util.cpp:105` `NormalizeEntryName`）、临时文件 + 原子替换（`:292` `ReplaceFile`）。

### 6.4 文件、进程工具与生命周期

- `FileHandle` 独占一个文件句柄（`file_util.h:145` 以 `void*` 保存内部 `FILE*`），析构自动关闭、支持移动、禁止拷贝；底层复用 `OpenFile`/`CloseFile`，Windows 下为 `_wfsopen` 宽字符路径（`file_util_win.cpp:92`），中文路径无需额外转换。
- `GetProcessList` 直接调用 `NtQuerySystemInformation(SystemProcessInformation)`：先探长度，再对 `STATUS_INFO_LENGTH_MISMATCH` 重试；按 `NextEntryOffset` 精确切分条目，为 `ImageName` 补 `NUL` 并修正 `Buffer` 指针（`process_util.cpp:232-294`）。这是 `ntdll.lib` 依赖的主要来源。
- `GetProcessPath(HANDLE)` 用 `GetProcessImageFileNameW` 取 NT 路径再转 DOS 路径，并按返回的字符数 `resize`（不再留下 `MAX_PATH` 长、尾部全是 0 的字符串，`size()`/`==` 比较因此可用）；`GetProcessName(DWORD)` 在其上取文件名（`process_util.cpp:69-95`）。
- `AtExitManager` 以 LIFO 执行注册项（`at_exit.h:29-48`），`Singleton` 在其上挂接析构；`nbase::Bind` 对成员函数返回 `WeakCallback`，弱标志失效后调用直接返回默认值，避免对象析构后回调仍被投递。

## 7. 依赖关系

**编译期**：平台宏来自 `build\build_config.h`；`<windows.h>` 由 `base_config.h` 引入并受 `WIN32_LEAN_AND_MEAN`/`WINVER=Win7` 约束；第三方头文件仅 `third_party\{zlib,minizip-ng,json}` 与 `$(OpenSslIncludeDir)` 在工程内可见（`base.vcxproj:317`）。消费方必须把**仓库根**加入包含路径——base 头文件同时存在 `base/...` 与 `Base/...` 两种写法（`Base\base_types.h:7`、`Base\win32\picture_util.h:31`）。

**链接期**：

- `base.vcxproj` 的 `<Link>`/`<Lib>` 段（`:325-334`）对静态库**不产生传播效果**，系统库清单必须由最终链接方自己声明（`Main`、`Hook`、`cpltest`、`examples` 各自列了一遍）。
- 真正会传播的是 `openssl_link.h:10-19` 的 `#pragma comment(lib, ...)`，它记录在 `digest.obj`/`encrypt.obj`/`rsa.obj`/`symmetric_cipher.obj` 中并随 `base.lib` 传递；因此消费方还需在库搜索路径中包含 `$(OpenSslLibDir)`（`Directory.Build.props:21-23`）。
- OpenSSL 静态库按 CRT 分三份：`release_mt`（`/MT`）、`release_md`（`/MD`）、`debug_mtd`（`/MTd`），均以函数级链接 `/Gy`（Release 另加 `/GL`）编译且不再带 `/Zl`，对象自带对应 CRT 的默认库指令；消费方必须链接与自身运行库一致的变体，否则链接器会报 `LIBCMT`/`MSVCRT`/`LIBCMTD` 冲突。

**运行期**：Winsock 由 `EnsureNetworkInitialized()` 按需初始化（可重复调用），`CustomSocket` 另提供 `WSAGlobalInit`/`WSAGlobalCleanUp`；进程枚举依赖 `ntdll`，服务操作依赖 SCM（`Advapi32`），`OpenFolderAndSelectItems` 依赖 `Shell32`/`Ole32` 且调用方应已完成 COM 初始化；TLS/HTTPS 依赖 OpenSSL 与证书路径（`caFile`/`caPath`，缺省用 OpenSSL 默认路径），ZIP 密码同样依赖 OpenSSL；单例与退出回调依赖 `AtExitManager` 先于使用构造（通常在 `main` 栈上）。

## 8. 构建与验证

```bat
:: 仓库根、VS2022 开发者命令行；四组配置各构建一次
msbuild "机房工具箱2.0.Build.sln" /t:base /p:Configuration=Debug   /p:Platform=x64
msbuild "机房工具箱2.0.Build.sln" /t:base /p:Configuration=Release /p:Platform=x64
msbuild "机房工具箱2.0.Build.sln" /t:base /p:Configuration=Debug   /p:Platform=Win32
msbuild "机房工具箱2.0.Build.sln" /t:base /p:Configuration=Release /p:Platform=Win32
```

检查点：

1. 产物出现在 `Lib\x64_d\base_d.lib`、`Lib\x64\base.lib`、`Lib\Win32_d\base_d.lib`、`Lib\Win32\base.lib`；中间文件落在 `Temp\base\<Config>_<Platform>\`（可用该目录下 `base_d.lib.recipe` 与 `base.tlog` 的时间戳确认是否为本次构建）。
2. 四组配置均应 0 error；工程关闭了“警告即错误”，L4 新增告警需人工检查。
3. 链接冒烟：以 `utils\examples` 或 `cpltest` 为最小编译单元，验证 `base(_d).lib` + `libssl`/`libcrypto` + 系统库能被解析。
4. 加密/压缩/JSON/文件四个子系统的验证程序已不在工作区（见 9.2），只能以上述消费工程做间接验证。

CMake 侧另有 `Base\CMakeLists.txt`：`add_library(base ...)` 收集 `encrypt/file/framework/hardware/memory/network/synchronization/thread/time/util/win32` + `convert_utf` + `zlib` + `MINIZIP_SRC`，并通过 `target_link_libraries(base INTERFACE libssl.lib libcrypto.lib ws2_32.lib crypt32.lib advapi32.lib user32.lib gdi32.lib bcrypt.lib)` 向下游传递库。其源文件集合与 `base.vcxproj` **并不等价**（见 9.2 第 4 条）。

## 9. 注意事项与已知限制

### 9.1 工程与链接

1. **静态库不传播系统库**：新增系统 API 依赖时必须同步修改所有最终链接工程（`Main`、`Hook`、`cpltest`、`examples`），只改 `base.vcxproj` 的 `<Link>` 段无效。
2. `Main\Main.vcxproj` 的 Release 配置写作 `Base.lib`（大写 B），而工程实际产出 `base.lib`；仅靠 Windows 文件系统大小写不敏感才能链接成功，迁移到大小写敏感环境会失败。
3. `Lib\Win32\base_d.lib`（2026-07-18）不由当前配置产出（Debug 输出到 `Lib\Win32_d`），属旧配置残留；排查链接问题时以 `Temp\base\...` 的构建日志时间为准。
4. `base.vcxproj` 仍保留历史痕迹：`ToolsVersion="12.0"`、宏 `CURL_STATICLIB`（已不使用 libcurl）、`<Lib>` 的 `AdditionalLibraryDirectories` 指向仓库外的 `..\..\libs\`、`Base\PropertySheet.props` 未被任何工程 `Import`。不影响当前构建，但会误导阅读者。
5. 未启用预编译头，`build\stdafx.cpp` 只编译成近乎空的 `obj`；向其中加头文件不会提速任何翻译单元。

### 9.2 README 与代码/工作区不一致

1. **README 与代码不一致（链接关系）**：任务说明与部分描述暗示 `Core` 直接链接 `base`。实际 `Core` 是静态库，`Core\Core.vcxproj` 不含 `base(_d).lib`；`base` 只由 `Main`、`Hook`、`cpltest`、`examples` 显式链接。
2. **README 与工作区不一致（参考树）**：`Base\util\README.md` 称 `third_party/minizip-ng-4.2.2-raw`、`third_party/json-3.12.0-raw` 保留为原始参考树；工作区 `Base\third_party` 下只有 `chrome`、`convert_utf`、`gzip`、`json`、`minizip-ng`、`modp_b64`、`openssl`、`zlib`，两个 `-raw` 目录均不存在。
3. **README 与工作区不一致（验证程序）**：`Base\encrypt\README.md`、`Base\file\README.md`、`Base\util\README.md` 把验证程序写在 `Base/Temp/encrypt_verify/`、`file_verify/`、`json_verify/`、`zip_verify/`；实际 `Base\Temp` 下只有中间目录 `base`（四个配置），没有任何 `*_verify` 目录，工程也不编译这些程序。
4. **README 与代码不一致（CMake 源集合）**：`Base\util\README.md` 只说明 CMake 由 `aux_source_directory(util)` 收集 `util` 下的 `.cpp`，未说明 base 还依赖 `third_party` 下的 `.cc`。实际 `Base\CMakeLists.txt` 缺少 `third_party/modp_b64/modp_b64.cc`（`Base\util\base64.cpp:9` 依赖该实现），CMake 产出的 `base` 能编译但缺 Base64 符号，消费方链接时失败（`chrome/atomicops_internals_x86_gcc.cc` 在 MSVC 下不需要，`atomicops_internals_x86_msvc.h` 为纯头文件实现，故只影响 modp_b64）。
5. **README 与代码不一致（包含写法）**：`Base\win32\picture_util.h:31` 使用 `#include "Base/win32/pixel_data.h"`，与其余头文件的 `base/...` 小写约定不一致，依赖 Windows 大小写不敏感与包含路径 `..\` 才能解析。

### 9.3 平台与功能限制

1. 工程名义上保留 POSIX 分支，但 `framework\message_loop.h:16` 包含了**不存在**的 `base/framework/libevent_message_pump.h`（全仓库无此文件），`file\file_path.h:15` 在 POSIX 分支把 `pathstrcpy` 定义为 MSVC 专有的 `strcpy_s`；结合 `network\socket.h:24-26` 的 `#error "network/socket.h 仅支持 Windows（IOCP）"`，可判定 POSIX 移植已废弃，实际仅支持 Windows。
2. `network\socket.h` 依赖 IOCP、`AcceptEx`、`ConnectEx`，因此聚合头 `base.h` 本身也是 Windows 专属。
3. HTTP 客户端**不支持** HTTP/2 与请求侧流式 chunked；WebSocket 服务端回调在 IOCP 线程执行，回调内不得阻塞，且回调结束后连接 facade 不可保存。
4. ZIP 只编译 store/deflate 与 PKWARE/WinZip AES，不支持 bzip2/LZMA/Zstandard/PPMd、分卷 ZIP、Unix 符号链接元数据；ZipCrypto 是弱加密，不得用于真正的机密数据。
5. MD5、SHA-1、3DES 仅为兼容旧协议保留；认证加密必须校验 tag；`ZipReader`、`FileHandle`、`HttpConnection` 等实例均非线程安全，多线程需各用各的实例。

## 10. 参考文件清单

| 文件 | 用途 |
| --- | --- |
| `Base\base.vcxproj`、`Directory.Build.props` | 工程定义与 OpenSSL 目录选择（`OpenSslVariant` 选 `release_mt`/`release_md`/`debug_mtd`、源文件清单） |
| `Base\base.h`、`base_types.h`、`base_export.h`、`base_config.h`、`port.h`、`macros.h` | 聚合头、基础类型、导出宏、容量常量、移植宏 |
| `Base\build\build_config.h`、`build\winsdk_config.h`、`build\stdafx.h` | 平台 / SDK 基线 |
| `Base\framework\message_loop.h`、`message_loop.cpp`、`message_pump.h`、`win_ui_message_pump.cpp` | 消息循环与消息泵实现 |
| `Base\thread\thread.h`、`framework_thread.h`、`thread_manager.h`；`Base\synchronization\lock.h`、`waitable_event.h` | 线程、线程托管与同步原语 |
| `Base\memory\singleton.h`、`lazy_instance.h`、`blockbuffer.h`；`Base\callback\callback.h` | 生命周期、缓冲与回调绑定 |
| `Base\network\socket.h`、`http_util.h`、`wss_util.h`、`network_util.h`、`nio_base.h` | 网络与协议实现 |
| `Base\encrypt\digest.h`、`symmetric_cipher.h`、`aes.h`、`rsa.h`、`encrypt.h`、`openssl_link.h`、`encrypt\README.md` | 密码学与 TLS，OpenSSL 集成细节 |
| `Base\file\file_util.h`、`file_path.h`、`file\README.md`；`Base\util\string_util.h`、`base64.h`、`json_util.h`、`zip_util.h`、`util\README.md` | 文件、文本、编码、JSON、ZIP |
| `Base\win32\process_util.h`、`win_util.h`、`services_util.h`、`security_util.h`、`picture_util.h`、`shared_memory.h`、`object_watcher.h` | Win32 系统封装 |
| `Base\CMakeLists.txt` | CMake 构建（与 vcxproj 有源文件差异） |
| `Main\Main.vcxproj`、`Hook\Hook.vcxproj`、`cpltest\cpltest.vcxproj`、`utils\examples\examples.vcxproj` | 下游链接证据 |

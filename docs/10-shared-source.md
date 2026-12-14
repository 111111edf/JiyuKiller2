# 共享源码组件：Public/ShareMemory 与 Logger/LiteLog

这两个目录**不是独立工程**，但它们的源码/头文件被编入最终产物，属于"参与生成程序"的部分：

| 目录 | 形式 | 被谁编入 | 产物中的位置 |
| --- | --- | --- | --- |
| `Public/ShareMemory.h/.cpp` | 普通源码 | `Core.vcxproj`（`ClCompile Include="..\Public\ShareMemory.cpp"`，`Core.vcxproj:185`） | `Core.lib`，最终进入 `Main.exe` |
| `Logger/LiteLog.hpp` | 仅头文件（header-only） | `Main`、`Core` 的源文件 `#include "logger/LiteLog.hpp"` | 各编译单元，最终进入 `Main.exe` |

因此它们不单独出现在 `.sln` 中，但修改会影响所有使用方，需要与 Core/Hook/Main 的契约一起看。

---

## 1. Public/ShareMemory

### 1.1 定位

`Public/ShareMemory.h` 是**控制端与注入侧之间的共享内存契约**：

- `Core`（控制端 UI 进程）创建并写入共享内存 `Global\ShareData`；
- `Hook.dll`（注入到极域学生端进程内）打开同一块共享内存，读取"用什么画面替换采集画面"以及各功能开关；
- 两边都包含同一个头文件，字段偏移与语义必须完全一致。

它还集中放置了极域学生端的**特征码常量**，被 `Hook` 使用（`libTDDesk2_sub_100157C0_call1/2`、`特征码_广播窗口化`）。

### 1.2 共享内存布局

```cpp
inline PCWCH SHMNAME    = L"Global\\ShareData";
inline PCWCH CRASHEVENT = L"Global\\ControlerCrashEvent";
iconst int   SHMSIZE    = 0x4000000;   // 64 MB

struct ShareMain {
    DWORD         magic;          // MAGIC = 0x12345678，校验用
    DWORD         pid;            // 头文件注释写“控制端进程 ID”；实际由 Hook 在 Load 时写入被注入进程自身 PID
    volatile LONG generation;     // 帧序号/代次，写入方递增
    volatile LONG Stride;         // 记录值；读取方应按 ShareFrameStride(Width) 重算
    ControlerType type;           // Unkonwn / Mythware / Red_Spider / other
    bool          EnableModifyVideoStream;
    VideoStreamType VideoStreamType;
    ImageFormat   format;
    WORD          Width;
    WORD          Height;
    UINT_PTR      dataSize;
    bool          DisableControlerWindowTopmost;
    bool          AllowWindowed;
    bool          DisableBlockInput;
    bool          DisableRemoteControl;
    bool          DisableRemoteRun;
    bool          DisableRemoteShutdown;
    bool          DisableCloseProgram;
    fcpsmode      FilterCheckedProcesses;   // 进程过滤模式：0=ShowAll 1=ShowList 2=HideList 3=HideAll
};
```

约定：

1. 像素数据紧跟在 `ShareMain` 之后，起始偏移固定为 `(sizeof(ShareMain) + 3) & ~3`（4 字节对齐）。
2. 行距一律用 `Main::ShareFrameStride(width)`（`Core/main/main.h`）计算，**不要**手写 `(width * 3 + 3) & ~3`；`ShareMain::Stride` 只作记录，读取端应重算。
3. 帧数据格式由 `format` 决定（`JPEG/PNG/BMP/YUV420/RGB24/RGBA32/H264_NAL`），宽高见 `Width/Height`，字节数见 `dataSize`。
4. `magic` 用于识别共享内存是否已初始化；`generation` 用于让读取方判断是否有新帧。
5. `pid` 的语义存在历史偏差：`Public/ShareMemory.h` 注释为“控制端进程 ID”，但 `Hook/Hooks.cpp:65` 在加载时把它改写成被注入进程自己的 PID，`Core` 侧并不写该字段。以实际写入方为准，不要依赖注释。
6. `ShareMain` 的构造函数在 `Public/ShareMemory.cpp` 中，负责把各开关置默认值（全关、宽高 0、`format = UNKNOWN`、`FilterCheckedProcesses = fcpsmode::ShowAll`）。

> `fcpsmode` 的四种取值分别表示“显示所有 / 只显示下列 / 只隐藏下列 / 隐藏所有”，过滤表 `FiltedProcess` 不在共享内存里，由 Hook 自己维护（`Refush` 的 `PUSHFILTERPROCESS(2)` / `GETFILTERPROCESS(3)` / `SETFILTERPROCESS(4)` / `REMOVEFILTERPROCESS(5)`，0 基索引，字符串指针归调用方所有）。匹配直接遍历 `FiltedProcess`，不复制过滤项。语义与各 API 的过滤方式见 `docs/08-hook.md` §6.1、§6.2。

> 详细的双端读写流程（Core 写帧、Hook 用 `CreateDIBSection` 映射并替换 BitBlt）见 `docs/02-core.md` 与 `docs/08-hook.md`。

### 1.3 特征码常量

`ShareMemory.h` 还定义了三段极域特征码：

| 宏 | 用途 |
| --- | --- |
| `特征码_广播窗口化` | 定位 `StudentMain` 的广播窗口化代码 |
| `libTDDesk2_sub_100157C0_call1` | 定位 `libTDDesk2` 采集线程主循环中第 1 处 `call sub_10020710` |
| `libTDDesk2_sub_100157C0_call2` | 定位第 2 处 |

特征码语法与扫描实现见 `docs/09-libinjecter.md`。修改特征码属于跨模块行为，必须同时验证 Hook 侧定位结果（`Hook.apidefines` 中的特征码结果）。

### 1.4 依赖与注意事项

- 只依赖 `<Windows.h>` 与 `<mutex>`，无链接依赖。
- `ShareMain` 的字段顺序/类型一旦变化，`Core` 与 `Hook` 必须**同时重编译**；不要只替换其中一方的 DLL。
- 共享内存名为 `Global\` 前缀，跨会话可见，需要足够的权限；创建/打开失败应有明确日志。
- `SHMSIZE = 64 MB`，足够容纳一帧 4K RGB24（约 24 MB）及头部；超限时写入方应拒绝或降级。

---

## 2. Logger/LiteLog.hpp

### 2.1 定位

单头文件的轻量日志库（`namespace` 全局单例 `Logger`），被 `Main` 与 `Core` 直接包含，不产生独立 `.lib`。设计目标是零依赖、可控制台彩色输出、可落盘、可按 tag 过滤。

### 2.2 主要能力

| 能力 | 接口 |
| --- | --- |
| 单例 | `Logger::instance()` |
| 级别 | `setLevel(LogLevel)`；`LogLevel::{Trace,Debug,Info,Warn,Error,Fatal,OFF}` |
| 按 tag 级别 | `setTagLevel(tag, level)`、`configureTag(tag, color, style)`、`enableTag(tag, bool)` |
| 控制台 | `consoleOutput(bool)`；自动识别 ANSI/VT（Main 里开启 `ENABLE_VIRTUAL_TERMINAL_PROCESSING` 并把代码页设为 65001） |
| 文件 | `setLogFile(path, append)`、`setLogDirectory(dir, append, daily_rotation)`、`closeLogFile()` |
| 位置信息 | `setLocationMode(LocationDisplayMode)`：`FULL_PATH/FILENAME_ONLY/RELATIVE_PATH/NONE` |
| 时间戳 | `enableTimestamp(bool)`、`setTimestampPrecision(SECONDS/MILLISECONDS/MICROSECONDS)` |
| 颜色 | `setColorMode(ColorMode)`：`OFF/TAG/LINE`；`ansi::` 下提供颜色常量 |
| 写日志 | `log(level, color, tag, file, line, function, fmt, ...)`，printf 风格 |
| 日志回调 | `setLogCallback(std::function<void(const std::string&)>)`、`clearLogCallback()`；过滤后、锁外调用，入参为去 ANSI 的单行日志 |

宏（`LiteLog.hpp:863` 起）：`LOG_TRACE/DEBUG/INFO/WARN/ERROR/FATAL`，以及带 tag 的 `_T` 变体、带颜色的 `_COLOR` 变体和 `_COLOR_T` 组合。

### 2.3 在本项目中的初始化

`Main/src/Common/Logger.cpp` 的 `_Logger::InitLogger()` 在 `LoadWindow()` 最开始调用：

- 打开控制台 VT 处理、代码页 65001；
- 日志文件名为 `log_YYYY-MM-DD_HH-MM-SS.log`（`MakeLogFilePath`）；
- `setLevel(Debug)`、关闭时间戳、`LocationDisplayMode::NONE`、启用 tag，并配置 `INITIAL` 标签；
- 注册 `_Logger` 的 UI 回调：日志转成 UTF-16 入队并 `PostMessage`，主窗口在 UI 线程用 `Log`（`ContentLog` 的 `RichEdit*`）批量追加；窗口销毁前解除绑定。

`Core` 的 `main.cpp`、`Injecter.cpp`、`modifyvideostream.cpp` 也直接包含该头并写日志。

### 2.4 注意事项

- 头文件实现，所有包含它的编译单元都会生成一份实现代码；不要在多处重复定义全局对象。
- 日志文件写入使用互斥锁保护，但**不要在日志回调/析构路径里再递归打日志**。
- 发布版若不需要日志，应在初始化时把级别调到 `OFF` 或关闭文件输出，避免磁盘 IO 影响采集/注入的实时性。
- 日志中不要输出密码、密钥、完整报文等敏感内容。

---

## 3. 参考文件

- `Public/ShareMemory.h`、`Public/ShareMemory.cpp`
- `Logger/LiteLog.hpp`、`Logger/Samples.cpp`
- `Main/src/Common/Logger.h`、`Main/src/Common/Logger.cpp`
- `Core/main/main.h`（`ShareFrameStride`、共享内存字段的读取方）
- `Hook/exports.cpp`、`Hook/helper/helper.cpp`（共享内存映射与画面替换）

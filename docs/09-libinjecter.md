# libInjecter

## 1. 定位与职责

`libInjecter` 是一个**静态库**（`libInjecter.lib`），把注入与内存改写所需的底层能力集中在一个模块里：

- 本地/远程进程内存读写（带内存保护切换）；
- 远程函数调用（构造 32/64 位 stub + 参数封送）；
- 远程 DLL 加载/卸载、取模块与导出地址；
- 特征码解析与节内扫描；
- PE 导入表（IAT）定位与改写；
- `E8 rel32` 近调用的读取与改写。

它不包含业务逻辑，不直接决定"注入谁、改哪里"；这些由 `Core`（控制端）和 `Hook`（注入侧）决定。

## 2. 在系统中的位置

| 使用方 | 用法 |
| --- | --- |
| `Hook.dll` | 用 `Pattern` 定位极域特征码、用 `IAT` 改写导入表、用 `call` 改写两处 `call sub_10020710`，用 `LocalReadMemory` 防野指针 |
| `Core.lib` / `Main.exe` | `Core/main/Injecter.cpp` 用 `RemoteMemory` 的远程调用/加载 DLL 能力完成注入；`Core/main/main.cpp` 也包含 `remotememoryIO.h` |
| `Cpl-Test`（已排除） | 仅为链接依赖 |

```text
Core/main/Injecter.cpp ──┐
Hook/Hooks.cpp ──────────┼──► libInjecter.lib ──► ntdll.lib
Hook/helper/helper.cpp ──┘        │
                                  └── third_party/asmjit（仅 stub 构造）
```

## 3. 构建属性

| 项 | 值 |
| --- | --- |
| 工程 | `libInjecter/libInjecter.vcxproj` |
| 类型 | `StaticLibrary` |
| 工具集 / 标准 | v143 / C++17 |
| 字符集 / CRT | Unicode / 静态 CRT（`MultiThreaded`、`MultiThreadedDebug`） |
| 配置 | Debug/Release × Win32/x64 |
| 输出 | `Lib/<Platform>_d/libInjecter.lib`（Debug）、`Lib/<Platform>/libInjecter.lib`（Release） |
| 中间目录 | `Temp/libInjecter/<Platform>/<Configuration>` |
| 包含目录 | `libInjecter\`、`..\`、`libInjecter\third_party` |
| 链接 | `ntdll.lib` |
| 关键宏 | 无业务宏；`OS_WIN`、`BASE_EXPORT` 由 `base_config.h`/`base_export.h` 提供 |

## 4. 目录结构

```text
libInjecter/
├─ libInjecter.h                 聚合头（只包含 RemoteMemoryIO.h）
├─ base_config.h / base_export.h 平台/导出宏
├─ build/                        配置头与预编译头骨架
├─ RemoteMem/
│  ├─ remotememoryIO.h/.cpp      内存读写、远程调用、远程 DLL/模块/导出
│  ├─ Pattern.h/.cpp             特征码解析与扫描
│  ├─ IAT.h/.cpp                 导入表定位与改写
│  └─ call.h/.cpp                E8 rel32 读取/改写
├─ shellcode/
│  ├─ ShellcodeBuilder.h/.cpp    远程 stub/壳代码构造
│  └─ ...
└─ third_party/asmjit/           汇编器（stub 构造）
```

> `README.md` 提到的 `tests/pattern_test.cpp` **在当前工作区中不存在**；回归用例无法直接重跑（详见第 8 节）。

## 5. 公共接口

### 5.1 内存读写与远程调用（`RemoteMem/remotememoryIO.h`）

```cpp
namespace RemoteMemory {

bool LocalWriteMemory(void* lpAddress, const void* lpBuffer, SIZE_T dwSize,
                      DWORD type = PAGE_READWRITE);
bool LocalReadMemory(void* lpAddress, void* lpBuffer, SIZE_T dwSize);

HMODULE IsDllLoadedAtRemote(HANDLE hProcess, const std::wstring& dllName);
bool RemoteLoadLibrary(HANDLE hProcess, bool wait, const std::wstring& path, void** ret);
bool RemoteFreeLibrary(HANDLE hProcess, bool wait, HMODULE remoteModule);
bool RemoteGetModuleAddress(HANDLE hProcess, bool wait, const std::wstring& name, void** ret);
bool RemoteGetProcAddress(HANDLE hProcess, bool wait, const std::wstring& module,
                          const std::string& func, void** ret);

bool RemoteCall(HANDLE hProcess, void* remoteFunc, void* arg, DWORD* ret, bool wait = true);
bool RemoteCall(HANDLE hProcess, bool wait, void* remoteFunc, void** ret,
                const PBYTE argfmt, DWORD argc, ...);
void* AllocRemoteMemoryory(HANDLE hProcess, const void* buffer, SIZE_T size);
bool  FreeRemoteMemoryory(HANDLE hProcess, void* remoteBlock);
}
```

`RemoteCall` 的重载族支持 4 种定位方式（函数地址 / 模块句柄+函数名 / 模块名+函数名 / 宽字符与窄字符版本），并同时提供 `va_list` 与可变参数两种入口。

### 5.2 参数格式 `argfmt`

`argfmt` 是**每个参数一个字符**、以 `'\0'` 结尾的格式串（`argfmt[argc] == '\0'`，否则直接失败），决定 stub 如何把参数放进目标 ABI 的寄存器/栈：

| 字符 | `va_arg` 读取类型 | 含义 |
| --- | --- | --- |
| `i` | `int` | 32 位整数 |
| `u` | `unsigned` | 32 位无符号整数 |
| `l` | `long long` | 64 位整数 |
| `p` | `void*` | 指针 |
| `d` | `double` | 浮点参数（走 `fpargs` / xmm 寄存器，并置 `fpMask` 对应位） |
| `s` | `const char*` | 窄字符串：在远程分配 `strlen+1` 字节并复制 |
| `w` | `const wchar_t*` | 宽字符串：在远程分配 `(wcslen+1)*2` 字节并复制 |

传入 `nullptr` 字符串时对应参数置 0，不分配远程内存。未知字符直接失败并释放已分配的远程块。

### 5.3 远程调用上下文

```cpp
struct RemoteCallCtx {
    void*   func;       // 目标函数
    DWORD   argc;       // 参数个数
    void*   args[32];   // 整数/指针参数
    double  fpargs[32]; // 浮点参数
    void*   retval;     // 返回值
    ULONG_PTR fpMask;   // 哪些参数是浮点
};
```

流程（`RemoteCall` 可变参数版本）：

1. 调用方先 `OpenProcess(PROCESS_ALL_ACCESS, ...)` 拿到 `hProcess`（库本身不打开进程）；
2. 按 `argfmt` 把整数/指针参数填入 `RemoteCallCtx.args`，浮点填入 `fpargs`，字符串在远程分配并复制；
3. 按**本进程**位数生成 stub（`_WIN64` → `MakeStub64`；否则 `MakeStub32`），通过 `AllocRemoteMemoryory` 写入远程，`VirtualProtectEx` 改为 `PAGE_EXECUTE_READ`；
4. 调用简化版 `RemoteCall(hProcess, pStub, pCtx, ...)`，内部 `CreateRemoteThread` 执行 stub；stub 从 `Ctx` 取参数调用目标函数，把返回值写回 `Ctx.retval`；
5. `wait=true` 时等待线程结束；随后 `ReadProcessMemory` 读回 `retval`，最后释放所有远程块并关闭线程句柄。

注意：`RemoteCall` 不负责提升权限，也不验证目标进程位数；位数不一致时 stub 行为未定义。

### 5.4 特征码（`RemoteMem/Pattern.h`）

```cpp
struct BytePattern {
    std::vector<BYTE> bytes;  // 通配位填 0
    std::string       mask;   // 每字节一个字符
};

bool      ParsePattern(const std::string& text, BytePattern& out);
DWORD_PTR FindPattern(HMODULE module, const BytePattern& pattern,
                      const char* sectionName = ".text");
LPVOID    GetPatternAddr(HMODULE module, const std::string& text, int offset,
                         const char* sectionName = ".text");
```

`mask` 语义：

| 字符 | 匹配规则 |
| --- | --- |
| `x` | 精确匹配该字节 |
| `?` | 整字节通配 |
| `h` | 高半字节通配，低半字节精确 |
| `l` | 低半字节通配，高半字节精确 |

支持的文本写法（大小写不敏感）：

| 写法 | 说明 |
| --- | --- |
| `48 8B ?? ??` | 空格/制表/换行分隔 |
| `48,8B,??,??` | 逗号（`;`、`-`、`|` 同义） |
| `488B????` | 紧凑写法 |
| `48 8B ? ?`、`48 8B ** **` | 单个 `?`/`*` 也是整字节通配 |
| `48 8B ?A 4?` | 半字节通配 |
| `\x48\x8B\x??` | C 转义写法 |
| `0x48, 0x8B, 0x??` | C 数组写法 |
| `48h 8Bh 4h` | MASM `h` 后缀（单个十六进制位必须带 `h`） |
| `... // 注释`、`... # 注释` | 到行尾为注释 |

非法输入一律返回 `false`（空串、单个无后缀十六进制位、非十六进制字符、截断的 `\x` 等），不会静默解析成 0。

### 5.5 IAT（`RemoteMem/IAT.h`）

```cpp
IAT   FindIAT(HMODULE hMod, LPCSTR importDll, LPCSTR func); // 返回 IAT 槽位地址
void* GetIATValue(IAT slot);          // 读槽位里已解析的函数地址
void* SetIATValue(IAT slot, void* pNew); // 写槽位，返回旧值
```

- `FindIAT` 只在存在 `OriginalFirstThunk` 时按名字匹配（加载后 `FirstThunk` 已是解析后的地址）；
- **返回的是槽位地址**，不是槽位里的值。调用方必须用 `SetIATValue(slot, newFunc)`；
- `SetIATValue` 内部用 `LocalWriteMemory(slot, &pNew, sizeof(pNew))`，不能把 `pNew` 直接当缓冲区。

### 5.6 E8 call（`RemoteMem/call.h`）

```cpp
void* GetCallTarget(void* call_E8);              // 非 E8/读取失败 → nullptr
bool  SetCallTarget(void* call_E8, void* target); // 非 E8/超出 ±2GB/写失败 → false
```

- 只处理 `E8 rel32`（5 字节近调用）；
- 目标必须落在 rel32 的 ±2GB 范围内，越界直接失败且不写半个 rel32；
- 写入后调用 `FlushInstructionCache`，避免其他核执行旧指令。

## 6. 依赖关系

| 阶段 | 依赖 |
| --- | --- |
| 编译 | `libInjecter/`、`..`（解决方案根）、`third_party`（asmjit 头） |
| 链接 | `ntdll.lib`（`NtCreateThreadEx` 等） |
| 静态库合并 | `libInjecter.lib` 被 `Main.exe`、`Hook.dll` 链接；asmjit 的 `.obj` 随之进入最终二进制 |
| 运行 | 目标进程需允许 `OpenProcess(PROCESS_ALL_ACCESS)`；跨位数注入需要对应位数的 stub/加载器 |

## 7. 构建

```powershell
& 'F:\Program\MSVS\2022\Community\MSBuild\Current\Bin\MSBuild.exe' libInjecter\libInjecter.vcxproj /p:Configuration=Release /p:Platform=x64
```

或通过 `机房工具箱2.0.Build.sln` 构建（推荐，`$(SolutionDir)` 才能正确输出到 `Lib/`）。

## 8. 验证

`README.md` 描述了 `tests/pattern_test.cpp` 的 57/59 项回归（特征码格式、节边界、E8 改写、真实 `libTDDesk2.dll` 定位），但**该目录/文件在当前工作区不存在**（`libInjecter/tests/` 未找到）。

当前可用的验证途径：

- `Hook` 的端到端用例 `Temp/e2e`（假 `libTDDesk2.dll` + `Hook_test.dll`）会覆盖 Pattern/IAT/call 的实际调用；
- `Core` 的报文/注入测试 `Temp/comdparse` 覆盖远程调用与报文；
- 若恢复 `tests/pattern_test.cpp`，按 README 的命令独立编译即可（不依赖工程）。

## 9. 注意事项

1. **位数必须匹配**：`MakeStub32`/`MakeStub64` 与目标进程一致；x86 的 `Main.exe` 不能直接对 x64 学生端做远程调用。
2. **权限**：`OpenProcess(PROCESS_ALL_ACCESS)` 在受保护进程上会失败；`Core` 会先启用 `SeDebugPrivilege`（`Entry.cpp`）。
3. **代码页写入**：改写 `E8`/IAT 时依赖 `LocalWriteMemory` 临时改保护；写入后必须 `FlushInstructionCache`。
4. **ASLR/版本**：特征码随学生端版本变化；定位失败时 `GetPatternAddr` 返回 `nullptr`，调用方必须判空（Hook 已按此处理）。
5. **±2GB 限制**：x64 下目标函数与调用点距离可能超过 rel32 范围，`SetCallTarget` 会拒绝；此时需要 trampoline/绝对跳转。
6. **远程内存生命周期**：`AllocRemoteMemoryory` 分配的内存必须由 `FreeRemoteMemoryory` 释放，异常路径也要清理。
7. **`IAT.h` 的 `DECLARE_IAT`** 用了一个中文占位成员名，属于实现细节；不要依赖 `IAT` 的具体结构布局。
8. **`libInjecter.h` 只聚合了 `RemoteMemoryIO.h`**，Pattern/IAT/call 需要单独包含对应头文件。

## 10. 参考文件

- `libInjecter/libInjecter.vcxproj`
- `libInjecter/RemoteMem/remotememoryIO.h/.cpp`
- `libInjecter/RemoteMem/Pattern.h/.cpp`
- `libInjecter/RemoteMem/IAT.h/.cpp`
- `libInjecter/RemoteMem/call.h/.cpp`
- `libInjecter/shellcode/ShellcodeBuilder.h/.cpp`
- `libInjecter/README.md`
- `Hook/Hooks.cpp`、`Hook/helper/helper.cpp`（实际调用点）

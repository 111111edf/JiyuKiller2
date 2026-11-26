# libInjecter

远程/本地注入与内存改写工具库（`StaticLibrary`，v143，C++17，Unicode）。
为 `Hook` 等模块提供：远程代码调用、本地/远程内存读写、PE 导入表改写、E8 call 改写、特征码扫描。

## 目录结构

```
libInjecter/
├─ libInjecter.h            聚合头
├─ RemoteMem/
│  ├─ remotememoryIO.h/.cpp 内存读写、远程调用（RemoteCallCtx / MakeStub32|64）
│  ├─ Pattern.h/.cpp        特征码：文本解析 + 节内扫描 + 偏移定位
│  ├─ IAT.h/.cpp            导入表定位与改写（FindIAT / GetIATValue / SetIATValue）
│  └─ call.h/.cpp           `E8 rel32` 调用的读取与改写（GetCallTarget / SetCallTarget）
├─ shellcode/               远程 stub 构造
└─ third_party/asmjit/      汇编器（远程调用 stub 用）
```

## Pattern：特征码

```cpp
BytePattern pattern;                       // bytes + mask
ParsePattern(text, pattern);               // 文本 → BytePattern（失败返回 false）
FindPattern(module, pattern);              // 默认在 .text 内找首个匹配，未找到返回 0
GetPatternAddr(module, text, offset);      // 解析 + 查找 + 偏移（偏移越界/未命中返回 nullptr）
```

`mask` 每个字节一个字符：`x` 精确、`?` 整字节通配、`h` 高半字节通配、`l` 低半字节通配。

支持的输入格式（大小写不敏感，详见 `Pattern.cpp` 顶部）：

| 写法 | 说明 |
|---|---|
| `48 8B ?? ??` | 空格/制表/换行分隔 |
| `48,8B,??,??` | 逗号（`;` `-` `\|` 同义） |
| `488B????` | 紧凑写法 |
| `48 8B ? ?`、`48 8B ** **` | 单个 `?`/`*` 也是整字节通配 |
| `48 8B ?A 4?` | 半字节通配（`?A` 高半字节任意，`4?` 低半字节任意） |
| `\x48\x8B\x??` | C 转义写法 |
| `0x48, 0x8B, 0x??` | C 数组写法 |
| `48h 8Bh 4h` | MASM 的 `h` 后缀（单个十六进制位必须带 `h`） |
| `... // 注释`、`# 注释` | 到行尾为注释 |

不接受的写法返回 `false`（不会静默产出错误字节）：空串、单个无后缀十六进制位、非十六进制字符、截断的 `\x`。

已修正的扫描问题：

- 特征码长度 > 节大小时会下溢（`size - patternLen`）导致越界读/挂死 → 先判长度。
- 循环上界少一（`< size - patternLen`）导致节末尾的匹配漏掉 → 改为 `<= 最后一个可能起点`。
- 空特征码会匹配到节首 → 判空返回 0。
- 未命中时 `GetPatternAddr` 曾把 `offset` 当地址返回 → 返回 `nullptr`，并校验偏移落在模块映像内。

## call：`E8 rel32` 改写

```cpp
void* target = GetCallTarget(pCall);   // 不是 E8 或读取失败 → nullptr
bool  ok     = SetCallTarget(pCall, newTarget);  // 越界/非 E8/写入失败 → false
```

约束与已修正问题：

- 只处理 `E8 rel32`（5 字节近调用）；操作码改用 `LocalReadMemory` 读取，不再直接解引用野指针（非法地址返回失败而不是崩溃）。
- 目标必须落在 rel32 的 ±2GB 内；越界直接返回 `false` 且不写字节（x64 下真实存在）。
- 写入后调用 `FlushInstructionCache`，避免其他核继续执行旧指令。
- 拒绝时不会留下写坏的半个 rel32。

## 校验

`tests\pattern_test.cpp`（x86 / x64 均可编译运行）覆盖：

- 文本格式解析，含各类非法输入；
- 合成 PE 的节扫描边界：节首、节末最后一个可能位置、特征码比节长、空特征码、半字节通配、不存在的节；
- 真实模块 `.text` 扫描；
- `E8` 的读取/改写/执行、非 `E8`、非法地址、越界（x64 才有真正超出 ±2GB 的用例）；
- 现有极域特征码回归：`libTDDesk2.dll` 的两处 `call sub_10020710` 都能定位到 `E8` 且指向同一函数；
  旧的 `call1+50` 组合落在 `0xC4` 上（断言必须不是 `E8`），防止回退。

构建与运行（在仓库根目录、先 `vcvarsall x86`）：

```
cl /nologo /EHsc /utf-8 /std:c++17 /I libInjecter libInjecter\tests\pattern_test.cpp ^
   /Fe:Temp\pattern_test.exe /link /LIBPATH:Lib\Win32 libInjecter.lib base.lib user32.lib
Temp\pattern_test.exe [libTDDesk2.dll 路径]
```

`libTDDesk2.dll` 不存在时该段自动跳过（可用 argv[1] 指定路径）。
最近结果：x86 `check 57, failed 0`、x64 `check 59, failed 0`，`RESULT: PASS`。

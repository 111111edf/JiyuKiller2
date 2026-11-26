# file 模块

本目录提供基础文件路径与文件 I/O 工具，不承载业务逻辑。

## 文件清单

| 文件 | 职责 |
| --- | --- |
| `file_path.h` | `PathString` / `PathChar` 平台路径类型定义 |
| `file_util.h/.cpp` | 路径、路径转 UTF-8、目录、文件存在性、一次性读写、流式 `FileHandle` |
| `file_util_win.cpp` | Windows 平台实现（宽字符路径） |
| `file_util_posix.cpp` | POSIX 平台实现 |

## 流式文件句柄：FileHandle

`FileHandle` 是本模块新增的流式 I/O 层，生命周期固定为：

```text
Open -> Read / Write / Seek / Tell / Flush -> Close
```

它独占一个文件句柄，析构时自动 `Close`，支持移动、禁止拷贝。底层复用
`nbase::OpenFile` / `nbase::CloseFile`（Windows 下为 `_wfsopen` 宽字符路径），
没有另写一套平台打开逻辑；一次只持有一个文件。

### 打开方式

| `FileOpenMode` | 底层模式 | 语义 |
| --- | --- | --- |
| `kRead` | `"rb"` | 只读；文件必须存在 |
| `kWrite` | `"wb"` | 只写；创建或截断 |
| `kReadWrite` | `"r+b"` | 读写；文件必须存在 |
| `kReadWriteCreate` | `"w+b"` | 读写；创建或截断 |
| `kAppend` | `"ab"` | 追加写；不存在则创建，写位置在末尾 |

`Open` 失败、路径为空、重复打开、非法模式都会返回 `false`，原因见
`LastError()`。

### 读 / 写语义

- `Read(buffer, size, &bytes_read)`：一次读取至多 `size` 字节。
  - 返回 `false` 仅表示 I/O 错误；
  - 到 EOF 返回 `true`，`bytes_read` 可能小于请求值（或为 0）；
  - `bytes_read` 可传空指针。
- `Write(data, size, &bytes_written)`：一次写入至多 `size` 字节。
  - 返回 `false` 表示 I/O 错误；
  - 允许短写；返回 `true` 时调用方应检查 `bytes_written`，需要写全时用
    `WriteAll`；
  - `bytes_written` 可传空指针。
- `WriteAll(data, size)`：循环写入直到全部写完；短写自动续写，若某次没有
  任何进展或出错则返回 `false`。
- `Seek(offset, origin)`：支持 `kBegin` / `kCurrent` / `kEnd`，使用 64 位
  偏移；POSIX 下本翻译单元启用 `_FILE_OFFSET_BITS=64`。
- `Tell(&offset)`：返回当前 64 位位置。
- `Flush()`：刷新输出缓冲；只读句柄调用为无操作。
- `HasError()`：底层流错误状态或最近一次操作是否失败；供需要错误探测的
  适配层使用（例如 `zip_util` 的 `zerror` 回调）。

追加模式（`kAppend`）下 `Seek`/`Tell` 可用于读取位置，但底层 `"ab"` 流的
写入始终落在文件末尾。

### 错误与并发

- 每个可失败操作开始时清空 `LastError()`，失败时写入原因（含 `errno`）；
- `Close()` 未打开时返回 `true`；关闭失败时句柄已失效，原因保留在
  `LastError()`；
- 同一 `FileHandle` 不是线程安全的；多线程请各用各的句柄。

### 与原有 API 的关系

- `OpenFile` / `CloseFile`：保留为底层 `FILE*` 包装，供需要直接使用 stdio
  或既有代码（如 `zip_util`）使用；
- `ReadFile` / `WriteFile` / `ReadFileToString`：保留为一次性便捷接口；
- `PathToUtf8`：共享的路径转 UTF-8（Windows 下 UTF-16 -> UTF-8），供
  `zip_util` / `json_util` 等错误信息与日志复用；
- `FileHandle`：需要分块、定位、追加、显式刷新等流式场景时使用。

## 构建与验证

`FileHandle` 实现在 `file_util.cpp`，不需要新增源文件或修改工程文件；
`base.vcxproj` / `Base/CMakeLists.txt` 已包含该目录。

验证程序位于 `Base/Temp/file_verify/`（不参与工程编译）：

- `test_file_handle.cpp`：覆盖写入/读取、EOF、短读、读后写、追加、截断、
  `WriteAll`、`Seek`/`Tell`/`Flush`、错误路径、移动语义、中文路径和 8 MiB
  分块读写；
- `check_output.py`：用 Python 独立校验生成文件的字节内容与长度；
- `build_test.cmd`：按 x64 / Win32、Debug / Release 组合编译。

本地验证结果：

- x64 Debug、x64 Release、Win32 Debug、Win32 Release 编译并运行通过；
- C++ 测试 `ALL FILE HANDLE TESTS PASSED`；
- Python 交叉校验 `ALL FILE CROSS-CHECKS PASSED`。

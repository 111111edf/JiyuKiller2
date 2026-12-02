# util 模块

本目录是 `base` 的通用工具层，只放与业务无关、可被全仓库复用的实现。

## 文件清单

| 文件 | 职责 |
| --- | --- |
| `at_exit.h/.cpp` | 进程退出回调 |
| `base64.h/.cpp` | Base64 编解码（复用 `third_party/modp_b64`） |
| `cmd_line_args.h/.cpp` | 命令行解析 |
| `string_number_conversions.h/.cpp` | 字符串与数值互转 |
| `string_util.h/.cpp` | 字符串、编码、格式化工具 |
| `stringize_macros.h` | 宏字符串化 |
| `template_util.h` | 模板辅助 |
| `unicode.h` | Unicode 字符类型 |
| `valuemap.h` | 轻量键值容器 |
| `json_util.h/.cpp` | JSON 解析 / 序列化封装（本文件重点） |
| `zip_util.h/.cpp` | ZIP 压缩 / 解压封装 |

## base64：Base64 编解码

算法复用 `third_party/modp_b64`，本层只做参数校验和两种输出形式：

| 需求 | API |
| --- | --- |
| 编码到字符串 | `Base64Encode(input, std::string*)` |
| 解码到字符串 | `Base64Decode(input, std::string*)` |
| 编码到调用方字节缓冲区 | `Base64Encode(input, unsigned char*, capacity)` |
| 解码到调用方字节缓冲区 | `Base64Decode(input, unsigned char*, capacity)` |
| 预先计算缓冲区大小 | `Base64EncodedLength(size)` / `Base64DecodedLength(input)` |

- 字节缓冲区版本不额外分配内存，直接把结果写进调用方缓冲区并返回写入字节数；
  `output` 传 `nullptr` 时不做编解码，只返回所需容量，可用于先申请空间；
- 编码结果末尾会写一个 `'\0'`（可直接当 C 字符串用），所以编码所需容量为
  `Base64EncodedLength(n) + 1`（该函数返回值不含 `'\0'`）；
- `Base64DecodedLength` 按长度和末尾 `'='` 精确计算解码字节数，缓冲区容量
  恰好等于该值即可；它返回 0 表示输入为空或长度不是 4 的倍数；
- 解码失败（含非法字符等）返回 0，此时 `output` 中可能已写入部分数据，
  只有返回值大于 0 时内容才有意义；
- `modp_b64` 的 C 接口用 `int` 传递长度，输入超过 `INT_MAX` 时直接返回 0。

## zip_util：ZIP 压缩 / 解压

### 职责与分层

`zip_util` 是仓库内唯一通用的 ZIP 封装，不实现压缩算法，也不实现密码算法：

- **归档格式**：复用 `third_party/minizip-ng` 4.2.2（`mz_zip.c` 及其
  `compat/` 兼容层），已编译进 `base.lib`；
- **压缩算法**：复用 `third_party/zlib`（store 直接拷贝，deflate 走 zlib）；
- **密码算法**：复用 minizip-ng 的 PKWARE / WinZip AES 流，AES-CTR、
  HMAC-SHA1、PBKDF2 由 `mz_crypt_openssl.c` 调用 OpenSSL 实现；
- **文件 / 内存 I/O**：`zip_util.cpp` 内实现两个 `zlib_filefunc64_def` 适配层；
  文件回调复用 `nbase::FileHandle`（`file/file_util.h`），不再直接调用
  stdio，内存回调仍由本模块实现；
- **本层只负责**：来源与目标编排、归档内名称校验 / 路径安全、加密方式与
  强度选项、临时文件 + 原子替换、错误信息与大小 / CRC 校验。

公开头文件 `zip_util.h` 不包含 `zlib.h` / minizip-ng 头文件，调用方无需感知底层库。

### API 与需求对应

| 需求 | API |
| --- | --- |
| 压缩一个或多个文件 | `ZipCompressFiles` |
| 压缩一个或多个文件到内存 | `ZipCompressFilesToMemory` |
| 压缩一个或多个内存数据 | `ZipCompressMemory` |
| 压缩一个或多个内存数据到内存 | `ZipCompressMemoryToMemory` |
| 解压到文件（单个） | `ZipReader::ExtractToFile` |
| 解压到目录（多个） | `ZipReader::ExtractToDirectory`（全部）/ 指定名称重载 |
| 解压到内存（单个） | `ZipReader::ExtractToMemory(name, data)` |
| 解压到内存（多个） | `ZipReader::ExtractToMemory(names, entries)` / `ExtractAllToMemory` |
| 对已有文件设置 / 取消密码 | `ZipChangePassword` |
| 包内查找文件 | `ZipReader::FindEntry` |
| 来源：文件 / 内存 | `ZipReader::OpenFile` / `OpenMemory`；压缩 API 分离 |
| 密码 | `ZipOptions::password`、`ZipReader::SetPassword`、`ZipChangePassword` |

`ZipReader` 一个实例对应一个归档，非线程安全；多线程请各用各的实例。
`OpenMemory` 不复制数据，调用方必须保证内存在 `Close()` 前有效且不被修改。

### 格式与能力

- 标准 ZIP，读写 ZIP64（写入时对接近 4 GiB 的条目自动启用 ZIP64）；
- 压缩方式：`kStore`（0）与 `kDeflate`（8）；
- 归档内名称按 UTF-8 处理，分隔符统一为 `/`；写入 UTF-8 名称时由
  `zip_util` 设置通用标志第 11 位；
- 读取历史归档时，名称不是合法 UTF-8 且未设置 UTF-8 标志的，在 Windows 下
  回退到 `CP_ACP` 解码（与常见 Windows 解压工具一致）；路径分隔符仍按 `\` 和
  `/` 处理；
- 支持目录条目、条目注释、全局注释、MS-DOS 时间戳；
- 解压时按中央目录给出的 CRC（AE-1）或 AES 认证码校验；密码错误或数据损坏
  都会失败，不会返回半截数据；
- 不支持：bzip2 / LZMA / Zstandard / PPMd（本集成只编译 store / deflate 与
  密码流）、分卷 ZIP、ZIP 内 Unix 符号链接元数据（符号链接条目会按普通文件
  写入内容）。

### 密码

ZIP 密码支持两种方案，由 `ZipOptions::encryption` 选择：

- **PKWARE ZipCrypto**（默认）：兼容 Windows 资源管理器、7-Zip、WinRAR、
  Python `zipfile` 等常见实现；强度弱，只适合兼容旧工具；
- **WinZip AES**：`ZipOptions::encryption = ZipEncryption::kWinZipAes`，
  `aes_strength` 可选 AES-128 / AES-192 / AES-256（默认 256）。写入使用
  AE-1，读取支持 AE-1 与 AE-2；AES 的密钥派生（PBKDF2-HMAC-SHA1）、
  AES-CTR 与 HMAC-SHA1 由 minizip-ng 通过 OpenSSL 实现。

行为说明：

- 空密码表示不加密；选择 AES 但密码为空会直接失败；
- AES / ZipCrypto 的密码验证、空文件密码验证和 AES 认证码校验都由
  minizip-ng 完成，`zip_util` 不再维护第二套密码算法；
- `ZipChangePassword` 可在不加密 / 有密码 / 换密码之间重写归档，`new_password`
  为空即取消密码；重写时按条目保留原有方案：AES 条目仍为 AES 并保留强度，
  ZipCrypto / 未加密条目使用 ZipCrypto（与原行为一致）；
- 重写保留条目名称、内容、压缩方式、DOS 时间戳、条目注释和全局注释；不保留
  ZIP 外部属性（Unix 权限、符号链接标记等）。

**安全提示**：ZipCrypto 是遗留的弱加密，存在已知明文攻击，不应保护真正的
机密数据；WinZip AES 明显更强，但 ZIP 密码方案整体仍建议只作为兼容格式。
需要更强保护时请使用 `base/encrypt` 的 AES-GCM / ChaCha20-Poly1305 对内容
单独加密。

### 路径安全

解压前会先校验**全部**条目，任何一条不合法都不会开始写文件：

- 拒绝绝对路径、盘符（`C:`）、`..` 组件、NUL、控制字符；
- Windows 下拒绝名称中的 `:`（避免写入 NTFS 备用数据流）、结尾为 `.` 或空格、
  以及设备名（`CON`、`PRN`、`AUX`、`NUL`、`COM1..9`、`LPT1..9`、`CONIN$`、
  `CONOUT$`）组件；
- Windows 下按 ASCII 大小写不敏感检测重复路径 / 文件与目录冲突；
- 不会创建符号链接，符号链接条目按普通文件处理；
- 单个文件解压使用同目录临时文件 + 原子替换；目标已存在时由
  `overwrite` 决定是否替换；
- 目录解压会先完成校验和目录创建，再逐条写入；如果中途 I/O 失败，之前已
  写出的条目会保留（不做整体回滚），失败原因在 `LastError()` 中。

解压到目录时不会阻止目标目录中**已存在**的符号链接 / junction 被跟随；
调用方应保证输出目录本身可信。

### 构建与依赖

- `base.vcxproj` / `base.vcxproj.filters`：加入 `util/zip_util.cpp`、
  `util/zip_util.h`，以及 `third_party/minizip-ng` 的
  `mz_zip.c` / `mz_strm*.c` / `mz_crypt*.c` / `mz_os*.c` /
  `compat/{ioapi,unzip,zip}.c`；
- `Base/CMakeLists.txt`：`MINIZIP_SRC` 显式加入同一组源文件；
- 编译定义：`HAVE_ZLIB`、`ZLIB_COMPAT`、`HAVE_PKCRYPT`、`HAVE_WZAES`；
- `mz_config.h` 是固定平台配置；`mz_crypt_openssl.c` 使用工程已有的
  OpenSSL include 与 `libcrypto`；
- `third_party/zlib/contrib/minizip` 已删除，归档层统一使用 minizip-ng；
  `third_party/minizip-ng-4.2.2-raw` 保留为原始参考树；
- 不编译 minizip-ng 的命令行工具、未启用的 bzip2/lzma/zstd/ppmd 流，以及
  `mz_zip_rw.c`；文件 I/O 使用本模块基于 `nbase::FileHandle` 的适配层。

### 验证

验证程序位于 `Base/Temp/zip_verify/`（不参与工程编译）：

- `make_fixtures.py`：用 Python 生成恶意路径、保留设备名、外部 UTF-8 / 目录
  条目、长名称、坏 CRC、空归档、强制 ZIP64、独立实现的 ZipCrypto，以及
  WinZip AES-128/192/256/AE-2 夹具；AES 夹具需要 `pyzipper`
  （`pip install --target pylibs pyzipper`）；
- `test_zip.cpp`：C++ 端覆盖文件 / 内存来源、store / deflate、单个 / 多个
  解压、文件 / 目录 / 内存目标、ZipCrypto、AES-128/192/256、AE-1/AE-2 读取、
  密码重写（保留 AES 方案与强度）、查找、路径穿越、坏 CRC、ZIP64、长名称等；
- `check_output.py`：用 Python 的独立 `zipfile` / `pyzipper` 校验 C++ 写出的
  归档（名称、CRC、注释、压缩方式、ZipCrypto 互通性、AES 强度 / 内容和
  UTF-8 名称）；
- `build_test.cmd`：按 x64 / Win32 与 Debug / Release 组合编译测试程序。

本地验证结果：

- `base.vcxproj`：x64 Debug、x64 Release、Win32 Debug、Win32 Release 均编译通过；
- CMake（VS 2022 x64 Debug）`base` 目标编译通过；
- 上述四个测试程序全部 `ALL ZIP TESTS PASSED`；
- Python 交叉校验全部 `ALL ZIP CROSS-CHECKS PASSED`；
- WinZip AES 双向验证通过：`zip_util` 写出的 AES-128/192/256 归档可被
  pyzipper 读取，pyzipper 写出的 AES AE-1/AE-2 归档可被 `zip_util` 解压。

验证过程中还修复了 `file_util.cpp` 的 `ParsePathComponentsT` 越界读取：
旧实现在解析完最后一个路径组件后会 `++next` 越过 `'\0'` 继续读取未初始化
内存，Debug 下会导致 `CreateDirectory` 创建带随机后缀的目录；新实现只按
分隔符切分组件，不再读过字符串末尾。

## json_util：JSON 解析 / 序列化

### 职责与分层

`json_util` 是仓库内唯一通用的 JSON 封装，不实现 JSON 词法 / 语法解析：

- **解析 / 序列化**：复用 `third_party/json`（nlohmann/json 3.12.0 的
  single-header 发行版），已复制到 `Base/third_party/json`；
- **公开 API**：`JsonValue` 用 pimpl 隐藏 nlohmann 类型，`json_util.h` 不包含
  第三方头文件，避免把近 1 MB 的模板头文件传播到所有 `base.h` 调用方；
- **文件 I/O**：复用 `file/file_util.h` 的 `ReadFileToString` / `FileHandle`；
- **本层只负责**：JSON 值语义、类型查询与转换、对象 / 数组修改、UTF-8 与 BOM
  处理、错误信息、文件读写编排。

### 覆盖范围

- 所有 JSON 值类型：`null`、布尔、有符号整数、无符号整数、浮点数、字符串、
  数组、对象，以及任意层级嵌套；
- 顶层可以是任意值，不要求必须是对象 / 数组；
- UTF-8 文本；解析接受 UTF-8 BOM，输出默认 UTF-8，可切换 ASCII-only；
- Unicode 转义、代理对、控制字符转义、空字符串、空数组 / 对象；
- 对象保留插入 / 解析顺序（`ordered_json`）；重复键按 nlohmann/json 的行为
  处理（后值覆盖前值）；
- 64 位有符号 / 无符号整数与 double；
- 构造、查询、修改、复制 / 移动、结构比较、紧凑 / 缩进输出；
- 文件读写（路径复用 `PathString`，Windows 下为宽字符）。

### 明确的限制

- JSON 文本只支持 UTF-8；不支持 UTF-16 / UTF-32 输入；
- 不提供任意精度整数；超出 64 位整数范围的值由 nlohmann/json 按 double
  处理或解析失败，可能丢失精度；
- JSON 标准不允许 NaN / Infinity；可以构造这类值，但 `Dump` 会失败，不会
  静默输出成 `null`；
- 不暴露 CBOR / MessagePack / BSON 等二进制格式，也不提供 JSON Pointer /
  JSON Patch 的额外封装；这些不属于 JSON 文本本身；
- 解析 / 序列化是递归的，极深的嵌套会消耗栈空间。

### API 概览

| 需求 | API |
| --- | --- |
| 解析字符串 / 内存 | `JsonParse(text, value, error)` / `JsonParse(data, size, value, error)` |
| 解析文件 | `JsonParseFile(path, value, error)` |
| 序列化到字符串 | `JsonValue::Dump(&text, pretty, indent, ensure_ascii, &error)` |
| 序列化到文件 | `JsonSerializeFile(value, path, ...)` |
| 类型判断 | `JsonValue::Type` / `IsNull` / `IsBoolean` / `IsInteger` / `IsUnsigned` / `IsFloat` / `IsNumber` / `IsString` / `IsArray` / `IsObject` |
| 标量读取 | `GetBool` / `GetInt64` / `GetUint64` / `GetDouble` / `GetString` |
| 数组 | `Size` / `Get(index)` / `Set(index)` / `Append` / `Insert` / `Remove(index)` / `Elements` |
| 对象 | `Size` / `Contains` / `Get(key)` / `Set(key)` / `Remove(key)` / `Keys` / `Entries` |
| 构造 | `JsonValue(...)` / `JsonValue::Array()` / `JsonValue::Object()` |
| 清空 / 复位 | `Clear` / `Reset` |

`JsonType` 对整数区分 `kInteger`（有符号）与 `kUnsigned`（无符号）；解析
非负整数时 nlohmann/json 通常得到 `kUnsigned`。`IsInteger()` 覆盖有符号和
无符号整数，精确类型用 `Type()` / `IsUnsigned()` 判断。`GetInt64` /
`GetUint64` 会在可表示范围内做有符号 / 无符号互转，`IsNumber` 则覆盖全部
数字类型。对象比较按 JSON 语义忽略键顺序。

### 构建与依赖

- `third_party/json/nlohmann/json.hpp`（single-header）与
  `json_fwd.hpp`、`LICENSE.MIT`；原始 `json-3.12.0-raw` 保留为参考树；
- `base.vcxproj` / `base.vcxproj.filters` 加入 `util/json_util.h/.cpp`；
  `Base/CMakeLists.txt` 的 `aux_source_directory(util)` 自动收集 `.cpp`；
- `json_util.cpp` 通过相对路径包含 single-header，`base.h` 只包含
  `util/json_util.h`，不暴露 nlohmann 类型。

### 验证

验证程序位于 `Base/Temp/json_verify/`（不参与工程编译）：

- `test_json.cpp`：覆盖全部类型、顶层标量、64 位整数边界、Unicode /
  代理对 / 转义、BOM、对象顺序、重复键、非法 JSON、非法 UTF-8、NaN /
  Infinity 拒绝、文件读写、复制 / 移动、200 层嵌套；
- `check_output.py`：用 Python 标准 `json` 独立校验 C++ 写出的
  `all_types.json`、`中文.json`、`compact.json`、`ascii.json` 与 `bom.json`；
- `build_test.cmd`：按 x64 / Win32 与 Debug / Release 组合编译测试程序。

本地验证结果：

- x64 Debug / x64 Release / Win32 Debug / Win32 Release 编译通过；
- 四套测试程序全部 `ALL JSON TESTS PASSED`；
- Python 交叉校验全部 `ALL JSON CROSS-CHECKS PASSED`；
- CMake（VS 2022 x64 Debug）`base` 目标编译通过。


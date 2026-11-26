// ZIP 压缩 / 解压工具（封装 third_party/zlib 与 contrib/minizip）。
//
// 能力：
//   - 来源：文件、内存数据；
//   - 格式：标准 ZIP（含 ZIP64），压缩方式为 store / deflate；
//   - 压缩：一个或多个文件、一个或多个内存条目 -> ZIP 文件 / 内存；
//   - 解压：ZIP 文件 / 内存 ZIP -> 单个文件、目录（多个）、单个内存、
//     多个内存；
//   - 密码：传统 PKWARE ZipCrypto 或 WinZip AES（AE-1 写入，AE-1/AE-2 读取），
//     可对已有 ZIP 设置、修改、取消密码；
//   - 查找：按归档内名称查找条目。
//
// 约定：
//   - 归档内文件名统一使用 UTF-8，路径分隔符为 '/'；写入时校验名称合法，
//     并拒绝绝对路径、盘符、'..' 等可能逃逸解压目录的条目；
//   - 文件系统路径使用 nbase::PathString（Windows 下为宽字符）；
//   - 所有输出参数仅在函数成功时写入；失败原因见 LastError() 或 error。
//
// 详细设计与限制见 Base/util/README.md。

#ifndef BASE_UTIL_ZIP_UTIL_H_
#define BASE_UTIL_ZIP_UTIL_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "base/base_export.h"
#include "base/file/file_path.h"

namespace nbase {

/// ZIP 条目的压缩方式。
enum class ZipCompression {
    kStore,    // 仅存储（不压缩）
    kDeflate,  // DEFLATE 压缩
};

/// 密码加密方式。
enum class ZipEncryption {
    kZipCrypto,  // 传统 PKWARE ZipCrypto（兼容旧工具）
    kWinZipAes,  // WinZip AES（写入 AE-1；读取支持 AE-1 / AE-2）
};

/// WinZip AES 密钥强度。
enum class ZipAesStrength : uint8_t {
    kAes128 = 1,  // AES-128
    kAes192 = 2,  // AES-192
    kAes256 = 3,  // AES-256（推荐）
};

/// 创建 ZIP 时的选项。
struct ZipOptions {
    ZipCompression compression = ZipCompression::kDeflate;
    /// 压缩级别：-1 表示 zlib 默认级别，其它合法值为 0..9。
    int level = -1;
    /// UTF-8 密码；为空表示不加密。密码不能包含 '\0'。
    std::string password;
    /// 密码加密方式；仅在 password 非空时生效。
    ZipEncryption encryption = ZipEncryption::kZipCrypto;
    /// WinZip AES 强度；仅在 encryption == kWinZipAes 时生效。
    ZipAesStrength aes_strength = ZipAesStrength::kAes256;
    /// ZIP 全局注释（UTF-8）；为空表示无注释。
    std::string comment;
};

/// ZIP 内的条目信息。
struct ZipEntryInfo {
    /// 归档内名称（UTF-8；历史 ZIP 可能为本地代码页字节）。
    std::string name;
    /// 解压后大小。
    uint64_t uncompressed_size = 0;
    /// 压缩后大小（含加密头 / AES 头尾）。
    uint64_t compressed_size = 0;
    /// 未压缩数据的 CRC-32（AE-2 条目为 0）。
    uint32_t crc32 = 0;
    /// 实际压缩方法：0 = store，8 = deflate；AES 条目返回其实际方法。
    int compression_method = 0;
    /// 是否为目录条目（名称以 '/' 结尾）。
    bool is_directory = false;
    /// 是否设置了密码（ZIP 通用标志第 0 位）。
    bool is_encrypted = false;
    /// 是否为 WinZip AES 条目。
    bool is_aes = false;
    /// WinZip AES 强度：1/2/3 = AES-128/192/256；非 AES 为 0。
    uint8_t aes_strength = 0;
    /// WinZip AES 版本：1 = AE-1，2 = AE-2；非 AES 为 0。
    uint16_t aes_version = 0;
    /// 名称是否为 UTF-8（ZIP 通用标志第 11 位）。
    bool name_is_utf8 = false;
    /// MS-DOS 日期时间（高 16 位日期，低 16 位时间）。
    uint32_t dos_date = 0;
    /// 条目注释（UTF-8/原始字节）。
    std::string comment;
};

/// 内存中的 ZIP 条目（名称 + 内容）。
struct ZipMemoryEntry {
    std::string name;
    std::string data;
};

/// ZIP 读取器：支持从文件或内存打开，查找、列目录、解压到内存 / 文件 /
/// 目录。一个实例对应一个 ZIP；非线程安全，多线程请各用各的实例。
class BASE_EXPORT ZipReader {
public:
    ZipReader();
    ~ZipReader();

    ZipReader(const ZipReader&) = delete;
    ZipReader& operator=(const ZipReader&) = delete;

    // ---------------------------- 打开 / 关闭 ----------------------------
    /// 从文件打开。打开前会关闭当前归档；失败时保持关闭状态。
    bool OpenFile(const PathString& path);
    /// 从内存打开。data 必须在本对象关闭前保持有效且不被修改。
    bool OpenMemory(const void* data, size_t size);
    /// 从内存打开（std::string 重载）。
    bool OpenMemory(const std::string& data) {
        return OpenMemory(data.data(), data.size());
    }
    /// 关闭当前 ZIP；未打开时调用无副作用。
    void Close();
    /// 是否已打开。
    bool IsOpen() const;

    // ---------------------------- 选项 ----------------------------
    /// 设置解压密码；空字符串表示无密码。密码不能包含 '\0'。
    void SetPassword(const std::string& password);
    /// 最后一次失败的描述；成功操作不会清空历史信息。
    const std::string& LastError() const;

    // ---------------------------- 查询 ----------------------------
    /// 列出全部条目（按中央目录顺序）。失败时 entries 保持原值。
    bool GetEntries(std::vector<ZipEntryInfo>& entries);
    /// 读取 ZIP 全局注释。失败时 comment 保持原值。
    bool GetComment(std::string& comment);
    /// 查找条目。info 可为空；找不到返回 false。
    bool FindEntry(const std::string& name, ZipEntryInfo* info = nullptr);

    // ---------------------------- 解压 ----------------------------
    /// 解压单个条目到内存。失败时 data 保持原值。
    bool ExtractToMemory(const std::string& name, std::string& data);
    /// 解压多个指定条目到内存（按 names 顺序）。目录条目会失败；任一失败
    /// 则 entries 保持原值。
    bool ExtractToMemory(const std::vector<std::string>& names,
                         std::vector<ZipMemoryEntry>& entries);
    /// 解压全部文件条目到内存（目录条目被跳过）。失败时 entries 保持原值。
    bool ExtractAllToMemory(std::vector<ZipMemoryEntry>& entries);

    /// 解压单个条目到文件。overwrite=false 且目标已存在时失败。
    bool ExtractToFile(const std::string& name,
                       const PathString& output_path,
                       bool overwrite = true);
    /// 解压全部条目到目录。目录条目会创建目录，文件条目会创建父目录。
    bool ExtractToDirectory(const PathString& directory, bool overwrite = true);
    /// 解压指定条目到目录（按 names 顺序）。目录条目会创建目录。
    bool ExtractToDirectory(const std::vector<std::string>& names,
                            const PathString& directory,
                            bool overwrite = true);

private:
    friend bool ZipChangePassword(const PathString& zip_path,
                                  const std::string& old_password,
                                  const std::string& new_password,
                                  std::string* error);

    void SetError(const std::string& error);

    void* archive_ = nullptr;         // 内部为 unzFile，避免头文件暴露 minizip。
    void* memory_stream_ = nullptr;   // 内存打开时的 I/O 状态，Close 释放。
    std::string password_;
    std::string last_error_;
};

// ---------------------------- 压缩 ----------------------------

/// 压缩一个或多个文件到 ZIP 文件。归档内名称取源文件名；重名会失败。
BASE_EXPORT bool ZipCompressFiles(const std::vector<PathString>& files,
                                  const PathString& zip_path,
                                  const ZipOptions& options = ZipOptions(),
                                  std::string* error = nullptr);

/// 压缩一个或多个文件到内存 ZIP。
BASE_EXPORT bool ZipCompressFilesToMemory(
    const std::vector<PathString>& files,
    std::string& zip_data,
    const ZipOptions& options = ZipOptions(),
    std::string* error = nullptr);

/// 压缩一个或多个内存条目到 ZIP 文件。条目名称必须唯一。
BASE_EXPORT bool ZipCompressMemory(const std::vector<ZipMemoryEntry>& entries,
                                   const PathString& zip_path,
                                   const ZipOptions& options = ZipOptions(),
                                   std::string* error = nullptr);

/// 压缩一个或多个内存条目到内存 ZIP。条目名称必须唯一。
BASE_EXPORT bool ZipCompressMemoryToMemory(
    const std::vector<ZipMemoryEntry>& entries,
    std::string& zip_data,
    const ZipOptions& options = ZipOptions(),
    std::string* error = nullptr);

// ---------------------------- 密码 ----------------------------

/// 就地修改已有 ZIP 的密码：old_password 校验原密码，new_password 为空表示
/// 取消密码。加密方式按条目保留：原 AES 条目继续使用 AES（保留强度），
/// ZipCrypto / 未加密条目使用 ZipCrypto。会重写整个归档（保留名称、内容、
/// 压缩方式、时间戳、条目注释与全局注释），通过同目录临时文件 + 原子替换
/// 完成；失败时原文件不变。
/// Windows 下替换前必须先关闭其它打开该文件的 ZipReader（本函数自身持有的
/// reader 会在替换前关闭）。
BASE_EXPORT bool ZipChangePassword(const PathString& zip_path,
                                   const std::string& old_password,
                                   const std::string& new_password,
                                   std::string* error = nullptr);

}  // namespace nbase

#endif  // BASE_UTIL_ZIP_UTIL_H_

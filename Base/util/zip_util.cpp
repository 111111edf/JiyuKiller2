// ZIP 压缩 / 解压实现：归档层复用 third_party/zlib 的 contrib/minizip，
// 本文件只负责文件 / 内存 I/O 适配、条目校验、密码与高层 API 编排；
// 文件 I/O 适配复用 file/file_util.h 的 FileHandle。

#include "base/util/zip_util.h"

#include <atomic>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <limits>
#include <new>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "base/file/file_util.h"
#include "base/util/string_util.h"

#if defined(OS_WIN)
#include "base/win32/platform_string_util.h"
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#include "../third_party/minizip-ng/compat/ioapi.h"
#include "../third_party/minizip-ng/compat/unzip.h"
#include "../third_party/minizip-ng/compat/zip.h"

namespace nbase {
namespace {

constexpr size_t kStreamChunk = 64 * 1024;
constexpr uLong kVersionMadeBy = 0x0014;  // MS-DOS / FAT，ZIP 2.0
constexpr uint64_t kZip64Threshold =
    0xFFFFFFFFULL - (16ULL * 1024 * 1024);

void SetErrorText(std::string* error, const std::string& text) {
    if (error != nullptr) {
        *error = text;
    }
}

std::string CodeError(const char* what, int code) {
    return std::string(what) + " failed (code " + std::to_string(code) + ")";
}

bool IsValidUtf8(const std::string& text) {
    if (text.empty()) {
        return true;
    }
    return !UTF8ToUTF16(text).empty();
}

bool IsDirectoryName(const std::string& name) {
    return !name.empty() &&
           (name.back() == '/' || name.back() == '\\');
}

std::string FoldAsciiCase(const std::string& text) {
#if defined(OS_WIN)
    std::string folded = text;
    for (char& c : folded) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return folded;
#else
    return text;
#endif
}

bool IsWindowsReservedName(const std::string& component) {
#if defined(OS_WIN)
    const size_t dot = component.find('.');
    std::string base =
        FoldAsciiCase(component.substr(0, dot == std::string::npos ? component.size()
                                                                   : dot));
    if (base.empty()) {
        return false;
    }
    if (base == "con" || base == "prn" || base == "aux" || base == "nul" ||
        base == "conin$" || base == "conout$") {
        return true;
    }
    if (base.size() == 4 &&
        (base.compare(0, 3, "com") == 0 || base.compare(0, 3, "lpt") == 0) &&
        base[3] >= '1' && base[3] <= '9') {
        return true;
    }
    return false;
#else
    (void)component;
    return false;
#endif
}

// 校验归档内名称，并统一为 '/' 分隔。extraction 为 true 时额外拒绝 Windows
// 设备名、结尾点 / 空格等会被文件系统归一化后逃逸或改写目标的组件。
bool NormalizeEntryName(const std::string& input,
                        bool extraction,
                        std::string* normalized,
                        std::string* error) {
    if (input.empty()) {
        SetErrorText(error, "zip entry name is empty");
        return false;
    }
    if (input.size() > 0xFFFF) {
        SetErrorText(error, "zip entry name is too long");
        return false;
    }
    if (input.find('\0') != std::string::npos) {
        SetErrorText(error, "zip entry name contains NUL");
        return false;
    }

    std::string name = input;
    for (char& c : name) {
        if (c == '\\') {
            c = '/';
        }
    }
    if (name[0] == '/') {
        SetErrorText(error, "zip entry name is absolute: " + input);
        return false;
    }
    if (name.size() >= 2 && name[1] == ':') {
        SetErrorText(error, "zip entry name has a drive letter: " + input);
        return false;
    }

    const bool trailing_separator = name.back() == '/';
    std::string result;
    result.reserve(name.size());

    size_t pos = 0;
    while (pos <= name.size()) {
        const size_t slash = name.find('/', pos);
        const std::string part =
            (slash == std::string::npos) ? name.substr(pos)
                                         : name.substr(pos, slash - pos);
        if (part.empty() || part == ".") {
            // 空组件（"a//b"、"./a"）直接折叠。
        } else if (part == "..") {
            SetErrorText(error, "zip entry name contains '..': " + input);
            return false;
        } else {
            for (unsigned char c : part) {
                if (c < 0x20 || c == 0x7F) {
                    SetErrorText(error, "zip entry name contains control characters");
                    return false;
                }
            }
            if (extraction) {
                if (part.back() == '.' || part.back() == ' ') {
                    SetErrorText(error,
                                 "zip entry name has a trailing dot or space: " +
                                     input);
                    return false;
                }
#if defined(OS_WIN)
                // Windows 下 ':' 会打开 NTFS 备用数据流，必须拒绝。
                if (part.find(':') != std::string::npos) {
                    SetErrorText(error,
                                 "zip entry name contains ':': " + input);
                    return false;
                }
#endif
                if (IsWindowsReservedName(part)) {
                    SetErrorText(error,
                                 "zip entry name uses a reserved device name: " +
                                     input);
                    return false;
                }
            }
            if (!result.empty()) {
                result.push_back('/');
            }
            result += part;
        }
        if (slash == std::string::npos) {
            break;
        }
        pos = slash + 1;
    }

    if (result.empty()) {
        SetErrorText(error, "zip entry name is empty after normalization: " + input);
        return false;
    }
    if (trailing_separator) {
        result.push_back('/');
    }
    if (result.size() > 0xFFFF) {
        SetErrorText(error, "zip entry name is too long");
        return false;
    }
    normalized->swap(result);
    return true;
}

// 将归档内 UTF-8 名称转换为文件系统路径。历史 ZIP 可能没有设置 UTF-8 标志
// 且使用本地代码页；在 Windows 下仅在 UTF-8 非法时回退到 CP_ACP。
bool EntryNameToPath(const std::string& name,
                     bool name_is_utf8,
                     PathString* path,
                     std::string* error) {
#if defined(OS_WIN)
    std::wstring wide = UTF8ToUTF16(name);
    if (wide.empty()) {
        if (name_is_utf8) {
            SetErrorText(error, "zip entry name is not valid UTF-8: " + name);
            return false;
        }
        std::wstring fallback;
        if (!win32::MBCSToUnicode(name, fallback, CP_ACP) || fallback.empty()) {
            SetErrorText(error, "cannot decode zip entry name: " + name);
            return false;
        }
        wide.swap(fallback);
    }
    for (wchar_t& c : wide) {
        if (c == L'/') {
            c = L'\\';
        }
    }
    path->swap(wide);
    return true;
#else
    (void)name_is_utf8;
    (void)error;
    *path = name;
    return true;
#endif
}

bool JoinDirectoryPath(const PathString& directory,
                       const std::string& normalized_name,
                       bool name_is_utf8,
                       PathString* target,
                       std::string* error) {
    if (directory.empty()) {
        SetErrorText(error, "output directory is empty");
        return false;
    }
    PathString relative;
    if (!EntryNameToPath(normalized_name, name_is_utf8, &relative, error)) {
        return false;
    }
    PathString base = directory;
    if (!IsFilePathSeparator(base.back())) {
        base.push_back(kFilePathSeparators[0]);
    }
    if (relative.empty()) {
        SetErrorText(error, "zip entry name is empty");
        return false;
    }
    *target = base + relative;
    return true;
}

std::atomic<uint32_t> g_temp_counter{0};

PathString MakeTempPath(const PathString& target) {
    if (target.empty()) {
        return PathString();
    }
#if defined(OS_WIN)
    const uint32_t pid = static_cast<uint32_t>(::GetCurrentProcessId());
#else
    const uint32_t pid = static_cast<uint32_t>(::getpid());
#endif
    for (int attempt = 0; attempt < 100; ++attempt) {
        const uint32_t counter =
            g_temp_counter.fetch_add(1, std::memory_order_relaxed);
        const std::string suffix = ".tmp." + std::to_string(pid) + "." +
                                   std::to_string(counter);
        PathString candidate = target;
        candidate.append(suffix.begin(), suffix.end());
        if (!FilePathIsExist(candidate, false)) {
            return candidate;
        }
    }
    return PathString();
}

bool ReplaceFile(const PathString& source,
                 const PathString& target,
                 std::string* error) {
#if defined(OS_WIN)
    if (!::MoveFileExW(source.c_str(), target.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        SetErrorText(error,
                     "cannot replace file: " + PathToUtf8(target) +
                         " (error " + std::to_string(::GetLastError()) + ")");
        return false;
    }
    return true;
#else
    if (::rename(source.c_str(), target.c_str()) != 0) {
        SetErrorText(error,
                     "cannot replace file: " + PathToUtf8(target) +
                         " (errno " + std::to_string(errno) + ")");
        return false;
    }
    return true;
#endif
}

bool EnsureDirectory(const PathString& directory, std::string* error) {
    if (directory.empty()) {
        SetErrorText(error, "directory path is empty");
        return false;
    }
    if (FilePathIsExist(directory, true)) {
        return true;
    }
    if (FilePathIsExist(directory, false)) {
        SetErrorText(error, "path exists but is not a directory: " +
                                PathToUtf8(directory));
        return false;
    }
    if (!CreateDirectory(directory)) {
        SetErrorText(error, "cannot create directory: " + PathToUtf8(directory));
        return false;
    }
    return true;
}

uint32_t DosDateTimeNow() {
    const std::time_t now = std::time(nullptr);
    std::tm local = {};
#if defined(OS_WIN)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    uint32_t year = static_cast<uint32_t>(local.tm_year + 1900);
    if (year < 1980) {
        year = 1980;
    } else if (year > 2107) {
        year = 2107;
    }
    const uint32_t dos_date = ((year - 1980) << 9) |
                              (static_cast<uint32_t>(local.tm_mon + 1) << 5) |
                              static_cast<uint32_t>(local.tm_mday);
    const uint32_t dos_time = (static_cast<uint32_t>(local.tm_hour) << 11) |
                              (static_cast<uint32_t>(local.tm_min) << 5) |
                              (static_cast<uint32_t>(local.tm_sec) / 2);
    return (dos_date << 16) | dos_time;
}

uint32_t Crc32Update(uint32_t crc, const void* data, size_t size) {
    const Bytef* current = static_cast<const Bytef*>(data);
    while (size > 0) {
        const size_t step = size < (1u << 20) ? size : (1u << 20);
        crc = static_cast<uint32_t>(
            crc32(static_cast<uLong>(crc), current, static_cast<uInt>(step)));
        current += step;
        size -= step;
    }
    return crc;
}

// ---------------------------------------------------------------------------
// minizip 的文件 / 内存 I/O 回调。
// ---------------------------------------------------------------------------

voidpf ZCALLBACK ZipFileOpen(voidpf /*opaque*/,
                             const void* filename,
                             int mode) {
    const PathChar* path = static_cast<const PathChar*>(filename);
    if (path == nullptr) {
        return nullptr;
    }

    FileOpenMode open_mode = FileOpenMode::kRead;
    const bool readable = (mode & ZLIB_FILEFUNC_MODE_READ) != 0;
    const bool writable = (mode & ZLIB_FILEFUNC_MODE_WRITE) != 0;
    const bool create = (mode & ZLIB_FILEFUNC_MODE_CREATE) != 0;
    const bool existing = (mode & ZLIB_FILEFUNC_MODE_EXISTING) != 0;

    // minizip-ng's compat ioapi passes only CREATE for a new archive and only
    // EXISTING for an append/update, while the original minizip also sets
    // READ/WRITE bits. Handle both forms.
    if (create) {
        open_mode = FileOpenMode::kReadWriteCreate;
    } else if (existing) {
        open_mode = FileOpenMode::kReadWrite;
    } else if (readable && writable) {
        open_mode = FileOpenMode::kReadWrite;
    } else if (readable) {
        open_mode = FileOpenMode::kRead;
    } else if (writable) {
        open_mode = FileOpenMode::kWrite;
    } else {
        return nullptr;
    }

    FileHandle* handle = new (std::nothrow) FileHandle();
    if (handle == nullptr) {
        return nullptr;
    }
    try {
        if (!handle->Open(PathString(path), open_mode)) {
            delete handle;
            return nullptr;
        }
    } catch (...) {
        delete handle;
        return nullptr;
    }
    return handle;
}

uLong ZCALLBACK ZipFileRead(voidpf /*opaque*/, voidpf stream, void* buf,
                            uLong size) {
    FileHandle* handle = static_cast<FileHandle*>(stream);
    if (handle == nullptr || (buf == nullptr && size != 0)) {
        return 0;
    }
    try {
        size_t read = 0;
        handle->Read(buf, static_cast<size_t>(size), &read);
        return static_cast<uLong>(read);
    } catch (...) {
        return 0;
    }
}

uLong ZCALLBACK ZipFileWrite(voidpf /*opaque*/, voidpf stream, const void* buf,
                             uLong size) {
    FileHandle* handle = static_cast<FileHandle*>(stream);
    if (handle == nullptr || (buf == nullptr && size != 0)) {
        return 0;
    }
    try {
        size_t written = 0;
        handle->Write(buf, static_cast<size_t>(size), &written);
        return static_cast<uLong>(written);
    } catch (...) {
        return 0;
    }
}

ZPOS64_T ZCALLBACK ZipFileTell(voidpf /*opaque*/, voidpf stream) {
    FileHandle* handle = static_cast<FileHandle*>(stream);
    if (handle == nullptr) {
        return 0;
    }
    try {
        int64_t position = 0;
        if (!handle->Tell(&position)) {
            return 0;
        }
        return static_cast<ZPOS64_T>(position);
    } catch (...) {
        return 0;
    }
}

long ZCALLBACK ZipFileSeek(voidpf /*opaque*/,
                           voidpf stream,
                           ZPOS64_T offset,
                           int origin) {
    FileHandle* handle = static_cast<FileHandle*>(stream);
    if (handle == nullptr) {
        return -1;
    }
    if (offset > static_cast<ZPOS64_T>((std::numeric_limits<int64_t>::max)())) {
        return -1;
    }

    FileSeekOrigin seek_origin = FileSeekOrigin::kBegin;
    switch (origin) {
    case ZLIB_FILEFUNC_SEEK_SET:
        seek_origin = FileSeekOrigin::kBegin;
        break;
    case ZLIB_FILEFUNC_SEEK_CUR:
        seek_origin = FileSeekOrigin::kCurrent;
        break;
    case ZLIB_FILEFUNC_SEEK_END:
        seek_origin = FileSeekOrigin::kEnd;
        break;
    default:
        return -1;
    }
    try {
        return handle->Seek(static_cast<int64_t>(offset), seek_origin) ? 0 : -1;
    } catch (...) {
        return -1;
    }
}

int ZCALLBACK ZipFileClose(voidpf /*opaque*/, voidpf stream) {
    FileHandle* handle = static_cast<FileHandle*>(stream);
    if (handle == nullptr) {
        return -1;
    }
    bool closed = false;
    try {
        closed = handle->Close();
    } catch (...) {
        closed = false;
    }
    delete handle;
    return closed ? 0 : -1;
}

int ZCALLBACK ZipFileError(voidpf /*opaque*/, voidpf stream) {
    FileHandle* handle = static_cast<FileHandle*>(stream);
    if (handle == nullptr) {
        return -1;
    }
    try {
        return handle->HasError() ? 1 : 0;
    } catch (...) {
        return 1;
    }
}

void FillFileFuncs(zlib_filefunc64_def* funcs) {
    std::memset(funcs, 0, sizeof(*funcs));
    funcs->zopen64_file = ZipFileOpen;
    funcs->zread_file = ZipFileRead;
    funcs->zwrite_file = ZipFileWrite;
    funcs->ztell64_file = ZipFileTell;
    funcs->zseek64_file = ZipFileSeek;
    funcs->zclose_file = ZipFileClose;
    funcs->zerror_file = ZipFileError;
    funcs->opaque = nullptr;
}

// 内存流。写入时 buffer 指向调用方的 std::string；读取时使用只读指针。
struct MemoryStream {
    std::string* buffer = nullptr;
    const char* read_data = nullptr;
    size_t read_size = 0;
    size_t position = 0;
    bool writable = false;
    bool failed = false;
};

voidpf ZCALLBACK ZipMemoryOpen(voidpf opaque,
                               const void* /*filename*/,
                               int mode) {
    MemoryStream* stream = static_cast<MemoryStream*>(opaque);
    if (stream == nullptr) {
        return nullptr;
    }
    stream->position = 0;
    stream->failed = false;
    if ((mode & ZLIB_FILEFUNC_MODE_CREATE) != 0) {
        if (stream->buffer == nullptr) {
            stream->failed = true;
            return nullptr;
        }
        stream->buffer->clear();
        stream->writable = true;
    }
    if ((mode & ZLIB_FILEFUNC_MODE_WRITE) != 0) {
        stream->writable = true;
    }
    return stream;
}

uLong ZCALLBACK ZipMemoryRead(voidpf opaque,
                              voidpf /*stream*/,
                              void* buf,
                              uLong size) {
    MemoryStream* stream = static_cast<MemoryStream*>(opaque);
    if (stream == nullptr || (buf == nullptr && size != 0)) {
        return 0;
    }
    const char* data = stream->buffer != nullptr
                           ? stream->buffer->data()
                           : stream->read_data;
    const size_t available = stream->buffer != nullptr
                                 ? stream->buffer->size()
                                 : stream->read_size;
    if (data == nullptr || stream->position >= available) {
        return 0;
    }
    const size_t remaining = available - stream->position;
    const size_t count = size < remaining ? static_cast<size_t>(size) : remaining;
    if (count > 0) {
        std::memcpy(buf, data + stream->position, count);
        stream->position += count;
    }
    return static_cast<uLong>(count);
}

uLong ZCALLBACK ZipMemoryWrite(voidpf opaque,
                               voidpf /*stream*/,
                               const void* buf,
                               uLong size) {
    MemoryStream* stream = static_cast<MemoryStream*>(opaque);
    if (stream == nullptr || !stream->writable || stream->buffer == nullptr ||
        (buf == nullptr && size != 0)) {
        if (stream != nullptr) {
            stream->failed = true;
        }
        return 0;
    }
    const size_t count = static_cast<size_t>(size);
    if (count > (std::numeric_limits<size_t>::max)() - stream->position) {
        stream->failed = true;
        return 0;
    }
    try {
        const size_t end = stream->position + count;
        if (end > stream->buffer->size()) {
            stream->buffer->resize(end, '\0');
        }
        if (count > 0) {
            std::memcpy(&(*stream->buffer)[stream->position], buf, count);
        }
    } catch (const std::bad_alloc&) {
        stream->failed = true;
        return 0;
    } catch (const std::length_error&) {
        stream->failed = true;
        return 0;
    }
    stream->position += count;
    return size;
}

ZPOS64_T ZCALLBACK ZipMemoryTell(voidpf opaque, voidpf /*stream*/) {
    const MemoryStream* stream = static_cast<const MemoryStream*>(opaque);
    return stream == nullptr ? 0 : static_cast<ZPOS64_T>(stream->position);
}

long ZCALLBACK ZipMemorySeek(voidpf opaque,
                             voidpf /*stream*/,
                             ZPOS64_T offset,
                             int origin) {
    MemoryStream* stream = static_cast<MemoryStream*>(opaque);
    if (stream == nullptr) {
        return -1;
    }
    const size_t available = stream->buffer != nullptr
                                 ? stream->buffer->size()
                                 : stream->read_size;
    uint64_t base = 0;
    if (origin == ZLIB_FILEFUNC_SEEK_SET) {
        base = 0;
    } else if (origin == ZLIB_FILEFUNC_SEEK_CUR) {
        base = stream->position;
    } else if (origin == ZLIB_FILEFUNC_SEEK_END) {
        base = available;
    } else {
        return -1;
    }
    if (offset > (std::numeric_limits<uint64_t>::max)() - base) {
        return -1;
    }
    const uint64_t target = base + offset;
    if (target > static_cast<uint64_t>((std::numeric_limits<size_t>::max)())) {
        return -1;
    }
    if (!stream->writable && target > static_cast<uint64_t>(available)) {
        return -1;
    }
    stream->position = static_cast<size_t>(target);
    return 0;
}

int ZCALLBACK ZipMemoryClose(voidpf /*opaque*/, voidpf /*stream*/) {
    return 0;
}

int ZCALLBACK ZipMemoryError(voidpf opaque, voidpf /*stream*/) {
    const MemoryStream* stream = static_cast<const MemoryStream*>(opaque);
    return stream == nullptr ? -1 : (stream->failed ? 1 : 0);
}

void FillMemoryFuncs(zlib_filefunc64_def* funcs, MemoryStream* stream) {
    std::memset(funcs, 0, sizeof(*funcs));
    funcs->zopen64_file = ZipMemoryOpen;
    funcs->zread_file = ZipMemoryRead;
    funcs->zwrite_file = ZipMemoryWrite;
    funcs->ztell64_file = ZipMemoryTell;
    funcs->zseek64_file = ZipMemorySeek;
    funcs->zclose_file = ZipMemoryClose;
    funcs->zerror_file = ZipMemoryError;
    funcs->opaque = stream;
}

// ---------------------------------------------------------------------------
// 归档条目读取。
// ---------------------------------------------------------------------------

struct ReaderEntry {
    ZipEntryInfo info;
};

bool ReadCurrentEntryInfo(unzFile file,
                          ReaderEntry* entry,
                          std::string* error) {
    unz_file_info64 raw = {};
    if (unzGetCurrentFileInfo64(file, &raw, nullptr, 0, nullptr, 0, nullptr, 0) !=
        UNZ_OK) {
        SetErrorText(error, "cannot read zip entry header");
        return false;
    }

    std::vector<char> name(static_cast<size_t>(raw.size_filename) + 1, '\0');
    std::vector<char> comment(static_cast<size_t>(raw.size_file_comment) + 1,
                              '\0');
    // 不要把 extra field 缓冲区传给 minizip：该版本在同时请求 extra 缓冲时
    // 会把 lSeek 变成负数并按无符号偏移 seek，导致 UNZ_ERRNO。这里只取名称 /
    // 注释；WinZip AES 通过压缩方法 99 识别，不依赖 extra 内容。
    if (unzGetCurrentFileInfo64(
            file, &raw, name.data(), static_cast<uLong>(name.size()), nullptr, 0,
            comment.data(), static_cast<uLong>(comment.size())) != UNZ_OK) {
        SetErrorText(error, "cannot read zip entry name or comment");
        return false;
    }

    ZipEntryInfo& info = entry->info;
    info.name.assign(name.data(), static_cast<size_t>(raw.size_filename));
    info.comment.assign(comment.data(),
                        static_cast<size_t>(raw.size_file_comment));
    info.uncompressed_size = static_cast<uint64_t>(raw.uncompressed_size);
    info.compressed_size = static_cast<uint64_t>(raw.compressed_size);
    info.crc32 = static_cast<uint32_t>(raw.crc);
    info.compression_method = static_cast<int>(raw.compression_method);
    info.is_directory = IsDirectoryName(info.name);
    info.is_encrypted = (raw.flag & 1u) != 0;
    info.name_is_utf8 = (raw.flag & (1u << 11)) != 0;
    info.dos_date = static_cast<uint32_t>(raw.dosDate);
    info.is_aes = raw.aes_version != 0 || info.compression_method == 99;
    info.aes_version = static_cast<uint16_t>(raw.aes_version);
    info.aes_strength = static_cast<uint8_t>(raw.aes_strength);
    if (info.is_aes) {
        info.is_encrypted = true;
    }
    return true;
}

bool EnumerateEntries(unzFile file,
                      std::vector<ReaderEntry>* entries,
                      std::vector<unz64_file_pos>* positions,
                      std::string* error) {
    unz_global_info64 global = {};
    if (unzGetGlobalInfo64(file, &global) != UNZ_OK) {
        SetErrorText(error, "cannot read zip global info");
        return false;
    }

    std::vector<ReaderEntry> result;
    std::vector<unz64_file_pos> result_positions;
    result.reserve(static_cast<size_t>(global.number_entry));
    if (positions != nullptr) {
        result_positions.reserve(static_cast<size_t>(global.number_entry));
    }

    // minizip 的 unzGoToFirstFile 在空归档上会误读中央目录并返回
    // UNZ_BADZIPFILE；空归档必须在这里直接返回。
    if (global.number_entry == 0) {
        entries->swap(result);
        if (positions != nullptr) {
            positions->swap(result_positions);
        }
        return true;
    }

    int status = unzGoToFirstFile(file);
    while (status == UNZ_OK) {
        ReaderEntry entry;
        if (!ReadCurrentEntryInfo(file, &entry, error)) {
            return false;
        }
        result.push_back(std::move(entry));
        if (positions != nullptr) {
            unz64_file_pos position = {};
            if (unzGetFilePos64(file, &position) != UNZ_OK) {
                SetErrorText(error, "cannot record zip entry position");
                return false;
            }
            result_positions.push_back(position);
        }
        status = unzGoToNextFile(file);
    }
    if (status != UNZ_END_OF_LIST_OF_FILE) {
        SetErrorText(error, CodeError("unzGoToNextFile", status));
        return false;
    }
    entries->swap(result);
    if (positions != nullptr) {
        positions->swap(result_positions);
    }
    return true;
}

bool EnumerateEntries(unzFile file,
                      std::vector<ReaderEntry>* entries,
                      std::string* error) {
    return EnumerateEntries(file, entries, nullptr, error);
}

bool GetGlobalComment(unzFile file, std::string* comment, std::string* error) {
    unz_global_info64 global = {};
    if (unzGetGlobalInfo64(file, &global) != UNZ_OK) {
        SetErrorText(error, "cannot read zip global info");
        return false;
    }
    std::vector<char> buffer(static_cast<size_t>(global.size_comment) + 1, '\0');
    const int status = unzGetGlobalComment(file, buffer.data(),
                                           static_cast<uLong>(buffer.size()));
    if (status < 0) {
        SetErrorText(error, CodeError("unzGetGlobalComment", status));
        return false;
    }
    // minizip-ng's compat layer returns a status code, not a byte count.
    std::string result(buffer.data(), static_cast<size_t>(global.size_comment));
    comment->swap(result);
    return true;
}

// 按名称精确定位条目。不能使用 unzLocateFile：它把名称长度限制在 256 字节，
// 而 ZIP 名称最长可为 65535 字节。
bool LocateEntry(unzFile file,
                 const std::string& name,
                 ReaderEntry* entry,
                 unz64_file_pos* position,
                 std::string* error) {
    if (name.empty()) {
        SetErrorText(error, "zip entry name is empty");
        return false;
    }
    if (name.find('\0') != std::string::npos) {
        SetErrorText(error, "zip entry name contains NUL");
        return false;
    }

    unz_global_info64 global = {};
    if (unzGetGlobalInfo64(file, &global) != UNZ_OK) {
        SetErrorText(error, "cannot read zip global info");
        return false;
    }
    if (global.number_entry == 0) {
        SetErrorText(error, "zip entry not found: " + name);
        return false;
    }

    int status = unzGoToFirstFile(file);
    while (status == UNZ_OK) {
        unz_file_info64 raw = {};
        if (unzGetCurrentFileInfo64(file, &raw, nullptr, 0, nullptr, 0, nullptr,
                                    0) != UNZ_OK) {
            SetErrorText(error, "cannot read zip entry header");
            return false;
        }
        if (static_cast<size_t>(raw.size_filename) == name.size()) {
            std::vector<char> buffer(name.size() + 1, '\0');
            if (unzGetCurrentFileInfo64(
                    file, &raw, buffer.data(),
                    static_cast<uLong>(buffer.size()), nullptr, 0, nullptr,
                    0) != UNZ_OK) {
                SetErrorText(error, "cannot read zip entry name");
                return false;
            }
            if (std::memcmp(buffer.data(), name.data(), name.size()) == 0) {
                if (!ReadCurrentEntryInfo(file, entry, error)) {
                    return false;
                }
                if (position != nullptr &&
                    unzGetFilePos64(file, position) != UNZ_OK) {
                    SetErrorText(error, "cannot record zip entry position");
                    return false;
                }
                return true;
            }
        }
        status = unzGoToNextFile(file);
    }
    if (status != UNZ_END_OF_LIST_OF_FILE) {
        SetErrorText(error, CodeError("unzGoToNextFile", status));
        return false;
    }
    SetErrorText(error, "zip entry not found: " + name);
    return false;
}

// ---------------------------------------------------------------------------
// 条目数据读取。
// ---------------------------------------------------------------------------

bool OpenEntryData(unzFile file,
                   const ZipEntryInfo& info,
                   const std::string& password,
                   int* method,
                   int* level,
                   std::string* error) {
    if (info.is_directory) {
        SetErrorText(error, "zip entry is a directory: " + info.name);
        return false;
    }
    if (info.compression_method != 0 &&
        info.compression_method != Z_DEFLATED) {
        SetErrorText(error, "unsupported zip compression method " +
                                std::to_string(info.compression_method) +
                                ": " + info.name);
        return false;
    }
    if (info.is_encrypted) {
        if (password.empty()) {
            SetErrorText(error, "zip entry is encrypted but no password was set: " +
                                    info.name);
            return false;
        }
        if (password.find('\0') != std::string::npos) {
            SetErrorText(error, "zip password contains NUL");
            return false;
        }
        if (info.is_aes && password.size() > 128) {
            SetErrorText(error,
                         "WinZip AES password is longer than 128 bytes");
            return false;
        }
    }

    int actual_method = 0;
    int actual_level = 0;
    const int status = unzOpenCurrentFile3(
        file, &actual_method, &actual_level, 0,
        info.is_encrypted ? password.c_str() : nullptr);
    if (status != UNZ_OK) {
        SetErrorText(error,
                     status == UNZ_BADPASSWORD
                         ? "wrong zip password: " + info.name
                         : CodeError("unzOpenCurrentFile3", status) + ": " +
                               info.name);
        return false;
    }
    if (method != nullptr) {
        *method = actual_method;
    }
    if (level != nullptr) {
        *level = actual_level;
    }
    return true;
}

// 读取当前已打开的条目，写满 expected_size 后关闭；关闭时 minizip 会校验 CRC。
template <typename WriteFn>
bool StreamOpenEntryData(unzFile file,
                         uint64_t expected_size,
                         bool encrypted,
                         WriteFn write,
                         std::string* write_error,
                         uint32_t* crc_out,
                         std::string* error) {
    uint64_t remaining = expected_size;
    uint32_t crc = 0;
    char buffer[kStreamChunk];
    bool ok = true;

    while (remaining > 0) {
        const unsigned int want = remaining < kStreamChunk
                                      ? static_cast<unsigned int>(remaining)
                                      : static_cast<unsigned int>(kStreamChunk);
        const int read = unzReadCurrentFile(file, buffer, want);
        if (read < 0) {
            SetErrorText(error, CodeError("unzReadCurrentFile", read));
            ok = false;
            break;
        }
        if (read == 0) {
            SetErrorText(error, "unexpected end of zip entry data");
            ok = false;
            break;
        }
        if (crc_out != nullptr) {
            crc = Crc32Update(crc, buffer, static_cast<size_t>(read));
        }
        if (!write(buffer, static_cast<size_t>(read))) {
            if (write_error != nullptr && !write_error->empty()) {
                SetErrorText(error, *write_error);
            } else {
                SetErrorText(error, "failed to write zip entry data");
            }
            ok = false;
            break;
        }
        remaining -= static_cast<uint64_t>(read);
    }

    const int close_status = unzCloseCurrentFile(file);
    if (!ok) {
        return false;
    }
    if (close_status == UNZ_CRCERROR || close_status == UNZ_BADPASSWORD) {
        SetErrorText(error, encrypted
                               ? "wrong password or corrupt data (CRC/authentication mismatch)"
                               : "corrupt data (CRC mismatch)");
        return false;
    }
    if (close_status != UNZ_OK) {
        SetErrorText(error, CodeError("unzCloseCurrentFile", close_status));
        return false;
    }
    if (crc_out != nullptr) {
        *crc_out = crc;
    }
    return true;
}

template <typename WriteFn>
bool ReadEntryData(unzFile file,
                   const ZipEntryInfo& info,
                   const std::string& password,
                   WriteFn write,
                   std::string* write_error,
                   std::string* error) {
    int method = 0;
    int level = 0;
    if (!OpenEntryData(file, info, password, &method, &level, error)) {
        return false;
    }
    return StreamOpenEntryData(file, info.uncompressed_size, info.is_encrypted,
                               write, write_error, nullptr, error);
}

bool ReadEntryToMemory(unzFile file,
                       const ZipEntryInfo& info,
                       const std::string& password,
                       std::string* data,
                       std::string* error) {
    if (info.uncompressed_size >
        static_cast<uint64_t>(data->max_size())) {
        SetErrorText(error, "zip entry is too large for memory: " + info.name);
        return false;
    }

    std::string output;
    try {
        output.resize(static_cast<size_t>(info.uncompressed_size));
    } catch (const std::bad_alloc&) {
        SetErrorText(error, "out of memory while extracting: " + info.name);
        return false;
    } catch (const std::length_error&) {
        SetErrorText(error, "zip entry is too large for memory: " + info.name);
        return false;
    }

    size_t written = 0;
    std::string write_error;
    const bool ok = ReadEntryData(
        file, info, password,
        [&](const char* buffer, size_t size) {
            if (size > output.size() - written) {
                write_error = "zip entry data exceeds declared size";
                return false;
            }
            if (size > 0) {
                std::memcpy(&output[written], buffer, size);
            }
            written += size;
            return true;
        },
        &write_error, error);
    if (!ok) {
        return false;
    }
    if (written != output.size()) {
        SetErrorText(error, "zip entry size mismatch: " + info.name);
        return false;
    }
    data->swap(output);
    return true;
}

bool WriteEntryToPath(unzFile file,
                      const ZipEntryInfo& info,
                      const std::string& password,
                      const PathString& output_path,
                      bool overwrite,
                      std::string* error) {
    if (output_path.empty()) {
        SetErrorText(error, "output path is empty");
        return false;
    }
    if (FilePathIsExist(output_path, false)) {
        if (FilePathIsExist(output_path, true)) {
            SetErrorText(error, "output path is a directory: " +
                                    PathToUtf8(output_path));
            return false;
        }
        if (!overwrite) {
            SetErrorText(error, "output file already exists: " +
                                    PathToUtf8(output_path));
            return false;
        }
    }

    PathString parent;
    if (FilePathApartDirectory(output_path, parent) && !parent.empty()) {
        if (!EnsureDirectory(parent, error)) {
            return false;
        }
    }

    const PathString temp_path = MakeTempPath(output_path);
    if (temp_path.empty()) {
        SetErrorText(error, "cannot create temporary file next to: " +
                                PathToUtf8(output_path));
        return false;
    }

    FileHandle output;
    if (!output.Open(temp_path, FileOpenMode::kWrite)) {
        SetErrorText(error, "cannot create output file: " +
                                PathToUtf8(temp_path) + " (" +
                                output.LastError() + ")");
        return false;
    }

    std::string write_error;
    const bool read_ok = ReadEntryData(
        file, info, password,
        [&](const char* buffer, size_t size) {
            if (size == 0) {
                return true;
            }
            if (!output.WriteAll(buffer, size)) {
                write_error = "failed to write output file: " +
                              output.LastError();
                return false;
            }
            return true;
        },
        &write_error, error);
    if (!read_ok) {
        output.Close();
        DeleteFile(temp_path);
        return false;
    }
    if (!output.Flush()) {
        const std::string flush_error = output.LastError();
        output.Close();
        SetErrorText(error, "cannot flush output file: " +
                                PathToUtf8(temp_path) + " (" + flush_error +
                                ")");
        DeleteFile(temp_path);
        return false;
    }
    if (!output.Close()) {
        SetErrorText(error, "cannot close output file: " +
                                PathToUtf8(temp_path) + " (" +
                                output.LastError() + ")");
        DeleteFile(temp_path);
        return false;
    }
    if (!ReplaceFile(temp_path, output_path, error)) {
        DeleteFile(temp_path);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// 解压目录计划：先校验全部条目，避免恶意名称造成部分写入。
// ---------------------------------------------------------------------------

bool HasFilePrefix(const std::string& key,
                   const std::set<std::string>& files) {
    size_t pos = key.find('/');
    while (pos != std::string::npos) {
        if (files.find(key.substr(0, pos)) != files.end()) {
            return true;
        }
        pos = key.find('/', pos + 1);
    }
    return false;
}

bool BuildExtractionTargets(const std::vector<ReaderEntry>& entries,
                            const PathString& directory,
                            std::vector<PathString>* targets,
                            std::string* error) {
    if (directory.empty()) {
        SetErrorText(error, "output directory is empty");
        return false;
    }

    std::vector<PathString> result;
    result.reserve(entries.size());
    std::set<std::string> files;
    std::set<std::string> dirs;
    std::set<std::string> all_paths;

    for (const ReaderEntry& entry : entries) {
        std::string normalized;
        if (!NormalizeEntryName(entry.info.name, true, &normalized, error)) {
            return false;
        }
        const bool is_directory =
            !normalized.empty() && normalized.back() == '/';
        std::string key = normalized;
        if (is_directory) {
            key.pop_back();
        }
        if (key.empty()) {
            SetErrorText(error, "zip entry name is empty: " + entry.info.name);
            return false;
        }

        const std::string folded = FoldAsciiCase(key);
        if (HasFilePrefix(folded, files)) {
            SetErrorText(error,
                         "zip entry conflicts with a file component: " +
                             entry.info.name);
            return false;
        }
        if (is_directory) {
            if (files.find(folded) != files.end()) {
                SetErrorText(error,
                             "zip file and directory entries collide: " +
                                 entry.info.name);
                return false;
            }
            dirs.insert(folded);
            all_paths.insert(folded);
        } else {
            if (files.find(folded) != files.end() ||
                dirs.find(folded) != dirs.end()) {
                SetErrorText(error,
                             "duplicate zip entry path: " + entry.info.name);
                return false;
            }
            const std::string prefix = folded + "/";
            const auto next = all_paths.lower_bound(prefix);
            if (next != all_paths.end() &&
                next->compare(0, prefix.size(), prefix) == 0) {
                SetErrorText(error,
                             "zip file entry conflicts with a nested path: " +
                                 entry.info.name);
                return false;
            }
            files.insert(folded);
            all_paths.insert(folded);
        }

        PathString target;
        if (!JoinDirectoryPath(directory, normalized, entry.info.name_is_utf8,
                               &target, error)) {
            return false;
        }
        result.push_back(std::move(target));
    }

    targets->swap(result);
    return true;
}

// ---------------------------------------------------------------------------
// ZIP 写入器（内部实现）。
// ---------------------------------------------------------------------------

struct SourceEntry {
    bool from_memory = false;
    PathString file_path;
    uint64_t file_size = 0;
    const std::string* memory = nullptr;
    std::string name;
    uint32_t dos_date = 0;
    std::string comment;
};

bool ValidateOptions(const ZipOptions& options, std::string* error) {
    if (options.compression != ZipCompression::kStore &&
        options.compression != ZipCompression::kDeflate) {
        SetErrorText(error, "invalid zip compression mode");
        return false;
    }
    if (options.level < -1 || options.level > 9) {
        SetErrorText(error, "zip compression level must be -1 or 0..9");
        return false;
    }
    if (options.password.find('\0') != std::string::npos) {
        SetErrorText(error, "zip password contains NUL");
        return false;
    }
    if (options.encryption != ZipEncryption::kZipCrypto &&
        options.encryption != ZipEncryption::kWinZipAes) {
        SetErrorText(error, "invalid zip encryption mode");
        return false;
    }
    if (options.aes_strength != ZipAesStrength::kAes128 &&
        options.aes_strength != ZipAesStrength::kAes192 &&
        options.aes_strength != ZipAesStrength::kAes256) {
        SetErrorText(error, "invalid WinZip AES strength");
        return false;
    }
    if (options.encryption == ZipEncryption::kWinZipAes &&
        options.password.empty()) {
        SetErrorText(error, "WinZip AES requires a password");
        return false;
    }
    if (options.encryption == ZipEncryption::kWinZipAes &&
        options.password.size() > 128) {
        SetErrorText(error, "WinZip AES password is longer than 128 bytes");
        return false;
    }
    if (options.comment.size() > 0xFFFF) {
        SetErrorText(error, "zip comment is too long");
        return false;
    }
    if (options.comment.find('\0') != std::string::npos) {
        SetErrorText(error, "zip comment contains NUL");
        return false;
    }
    return true;
}

class ZipWriterImpl {
public:
    ZipWriterImpl() = default;
    ~ZipWriterImpl() { Abort(); }

    ZipWriterImpl(const ZipWriterImpl&) = delete;
    ZipWriterImpl& operator=(const ZipWriterImpl&) = delete;

    bool OpenFile(const PathString& path,
                  const ZipOptions& options,
                  std::string* error) {
        if (zip_ != nullptr) {
            SetErrorText(error, "zip writer is already open");
            return false;
        }
        if (!ValidateOptions(options, error)) {
            return false;
        }
        options_ = options;
        memory_mode_ = false;

        zlib_filefunc64_def funcs;
        FillFileFuncs(&funcs);
        zip_ = zipOpen2_64(path.c_str(), APPEND_STATUS_CREATE, nullptr, &funcs);
        if (zip_ == nullptr) {
            SetErrorText(error, "cannot create zip file: " + PathToUtf8(path));
            return false;
        }
        return true;
    }

    bool OpenMemory(const ZipOptions& options, std::string* error) {
        if (zip_ != nullptr) {
            SetErrorText(error, "zip writer is already open");
            return false;
        }
        if (!ValidateOptions(options, error)) {
            return false;
        }
        options_ = options;
        memory_mode_ = true;
        memory_buffer_.clear();
        memory_stream_ = MemoryStream();
        memory_stream_.buffer = &memory_buffer_;
        memory_stream_.writable = true;

        zlib_filefunc64_def funcs;
        FillMemoryFuncs(&funcs, &memory_stream_);
        zip_ = zipOpen2_64("", APPEND_STATUS_CREATE, nullptr, &funcs);
        if (zip_ == nullptr) {
            SetErrorText(error, "cannot create in-memory zip");
            return false;
        }
        return true;
    }

    bool BeginEntry(const std::string& name,
                    uint64_t uncompressed_size,
                    uint32_t crc,
                    int method,
                    int level,
                    uint32_t dos_date,
                    bool is_directory,
                    bool encrypt,
                    bool aes,
                    uint8_t aes_strength,
                    const std::string& comment,
                    std::string* error) {
        if (zip_ == nullptr) {
            SetErrorText(error, "zip writer is not open");
            return false;
        }
        if (entry_open_) {
            SetErrorText(error, "a zip entry is already open");
            return false;
        }
        if (name.empty()) {
            SetErrorText(error, "zip entry name is empty");
            return false;
        }
        if (name.size() > 0xFFFF) {
            SetErrorText(error, "zip entry name is too long");
            return false;
        }
        if (name.find('\0') != std::string::npos) {
            SetErrorText(error, "zip entry name contains NUL");
            return false;
        }
        if (comment.size() > 0xFFFF ||
            comment.find('\0') != std::string::npos) {
            SetErrorText(error, "zip entry comment is invalid");
            return false;
        }
        if (method != 0 && method != Z_DEFLATED) {
            SetErrorText(error, "invalid zip compression method");
            return false;
        }
        if (method == Z_DEFLATED && (level < -1 || level > 9)) {
            SetErrorText(error, "zip compression level must be -1 or 0..9");
            return false;
        }

        std::string entry_name = name;
        if (is_directory && !IsDirectoryName(entry_name)) {
            entry_name.push_back('/');
        }

        const bool use_password = encrypt && !options_.password.empty();
        if (aes) {
            if (!use_password) {
                SetErrorText(error, "WinZip AES requires a password");
                return false;
            }
            if (aes_strength < 1 || aes_strength > 3) {
                SetErrorText(error, "invalid WinZip AES strength");
                return false;
            }
            if (options_.password.size() > 128) {
                SetErrorText(error,
                             "WinZip AES password is longer than 128 bytes");
                return false;
            }
        }

        zip_fileinfo info = {};
        info.dosDate = dos_date;
        info.external_fa = is_directory ? 0x10u : 0u;

        // Select the encryption stream used by minizip-ng for this entry.
        // 0 keeps PKWARE traditional encryption; 1/2/3 selects AES strength.
        zipSetAesMode(zip_, aes ? static_cast<int>(aes_strength) : 0);

        const int zip64 =
            uncompressed_size >= kZip64Threshold ? 1 : 0;
        const uLong version_madeby = aes ? 0x0033u : kVersionMadeBy;
        const uLong flag_base = IsValidUtf8(entry_name) ? (1u << 11) : 0;
        const int written = zipOpenNewFileInZip4_64(
            zip_, entry_name.c_str(), &info, nullptr, 0, nullptr, 0,
            comment.empty() ? nullptr : comment.c_str(), method,
            method == Z_DEFLATED ? level : 0, 0, -MAX_WBITS, DEF_MEM_LEVEL,
            Z_DEFAULT_STRATEGY,
            use_password ? options_.password.c_str() : nullptr,
            use_password ? static_cast<uLong>(crc) : 0, version_madeby,
            flag_base, zip64);
        if (written != ZIP_OK) {
            SetErrorText(error, CodeError("zipOpenNewFileInZip4_64", written) +
                                    ": " + entry_name);
            return false;
        }
        entry_open_ = true;
        return true;
    }

    bool Write(const void* data, size_t size, std::string* error) {
        if (zip_ == nullptr || !entry_open_) {
            SetErrorText(error, "no zip entry is open");
            return false;
        }
        const char* current = static_cast<const char*>(data);
        size_t remaining = size;
        while (remaining > 0) {
            const unsigned int chunk = remaining < (1u << 20)
                                           ? static_cast<unsigned int>(remaining)
                                           : static_cast<unsigned int>(1u << 20);
            const int written = zipWriteInFileInZip(zip_, current, chunk);
            if (written != ZIP_OK) {
                SetErrorText(error, CodeError("zipWriteInFileInZip", written));
                return false;
            }
            current += chunk;
            remaining -= chunk;
        }
        return true;
    }

    bool EndEntry(std::string* error) {
        if (zip_ == nullptr || !entry_open_) {
            SetErrorText(error, "no zip entry is open");
            return false;
        }
        const int status = zipCloseFileInZip(zip_);
        entry_open_ = false;
        if (status != ZIP_OK) {
            SetErrorText(error, CodeError("zipCloseFileInZip", status));
            return false;
        }
        return true;
    }

    bool Finish(std::string* error) {
        if (zip_ == nullptr) {
            SetErrorText(error, "zip writer is not open");
            return false;
        }
        if (entry_open_) {
            if (!EndEntry(error)) {
                return false;
            }
        }
        const int status = zipClose(
            zip_, options_.comment.empty() ? nullptr : options_.comment.c_str());
        zip_ = nullptr;
        if (status != ZIP_OK) {
            SetErrorText(error, CodeError("zipClose", status));
            return false;
        }
        return true;
    }

    void Abort() {
        if (zip_ != nullptr) {
            zipClose(zip_, nullptr);
            zip_ = nullptr;
        }
        entry_open_ = false;
        if (memory_mode_) {
            memory_buffer_.clear();
            memory_stream_ = MemoryStream();
        }
    }

    std::string& memory_data() { return memory_buffer_; }

private:
    bool ComputeCrc(const SourceEntry& entry,
                    uint32_t* crc,
                    std::string* error) {
        if (entry.from_memory) {
            *crc = Crc32Update(0, entry.memory->data(), entry.memory->size());
            return true;
        }
        FileHandle file;
        if (!file.Open(entry.file_path, FileOpenMode::kRead)) {
            SetErrorText(error, "cannot open source file: " +
                                    PathToUtf8(entry.file_path) + " (" +
                                    file.LastError() + ")");
            return false;
        }
        uint32_t result = 0;
        uint64_t remaining = entry.file_size;
        char buffer[kStreamChunk];
        bool ok = true;
        while (remaining > 0) {
            const size_t want = remaining < sizeof(buffer)
                                    ? static_cast<size_t>(remaining)
                                    : sizeof(buffer);
            size_t read = 0;
            if (!file.Read(buffer, want, &read)) {
                SetErrorText(error, "cannot read source file: " +
                                        PathToUtf8(entry.file_path) + " (" +
                                        file.LastError() + ")");
                ok = false;
                break;
            }
            if (read == 0) {
                SetErrorText(error, "source file changed while reading: " +
                                        PathToUtf8(entry.file_path));
                ok = false;
                break;
            }
            result = Crc32Update(result, buffer, read);
            remaining -= static_cast<uint64_t>(read);
        }
        if (ok) {
            char extra = 0;
            size_t extra_read = 0;
            if (!file.Read(&extra, 1, &extra_read)) {
                SetErrorText(error, "cannot read source file: " +
                                        PathToUtf8(entry.file_path) + " (" +
                                        file.LastError() + ")");
                ok = false;
            } else if (extra_read != 0) {
                SetErrorText(error, "source file changed while reading: " +
                                        PathToUtf8(entry.file_path));
                ok = false;
            }
        }
        if (!file.Close() && ok) {
            SetErrorText(error, "cannot close source file: " +
                                    PathToUtf8(entry.file_path) + " (" +
                                    file.LastError() + ")");
            ok = false;
        }
        if (ok) {
            *crc = result;
        }
        return ok;
    }

    bool WriteFileData(const SourceEntry& entry,
                       bool verify_crc,
                       uint32_t expected_crc,
                       std::string* error) {
        FileHandle file;
        if (!file.Open(entry.file_path, FileOpenMode::kRead)) {
            SetErrorText(error, "cannot open source file: " +
                                    PathToUtf8(entry.file_path) + " (" +
                                    file.LastError() + ")");
            return false;
        }
        uint64_t remaining = entry.file_size;
        uint32_t crc = 0;
        char buffer[kStreamChunk];
        bool ok = true;
        while (remaining > 0) {
            const size_t want = remaining < sizeof(buffer)
                                    ? static_cast<size_t>(remaining)
                                    : sizeof(buffer);
            size_t read = 0;
            if (!file.Read(buffer, want, &read)) {
                SetErrorText(error, "cannot read source file: " +
                                        PathToUtf8(entry.file_path) + " (" +
                                        file.LastError() + ")");
                ok = false;
                break;
            }
            if (read == 0) {
                SetErrorText(error, "source file changed while reading: " +
                                        PathToUtf8(entry.file_path));
                ok = false;
                break;
            }
            if (verify_crc) {
                crc = Crc32Update(crc, buffer, read);
            }
            if (!Write(buffer, read, error)) {
                ok = false;
                break;
            }
            remaining -= static_cast<uint64_t>(read);
        }
        if (ok) {
            char extra = 0;
            size_t extra_read = 0;
            if (!file.Read(&extra, 1, &extra_read)) {
                SetErrorText(error, "cannot read source file: " +
                                        PathToUtf8(entry.file_path) + " (" +
                                        file.LastError() + ")");
                ok = false;
            } else if (extra_read != 0) {
                SetErrorText(error, "source file changed while reading: " +
                                        PathToUtf8(entry.file_path));
                ok = false;
            }
        }
        if (!file.Close() && ok) {
            SetErrorText(error, "cannot close source file: " +
                                    PathToUtf8(entry.file_path) + " (" +
                                    file.LastError() + ")");
            ok = false;
        }
        if (ok && verify_crc && crc != expected_crc) {
            SetErrorText(error, "source file changed while reading: " +
                                    PathToUtf8(entry.file_path));
            ok = false;
        }
        return ok;
    }

public:
    bool AddEntry(const SourceEntry& entry, std::string* error) {
        const uint64_t size = entry.from_memory ? entry.memory->size()
                                                : entry.file_size;
        const int method = options_.compression == ZipCompression::kStore
                               ? 0
                               : Z_DEFLATED;
        const int level = options_.compression == ZipCompression::kDeflate
                              ? options_.level
                              : 0;
        const bool encrypt = !options_.password.empty();
        const bool aes = encrypt &&
                         options_.encryption == ZipEncryption::kWinZipAes;
        const uint8_t aes_strength =
            static_cast<uint8_t>(options_.aes_strength);
        uint32_t crc = 0;
        if (encrypt && !ComputeCrc(entry, &crc, error)) {
            return false;
        }
        if (!BeginEntry(entry.name, size, crc, method, level, entry.dos_date,
                        false, encrypt, aes, aes_strength, entry.comment,
                        error)) {
            return false;
        }
        if (entry.from_memory) {
            if (!Write(entry.memory->data(), entry.memory->size(), error)) {
                return false;
            }
        } else if (!WriteFileData(entry, encrypt, crc, error)) {
            return false;
        }
        return EndEntry(error);
    }

private:
    zipFile zip_ = nullptr;
    ZipOptions options_;
    std::string memory_buffer_;
    MemoryStream memory_stream_;
    bool memory_mode_ = false;
    bool entry_open_ = false;
};

// ---------------------------------------------------------------------------
// 压缩来源准备 / 输出。
// ---------------------------------------------------------------------------

bool BaseNameOfPath(const PathString& path,
                    std::string* name,
                    std::string* error) {
    PathString file_name;
    if (!FilePathApartFileName(path, file_name) || file_name.empty()) {
        SetErrorText(error, "cannot get file name from: " + PathToUtf8(path));
        return false;
    }
#if defined(OS_WIN)
    std::string utf8 = UTF16ToUTF8(file_name);
#else
    std::string utf8 = file_name;
#endif
    if (utf8.empty() || !IsValidUtf8(utf8)) {
        SetErrorText(error, "file name is not valid UTF-8: " + PathToUtf8(path));
        return false;
    }
    std::string normalized;
    if (!NormalizeEntryName(utf8, false, &normalized, error)) {
        return false;
    }
    if (IsDirectoryName(normalized)) {
        SetErrorText(error, "file name ends with a separator: " + utf8);
        return false;
    }
    name->swap(normalized);
    return true;
}

bool AddUniqueName(const std::string& name,
                   std::set<std::string>* names,
                   std::string* error) {
    const std::string folded = FoldAsciiCase(name);
    if (!names->insert(folded).second) {
        SetErrorText(error, "duplicate zip entry name: " + name);
        return false;
    }
    return true;
}

bool PrepareFileSources(const std::vector<PathString>& files,
                        std::vector<SourceEntry>* sources,
                        std::string* error) {
    if (files.empty()) {
        SetErrorText(error, "no input files");
        return false;
    }
    std::vector<SourceEntry> result;
    result.reserve(files.size());
    std::set<std::string> names;
    for (const PathString& path : files) {
        if (path.empty()) {
            SetErrorText(error, "input file path is empty");
            return false;
        }
        if (!FilePathIsExist(path, false)) {
            SetErrorText(error, "input file does not exist: " +
                                    PathToUtf8(path));
            return false;
        }
        if (FilePathIsExist(path, true)) {
            SetErrorText(error, "input path is a directory: " +
                                    PathToUtf8(path));
            return false;
        }
        const int64_t size = GetFileSize(path);
        if (size < 0) {
            SetErrorText(error, "cannot get input file size: " +
                                    PathToUtf8(path));
            return false;
        }
        std::string name;
        if (!BaseNameOfPath(path, &name, error)) {
            return false;
        }
        if (!AddUniqueName(name, &names, error)) {
            return false;
        }
        SourceEntry entry;
        entry.from_memory = false;
        entry.file_path = path;
        entry.file_size = static_cast<uint64_t>(size);
        entry.name = std::move(name);
        entry.dos_date = DosDateTimeNow();
        result.push_back(std::move(entry));
    }
    sources->swap(result);
    return true;
}

bool PrepareMemorySources(const std::vector<ZipMemoryEntry>& entries,
                          std::vector<SourceEntry>* sources,
                          std::string* error) {
    if (entries.empty()) {
        SetErrorText(error, "no memory entries");
        return false;
    }
    std::vector<SourceEntry> result;
    result.reserve(entries.size());
    std::set<std::string> names;
    for (const ZipMemoryEntry& input : entries) {
        if (input.name.empty()) {
            SetErrorText(error, "memory entry name is empty");
            return false;
        }
        if (!IsValidUtf8(input.name)) {
            SetErrorText(error, "memory entry name is not valid UTF-8: " +
                                    input.name);
            return false;
        }
        std::string normalized;
        if (!NormalizeEntryName(input.name, false, &normalized, error)) {
            return false;
        }
        if (IsDirectoryName(normalized)) {
            SetErrorText(error,
                         "memory entry name must not end with '/': " + input.name);
            return false;
        }
        if (!AddUniqueName(normalized, &names, error)) {
            return false;
        }
        SourceEntry entry;
        entry.from_memory = true;
        entry.memory = &input.data;
        entry.name = std::move(normalized);
        entry.dos_date = DosDateTimeNow();
        result.push_back(std::move(entry));
    }
    sources->swap(result);
    return true;
}

bool WriteSourcesToFile(const std::vector<SourceEntry>& sources,
                        const PathString& zip_path,
                        const ZipOptions& options,
                        std::string* error) {
    if (zip_path.empty()) {
        SetErrorText(error, "output zip path is empty");
        return false;
    }
    if (!ValidateOptions(options, error)) {
        return false;
    }

    PathString parent;
    if (FilePathApartDirectory(zip_path, parent) && !parent.empty()) {
        if (!EnsureDirectory(parent, error)) {
            return false;
        }
    }

    const PathString temp_path = MakeTempPath(zip_path);
    if (temp_path.empty()) {
        SetErrorText(error, "cannot create temporary file next to: " +
                                PathToUtf8(zip_path));
        return false;
    }

    ZipWriterImpl writer;
    bool ok = writer.OpenFile(temp_path, options, error);
    if (ok) {
        for (const SourceEntry& source : sources) {
            if (!writer.AddEntry(source, error)) {
                ok = false;
                break;
            }
        }
    }
    if (ok) {
        ok = writer.Finish(error);
    }
    if (!ok) {
        writer.Abort();
        DeleteFile(temp_path);
        return false;
    }
    if (!ReplaceFile(temp_path, zip_path, error)) {
        DeleteFile(temp_path);
        return false;
    }
    return true;
}

bool WriteSourcesToMemory(const std::vector<SourceEntry>& sources,
                          const ZipOptions& options,
                          std::string* zip_data,
                          std::string* error) {
    if (!ValidateOptions(options, error)) {
        return false;
    }
    ZipWriterImpl writer;
    if (!writer.OpenMemory(options, error)) {
        return false;
    }
    for (const SourceEntry& source : sources) {
        if (!writer.AddEntry(source, error)) {
            writer.Abort();
            return false;
        }
    }
    if (!writer.Finish(error)) {
        writer.Abort();
        return false;
    }
    *zip_data = std::move(writer.memory_data());
    return true;
}

// ---------------------------------------------------------------------------
// 密码重写。
// ---------------------------------------------------------------------------

}  // namespace

// ---------------------------------------------------------------------------
// ZipReader。
// ---------------------------------------------------------------------------

ZipReader::ZipReader() = default;

ZipReader::~ZipReader() {
    Close();
}

void ZipReader::SetError(const std::string& error) {
    last_error_ = error;
}

bool ZipReader::OpenFile(const PathString& path) {
    Close();
    if (path.empty()) {
        SetError("zip path is empty");
        return false;
    }
    zlib_filefunc64_def funcs;
    FillFileFuncs(&funcs);
    unzFile file = unzOpen2_64(path.c_str(), &funcs);
    if (file == nullptr) {
        SetError("cannot open zip file: " + PathToUtf8(path));
        return false;
    }
    archive_ = file;
    return true;
}

bool ZipReader::OpenMemory(const void* data, size_t size) {
    Close();
    if (data == nullptr || size == 0) {
        SetError("zip data is empty");
        return false;
    }
    MemoryStream* stream = new (std::nothrow) MemoryStream();
    if (stream == nullptr) {
        SetError("out of memory while opening zip data");
        return false;
    }
    stream->read_data = static_cast<const char*>(data);
    stream->read_size = size;

    zlib_filefunc64_def funcs;
    FillMemoryFuncs(&funcs, stream);
    unzFile file = unzOpen2_64("", &funcs);
    if (file == nullptr) {
        delete stream;
        SetError("zip data is not a valid ZIP archive");
        return false;
    }
    memory_stream_ = stream;
    archive_ = file;
    return true;
}

void ZipReader::Close() {
    if (archive_ != nullptr) {
        unzFile file = static_cast<unzFile>(archive_);
        unzCloseCurrentFile(file);
        unzClose(file);
        archive_ = nullptr;
    }
    delete static_cast<MemoryStream*>(memory_stream_);
    memory_stream_ = nullptr;
    password_.clear();
}

bool ZipReader::IsOpen() const {
    return archive_ != nullptr;
}

void ZipReader::SetPassword(const std::string& password) {
    password_ = password;
}

const std::string& ZipReader::LastError() const {
    return last_error_;
}

bool ZipReader::GetEntries(std::vector<ZipEntryInfo>& entries) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    std::vector<ReaderEntry> internal;
    std::string error;
    if (!EnumerateEntries(static_cast<unzFile>(archive_), &internal, &error)) {
        SetError(error);
        return false;
    }
    std::vector<ZipEntryInfo> result;
    result.reserve(internal.size());
    for (ReaderEntry& entry : internal) {
        result.push_back(std::move(entry.info));
    }
    entries.swap(result);
    return true;
}

bool ZipReader::GetComment(std::string& comment) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    std::string result;
    std::string error;
    if (!GetGlobalComment(static_cast<unzFile>(archive_), &result, &error)) {
        SetError(error);
        return false;
    }
    comment.swap(result);
    return true;
}

bool ZipReader::FindEntry(const std::string& name, ZipEntryInfo* info) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    ReaderEntry entry;
    std::string error;
    if (!LocateEntry(static_cast<unzFile>(archive_), name, &entry, nullptr,
                     &error)) {
        SetError(error);
        return false;
    }
    if (info != nullptr) {
        *info = std::move(entry.info);
    }
    return true;
}

bool ZipReader::ExtractToMemory(const std::string& name, std::string& data) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    unzFile file = static_cast<unzFile>(archive_);
    ReaderEntry entry;
    std::string error;
    if (!LocateEntry(file, name, &entry, nullptr, &error)) {
        SetError(error);
        return false;
    }
    std::string output;
    if (!ReadEntryToMemory(file, entry.info, password_, &output,
                           &error)) {
        SetError(error);
        return false;
    }
    data.swap(output);
    return true;
}

bool ZipReader::ExtractToMemory(const std::vector<std::string>& names,
                                std::vector<ZipMemoryEntry>& entries) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    if (names.empty()) {
        SetError("no zip entries requested");
        return false;
    }

    unzFile file = static_cast<unzFile>(archive_);
    std::vector<ZipMemoryEntry> result;
    result.reserve(names.size());
    std::set<std::string> seen;
    std::string error;

    for (const std::string& name : names) {
        if (!seen.insert(name).second) {
            SetError("duplicate zip entry requested: " + name);
            return false;
        }
        ReaderEntry entry;
        if (!LocateEntry(file, name, &entry, nullptr, &error)) {
            SetError(error);
            return false;
        }
        if (entry.info.is_directory) {
            SetError("zip entry is a directory: " + name);
            return false;
        }
        std::string output;
        if (!ReadEntryToMemory(file, entry.info, password_, &output,
                               &error)) {
            SetError(error);
            return false;
        }
        ZipMemoryEntry item;
        item.name = entry.info.name;
        item.data = std::move(output);
        result.push_back(std::move(item));
    }
    entries.swap(result);
    return true;
}

bool ZipReader::ExtractAllToMemory(std::vector<ZipMemoryEntry>& entries) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    unzFile file = static_cast<unzFile>(archive_);
    std::vector<ZipMemoryEntry> result;
    std::string error;

    unz_global_info64 global = {};
    if (unzGetGlobalInfo64(file, &global) != UNZ_OK) {
        SetError("cannot read zip global info");
        return false;
    }
    if (global.number_entry == 0) {
        entries.clear();
        return true;
    }

    int status = unzGoToFirstFile(file);
    while (status == UNZ_OK) {
        ReaderEntry entry;
        if (!ReadCurrentEntryInfo(file, &entry, &error)) {
            SetError(error);
            return false;
        }
        if (!entry.info.is_directory) {
            std::string output;
            if (!ReadEntryToMemory(file, entry.info, password_, &output,
                                   &error)) {
                SetError(error);
                return false;
            }
            ZipMemoryEntry item;
            item.name = entry.info.name;
            item.data = std::move(output);
            result.push_back(std::move(item));
        }
        status = unzGoToNextFile(file);
    }
    if (status != UNZ_END_OF_LIST_OF_FILE) {
        SetError(CodeError("unzGoToNextFile", status));
        return false;
    }
    entries.swap(result);
    return true;
}

bool ZipReader::ExtractToFile(const std::string& name,
                              const PathString& output_path,
                              bool overwrite) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    unzFile file = static_cast<unzFile>(archive_);
    ReaderEntry entry;
    std::string error;
    if (!LocateEntry(file, name, &entry, nullptr, &error)) {
        SetError(error);
        return false;
    }
    if (entry.info.is_directory) {
        SetError("zip entry is a directory: " + name);
        return false;
    }
    if (!WriteEntryToPath(file, entry.info, password_, output_path,
                          overwrite, &error)) {
        SetError(error);
        return false;
    }
    return true;
}

bool ZipReader::ExtractToDirectory(const PathString& directory,
                                   bool overwrite) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    unzFile file = static_cast<unzFile>(archive_);
    std::vector<ReaderEntry> entries;
    std::string error;
    if (!EnumerateEntries(file, &entries, &error)) {
        SetError(error);
        return false;
    }
    std::vector<PathString> targets;
    if (!BuildExtractionTargets(entries, directory, &targets, &error)) {
        SetError(error);
        return false;
    }
    if (!EnsureDirectory(directory, &error)) {
        SetError(error);
        return false;
    }
    if (entries.empty()) {
        return true;
    }

    size_t index = 0;
    int status = unzGoToFirstFile(file);
    while (status == UNZ_OK) {
        if (index >= entries.size()) {
            SetError("zip archive changed while extracting");
            return false;
        }
        if (entries[index].info.is_directory) {
            if (!CreateDirectory(targets[index])) {
                SetError("cannot create directory: " +
                         PathToUtf8(targets[index]));
                return false;
            }
        } else if (!WriteEntryToPath(file, entries[index].info, password_,
                                     targets[index], overwrite, &error)) {
            SetError(error);
            return false;
        }
        ++index;
        status = unzGoToNextFile(file);
    }
    if (status != UNZ_END_OF_LIST_OF_FILE || index != entries.size()) {
        SetError(status == UNZ_END_OF_LIST_OF_FILE
                     ? "zip archive changed while extracting"
                     : CodeError("unzGoToNextFile", status));
        return false;
    }
    return true;
}

bool ZipReader::ExtractToDirectory(const std::vector<std::string>& names,
                                   const PathString& directory,
                                   bool overwrite) {
    if (archive_ == nullptr) {
        SetError("zip is not open");
        return false;
    }
    if (names.empty()) {
        SetError("no zip entries requested");
        return false;
    }

    unzFile file = static_cast<unzFile>(archive_);
    std::vector<ReaderEntry> entries;
    std::vector<unz64_file_pos> positions;
    entries.reserve(names.size());
    positions.reserve(names.size());
    std::set<std::string> seen;
    std::string error;

    for (const std::string& name : names) {
        if (!seen.insert(name).second) {
            SetError("duplicate zip entry requested: " + name);
            return false;
        }
        ReaderEntry entry;
        unz64_file_pos position = {};
        if (!LocateEntry(file, name, &entry, &position, &error)) {
            SetError(error);
            return false;
        }
        entries.push_back(std::move(entry));
        positions.push_back(position);
    }

    std::vector<PathString> targets;
    if (!BuildExtractionTargets(entries, directory, &targets, &error)) {
        SetError(error);
        return false;
    }
    if (!EnsureDirectory(directory, &error)) {
        SetError(error);
        return false;
    }

    for (size_t index = 0; index < entries.size(); ++index) {
        if (unzGoToFilePos64(file, &positions[index]) != UNZ_OK) {
            SetError("cannot seek to zip entry: " + names[index]);
            return false;
        }
        if (entries[index].info.is_directory) {
            if (!CreateDirectory(targets[index])) {
                SetError("cannot create directory: " +
                         PathToUtf8(targets[index]));
                return false;
            }
        } else if (!WriteEntryToPath(file, entries[index].info, password_,
                                     targets[index], overwrite, &error)) {
            SetError(error);
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// 压缩 API。
// ---------------------------------------------------------------------------

bool ZipCompressFiles(const std::vector<PathString>& files,
                      const PathString& zip_path,
                      const ZipOptions& options,
                      std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    std::vector<SourceEntry> sources;
    std::string local_error;
    if (!PrepareFileSources(files, &sources, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    if (!WriteSourcesToFile(sources, zip_path, options, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    return true;
}

bool ZipCompressFilesToMemory(const std::vector<PathString>& files,
                              std::string& zip_data,
                              const ZipOptions& options,
                              std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    std::vector<SourceEntry> sources;
    std::string local_error;
    if (!PrepareFileSources(files, &sources, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    std::string output;
    if (!WriteSourcesToMemory(sources, options, &output, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    zip_data.swap(output);
    return true;
}

bool ZipCompressMemory(const std::vector<ZipMemoryEntry>& entries,
                       const PathString& zip_path,
                       const ZipOptions& options,
                       std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    std::vector<SourceEntry> sources;
    std::string local_error;
    if (!PrepareMemorySources(entries, &sources, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    if (!WriteSourcesToFile(sources, zip_path, options, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    return true;
}

bool ZipCompressMemoryToMemory(const std::vector<ZipMemoryEntry>& entries,
                               std::string& zip_data,
                               const ZipOptions& options,
                               std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    std::vector<SourceEntry> sources;
    std::string local_error;
    if (!PrepareMemorySources(entries, &sources, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    std::string output;
    if (!WriteSourcesToMemory(sources, options, &output, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    zip_data.swap(output);
    return true;
}

// ---------------------------------------------------------------------------
// 密码重写。
// ---------------------------------------------------------------------------

bool ZipChangePassword(const PathString& zip_path,
                       const std::string& old_password,
                       const std::string& new_password,
                       std::string* error) {
    if (error != nullptr) {
        error->clear();
    }
    std::string local_error;
    if (zip_path.empty()) {
        SetErrorText(error, "zip path is empty");
        return false;
    }

    ZipReader reader;
    if (!reader.OpenFile(zip_path)) {
        SetErrorText(error, reader.LastError());
        return false;
    }
    unzFile input = static_cast<unzFile>(reader.archive_);

    std::vector<ReaderEntry> entries;
    std::vector<unz64_file_pos> positions;
    if (!EnumerateEntries(input, &entries, &positions, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }
    std::string comment;
    if (!GetGlobalComment(input, &comment, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }

    ZipOptions options;
    options.password = new_password;
    options.comment = comment;
    if (!ValidateOptions(options, &local_error)) {
        SetErrorText(error, local_error);
        return false;
    }

    const PathString temp_path = MakeTempPath(zip_path);
    if (temp_path.empty()) {
        SetErrorText(error, "cannot create temporary file next to: " +
                                PathToUtf8(zip_path));
        return false;
    }

    ZipWriterImpl writer;
    bool ok = writer.OpenFile(temp_path, options, &local_error);
    if (ok) {
        for (size_t index = 0; index < entries.size(); ++index) {
            ReaderEntry& entry = entries[index];
            if (unzGoToFilePos64(input, &positions[index]) != UNZ_OK) {
                SetErrorText(&local_error, "cannot seek to zip entry: " +
                                               entry.info.name);
                ok = false;
                break;
            }
            if (entry.info.is_directory) {
                const uint32_t dos_date = entry.info.dos_date != 0
                                              ? entry.info.dos_date
                                              : DosDateTimeNow();
                if (!writer.BeginEntry(entry.info.name, 0, 0, 0, 0, dos_date,
                                       true, false, false, 0,
                                       entry.info.comment, &local_error) ||
                    !writer.EndEntry(&local_error)) {
                    ok = false;
                    break;
                }
                continue;
            }

            int method = 0;
            int level = 0;
            if (!OpenEntryData(input, entry.info, old_password,
                               &method, &level, &local_error)) {
                ok = false;
                break;
            }
            const bool encrypt = !new_password.empty();
            const bool aes = encrypt && entry.info.is_aes;
            const uint8_t aes_strength =
                entry.info.aes_strength >= 1 && entry.info.aes_strength <= 3
                    ? entry.info.aes_strength
                    : static_cast<uint8_t>(ZipAesStrength::kAes256);
            const uint32_t dos_date = entry.info.dos_date != 0
                                          ? entry.info.dos_date
                                          : DosDateTimeNow();
            if (!writer.BeginEntry(entry.info.name,
                                   entry.info.uncompressed_size,
                                   entry.info.crc32, method, level,
                                   dos_date, false, encrypt, aes,
                                   aes_strength, entry.info.comment,
                                   &local_error)) {
                unzCloseCurrentFile(input);
                ok = false;
                break;
            }
            if (!StreamOpenEntryData(
                    input, entry.info.uncompressed_size,
                    entry.info.is_encrypted,
                    [&](const char* buffer, size_t size) {
                        return writer.Write(buffer, size, &local_error);
                    },
                    &local_error, nullptr, &local_error)) {
                ok = false;
                break;
            }
            if (!writer.EndEntry(&local_error)) {
                ok = false;
                break;
            }
        }
        if (ok) {
            ok = writer.Finish(&local_error);
        }
    }

    if (!ok) {
        writer.Abort();
        DeleteFile(temp_path);
        SetErrorText(error, local_error);
        return false;
    }

    // 关闭原归档（Windows 下替换被打开的文件可能失败），再验证临时归档。
    reader.Close();

    ZipReader verify;
    if (!verify.OpenFile(temp_path)) {
        SetErrorText(error, verify.LastError());
        DeleteFile(temp_path);
        return false;
    }
    std::vector<ZipEntryInfo> verify_entries;
    if (!verify.GetEntries(verify_entries) ||
        verify_entries.size() != entries.size()) {
        SetErrorText(error, "rewritten zip verification failed");
        DeleteFile(temp_path);
        return false;
    }
    for (size_t index = 0; index < entries.size(); ++index) {
        if (verify_entries[index].name != entries[index].info.name) {
            SetErrorText(error, "rewritten zip entry order changed");
            DeleteFile(temp_path);
            return false;
        }
    }
    verify.Close();

    if (!ReplaceFile(temp_path, zip_path, error)) {
        DeleteFile(temp_path);
        return false;
    }
    return true;
}

}  // namespace nbase

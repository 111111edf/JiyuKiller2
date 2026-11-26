// Utilities for file and filepath operation, including the streaming FileHandle.

#ifndef BASE_FILE_FILE_UTIL_H_
#define BASE_FILE_FILE_UTIL_H_

#include <list>
#include <stdio.h>
#include <string>
#include "base/base_export.h"
#include "base/base_types.h"
#include "base/file/file_path.h"

namespace nbase
{

// Null-terminated array of separators used to separate components in path.
// Each character in this array is a valid separator
extern const PathChar kFilePathSeparators[];
// A special path component meaning "this directory."
extern const PathChar kFilePathCurrentDirectory[];
// A special path component meaning "the parent directory."
extern const PathChar kFilePathParentDirectory[];
// The character used to identify a file extension.
extern const PathChar kFilePathExtensionSeparator;

// Check the character is filepath separator
BASE_EXPORT bool IsFilePathSeparator(const PathChar separator);
BASE_EXPORT bool IsFilePathSeparator(const PathString &separator);

// Get the file extension from filepath
BASE_EXPORT bool FilePathExtension(const PathString &filepath_in,
								   PathString &extension_out);

// Get the directory from the whole filepath
BASE_EXPORT bool FilePathApartDirectory(const PathString &filepath_in, PathString &directory_out);
BASE_EXPORT bool FilePathApartDirectory(CCPathString filepath_in, CPathString* directory_out);
// Get the filename from the whole filepath
BASE_EXPORT bool FilePathApartFileName(const PathString &filepath_in, PathString &filename_out);
BASE_EXPORT bool FilePathApartFileName(CCPathString filepath_in, CPathString* filename_out);

// Parse and extract all components of a path
BASE_EXPORT bool ParsePathComponents(const PathChar *PathChar,
									 std::list<PathString> &components);

// Check if |component| is a directory
BASE_EXPORT bool IsDirectoryComponent(const PathString &component);

// Compose the filepath from directory and filename
BASE_EXPORT bool FilePathCompose(const PathString &directory_in,
								 const PathString &filename_in,
								 PathString &filepath_out);

// Get the current filepath
BASE_EXPORT bool FilePathCurrentDirectory(PathString &directory_out);

// Check the filepath is exist
// If |is_directory| is true, check a directory, or check the path
BASE_EXPORT bool FilePathIsExist(const PathChar *filepath_in,
								 bool is_directory);
BASE_EXPORT bool FilePathIsExist(const PathString &filepath_in,
								 bool is_directory);

// 将文件系统路径转换为 UTF-8 文本；Windows 下执行 UTF-16 -> UTF-8。
BASE_EXPORT std::string PathToUtf8(const PathString &path);

// Create a directory, all subdirs will be created if not existing
BASE_EXPORT bool CreateDirectory(const PathChar* full_path);
BASE_EXPORT bool CreateDirectory(const PathString& full_path);

// Wrapper for fopen-like calls. Returns non-NULL FILE* on success
BASE_EXPORT FILE* OpenFile(const PathChar *filepath, const PathChar *mode);
BASE_EXPORT FILE* OpenFile(const PathString &filepath, const PathChar *mode);

// Closes file opened by OpenFile. Returns true on success
BASE_EXPORT bool CloseFile(FILE *file);

// 流式文件句柄的打开方式。
enum class FileOpenMode {
	kRead,            // 只读；文件必须存在（"rb"）
	kWrite,           // 只写；创建或截断（"wb"）
	kReadWrite,       // 读写；文件必须存在（"r+b"）
	kReadWriteCreate, // 读写；创建或截断（"w+b"）
	kAppend,          // 追加写；文件不存在时创建（"ab"）
};

// Seek 的相对起点。
enum class FileSeekOrigin {
	kBegin,   // 从文件开头
	kCurrent, // 从当前位置
	kEnd,     // 从文件末尾
};

// 流式文件句柄：Open -> Read / Write / Seek / Tell / Flush -> Close。
//
// 设计为独占所有权的 RAII 句柄：析构时自动 Close；支持移动，禁止拷贝。
// 底层复用 nbase::OpenFile / CloseFile（Windows 下为宽字符路径），
// 因此不重复实现平台文件打开逻辑；一次只持有一个文件句柄。
//
// Read / Write 通过输出参数返回一次底层 I/O 的实际字节数：
//   - Read 读到 EOF 时返回 true 且 bytes_read 小于请求值（或为 0）；
//     只有 I/O 错误才返回 false。
//   - Write 可能短写；返回 true 表示没有错误，调用方应检查 bytes_written。
//     WriteAll 会循环直到全部写完或出错。
//
// 同一实例不是线程安全的；多线程请各用各的 FileHandle。
class BASE_EXPORT FileHandle {
public:
	FileHandle();
	~FileHandle();

	FileHandle(FileHandle&&) noexcept;
	FileHandle& operator=(FileHandle&&) noexcept;

	FileHandle(const FileHandle&) = delete;
	FileHandle& operator=(const FileHandle&) = delete;

	// 打开文件。已在打开状态时返回 false（需先 Close）。
	bool Open(const PathString& path, FileOpenMode mode);
	bool IsOpen() const;
	// 关闭句柄。未打开时返回 true；关闭失败时句柄已失效，LastError 保留原因。
	bool Close();

	// 读取至多 size 字节。bytes_read 可为空；成功时写入实际读取字节数。
	bool Read(void* buffer, size_t size, size_t* bytes_read = nullptr);
	// 写入至多 size 字节。bytes_written 可为空；成功时写入实际写入字节数。
	bool Write(const void* data, size_t size, size_t* bytes_written = nullptr);
	// 循环写入直到 size 字节全部写完；短写会自动重试，无进展或出错返回 false。
	bool WriteAll(const void* data, size_t size);

	bool Seek(int64_t offset, FileSeekOrigin origin);
	bool Tell(int64_t* offset);
	// 刷新输出缓冲；只读句柄调用为无操作。
	bool Flush();
	// 底层流是否处于错误状态，或最近一次操作是否失败（供需要错误探测的
	// 适配层使用，例如 zip_util 的 zerror 回调）。
	bool HasError() const;

	// 最近一次失败的描述；成功操作会清空它。
	const std::string& LastError() const;

private:
	void SetError(const std::string& error);
	void Reset() noexcept;

	void* file_ = nullptr;  // 内部为 FILE*，避免头文件引入 <stdio.h>。
	bool readable_ = false;
	bool writable_ = false;
	std::string last_error_;
};

// Reads the given number of bytes from the file into the buffer
BASE_EXPORT int ReadFile(const PathChar *filepath,
						 void *data_out,
						 size_t size);
BASE_EXPORT int ReadFile(const PathString &filepath,
						 void *data_out,
						 size_t size);


// Read the file at |path| into |contents|, returning true on success.
BASE_EXPORT bool ReadFileToString(const PathString &filepath,
								  std::string &contents_out);

// Writes the content of given buffer into the file
BASE_EXPORT int WriteFile(const PathChar *filepath,
						  const void *data,
						  size_t size);
BASE_EXPORT int WriteFile(const PathString &filepath, const std::string &data);

// Copies a single file.
BASE_EXPORT bool CopyFile(const PathString &from_path,
						  const PathString &to_path);

// Deletes the given path.
BASE_EXPORT bool DeleteFile(const PathString &filepath);

// Get file size.
BASE_EXPORT int64_t GetFileSize(const PathString &filepath);

}  // namespace nbase

#endif  // BASE_FILE_FILE_UTIL_H_
// Copyright (c) 2011, NetEase Inc. All rights reserved.
//
// Author: rl
// Date: 2011/6/12
//
// Modified by wrt(guangguang)
// Date: 2013/9/17
//
// Utilities for file and filepath operation

#if !defined(_WIN32) && !defined(_FILE_OFFSET_BITS)
// 让 POSIX 下的 ftello / fseeko 使用 64 位偏移。
#define _FILE_OFFSET_BITS 64
#endif

#include "base/file/file_util.h"
#include <cerrno>
#include <cstdio>
#include <limits>
#include <memory>
#include <utility>
#include "base/util/string_util.h"
#include "base/memory/deleter.h"

#if defined(OS_POSIX)
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <errno.h>
#endif  // OS_POSIX

namespace nbase
{

std::string PathToUtf8(const PathString &path)
{
#if defined(OS_WIN)
	return UTF16ToUTF8(path);
#else
	return path;
#endif
}

namespace
{

#if defined(OS_WIN)
const PathChar kFileModeRead[] = L"rb";
const PathChar kFileModeWrite[] = L"wb";
const PathChar kFileModeReadWrite[] = L"r+b";
const PathChar kFileModeReadWriteCreate[] = L"w+b";
const PathChar kFileModeAppend[] = L"ab";
#else
const PathChar kFileModeRead[] = "rb";
const PathChar kFileModeWrite[] = "wb";
const PathChar kFileModeReadWrite[] = "r+b";
const PathChar kFileModeReadWriteCreate[] = "w+b";
const PathChar kFileModeAppend[] = "ab";
#endif

FILE* AsFile(void* handle)
{
	return static_cast<FILE*>(handle);
}

int SeekFile64(FILE* file, int64_t offset, int origin)
{
#if defined(OS_WIN)
	return _fseeki64(file, static_cast<__int64>(offset), origin);
#else
	return fseeko(file, static_cast<off_t>(offset), origin);
#endif
}

int64_t TellFile64(FILE* file)
{
#if defined(OS_WIN)
	const __int64 offset = _ftelli64(file);
#else
	const off_t offset = ftello(file);
#endif
	return offset < 0 ? -1 : static_cast<int64_t>(offset);
}

std::string PathForError(const PathString& path)
{
#if defined(OS_WIN)
	std::string text = UTF16ToUTF8(path);
#else
	std::string text = path;
#endif
	return text.empty() ? std::string("<path>") : text;
}

std::string ErrnoText(const char* action, int code)
{
	return std::string(action) + " failed (errno " + std::to_string(code) + ")";
}

}  // namespace

#if defined(OS_POSIX)
const PathChar kEndChar = '\0';
const PathChar kFilePathSeparators[] = "/";
const PathChar kFilePathCurrentDirectory[]  = ".";
const PathChar kFilePathParentDirectory[]   = "..";
const PathChar kFilePathExtensionSeparator  = '.';
#elif defined(OS_WIN)
const PathChar kEndChar = L'\0';
const PathChar kFilePathSeparators[] = L"\\/";
const PathChar kFilePathCurrentDirectory[] = L".";
const PathChar kFilePathParentDirectory[]  = L"..";
const PathChar kFilePathExtensionSeparator = L'.';
#endif  // OS_WIN

bool IsFilePathSeparator(const PathChar separator)
{
	if (separator == kEndChar)
		return false;

	size_t len = sizeof(kFilePathSeparators)/sizeof(PathChar);
	for (size_t i = 0; i < len; i++)
	{
		if (separator == kFilePathSeparators[i])
			return true;
	}

	return false;
}

bool IsFilePathSeparator(const PathString &separator)
{
	if (separator.empty())
		return false;
	PathChar c = separator[0];
	return IsFilePathSeparator(c);
}

bool FilePathExtension(const PathString &filepath_in, PathString &extension_out)
{
	if (filepath_in.size() == 0)
		return false;
	bool ret = false;
	PathString file_name;
	if (FilePathApartFileName(filepath_in, file_name))
	{
		size_t pos = file_name.rfind(kFilePathExtensionSeparator);
		if (pos != PathString::npos)
		{
			extension_out = file_name.substr(pos, PathString::npos);
			ret = true;
		}
	}
	return ret;
}

bool FilePathApartDirectory(const PathString &filepath_in, PathString &directory_out)
{
	size_t index = filepath_in.size() - 1;
	if (index <= 0 || filepath_in.size() == 0)
		return false;
	for (; index != 0; index--)
	{
		if (IsFilePathSeparator(filepath_in[index]))
		{
			if (index == filepath_in.size() - 1)
				directory_out = filepath_in;
			else
			    directory_out = filepath_in.substr(0, index + 1);
			return true;
		}
	}
	return false;
}
bool FilePathApartDirectory(CCPathString filepath_in, CPathString* directory_out) {
	if (!filepath_in || !directory_out) return false;

	size_t len = pathstrlen(filepath_in);
	if (len <= 1) return false;

	for (size_t index = len; index > 0; ) {
		index--;
		if (!IsFilePathSeparator(filepath_in[index])) continue;
		size_t copy_len = index + 1;
		CPathString buf = (CPathString)malloc((copy_len + 1) * sizeof(*buf));
		if (buf == NULL) return false;
		memcpy(buf, filepath_in, copy_len * sizeof(*buf));
		buf[copy_len] = '\0';
		*directory_out = buf;
		return true;
	}
	return false;
}
bool FilePathApartFileName(const PathString &filepath_in, PathString &filename_out)
{
	if (filepath_in.size() == 0)
		return false;
	bool ret = true;
	size_t separator_pos = PathString::npos;
	size_t separators_count = sizeof(kFilePathSeparators) / sizeof(PathChar);
	for (size_t index = 0; index < separators_count; index++)
	{
		separator_pos = filepath_in.rfind(kFilePathSeparators[index]);
		if (separator_pos != PathString::npos)
			break;
	}
	if (separator_pos++ != PathString::npos && separator_pos < filepath_in.size())
		filename_out = filepath_in.substr(separator_pos);
	else if (separator_pos >= filepath_in.size())
		ret = false;
	else
		filename_out = filepath_in;
	return ret;
}
bool FilePathApartFileName(CCPathString filepath_in, CPathString* filename_out) {
	if (!filepath_in || !filename_out) return false;

	size_t len = pathstrlen(filepath_in);
	if (len == 0) return false;

	size_t separator_pos = (size_t)-1;  /* 相当于 npos */
	for (size_t i = 0; i < 2; i++) {
		CCPathString p = pathstrrchr(filepath_in, kFilePathSeparators[i]);
		if (!p) continue;
		separator_pos = (size_t)(p - filepath_in);
		break;
	}

	CCPathString name_start = NULL;
	if (separator_pos == (size_t)-1) name_start = filepath_in;
	else if (separator_pos + 1 < len) name_start = filepath_in + separator_pos + 1;
	else return false;

	size_t name_len = pathstrlen(name_start);
	CPathString buf = (CPathString)malloc(name_len + 1);
	if (buf == NULL) return false;
	memcpy(buf, name_start, name_len + 1);
	*filename_out = buf;
	return true;
}
template<typename CharType>
bool IsPathSeparatorChar(CharType c, const CharType *seperators)
{
	for (const CharType *s = seperators; *s; ++s)
	{
		if (c == *s)
			return true;
	}
	return false;
}

template<typename CharType>
bool ParsePathComponentsT(const CharType *path,
						  const CharType *seperators,
						  std::list<std::basic_string<CharType> > &components)
{
	components.clear();
	if (path == NULL)
		return false;

	// 把路径切成“组件 + 其后的分隔符”，最后一个组件不带分隔符。
	// 旧实现会在最后一个组件之后继续 ++next 并读取 '\0' 之后的内存，
	// 导致 CreateDirectory 在 Debug 下生成带随机后缀的目录。
	const CharType *current = path;
	while (*current)
	{
		const CharType *start = current;
		while (*current && !IsPathSeparatorChar(*current, seperators))
			++current;

		if (current == start)
		{
			// 路径开头或连续分隔符：把这一段分隔符并入前一个组件；
			// 开头没有前一个组件时单独作为第一个组件（如 "\\server"、"/"）。
			while (*current && IsPathSeparatorChar(*current, seperators))
				++current;
			if (components.empty())
				components.push_back(std::basic_string<CharType>(start, current - start));
			else
				components.back().append(start, current - start);
			continue;
		}

		while (*current && IsPathSeparatorChar(*current, seperators))
			++current;
		components.push_back(std::basic_string<CharType>(start, current - start));
	}
	return true;
}

bool ParsePathComponents(const PathChar *path,
						 std::list<PathString> &components)
{
	return ParsePathComponentsT<PathChar>(path,
										  kFilePathSeparators,
										  components);
}

bool IsDirectoryComponent(const PathString &component)
{
	if (component.empty())
		return false;
#if defined(OS_WIN)
	return *component.rbegin() == kFilePathSeparators[0] ||
		*component.rbegin() == kFilePathSeparators[1];
#else
	return *component.rbegin() == kFilePathSeparators[0];
#endif // OS_WIN
}

bool FilePathCompose(const PathString &directory_in, 
	                 const PathString &filename_in, 
					 PathString &filepath_out)
{
	PathString directory;
	if (!FilePathApartDirectory(directory_in, directory))
		return false;
	filepath_out = directory + filename_in;
	return true;
}

bool FilePathIsExist(const PathString &filepath_in, bool is_directory)
{
	return FilePathIsExist((const PathChar *)filepath_in.c_str(), is_directory);
}

FILE* OpenFile(const PathString &filepath, const PathChar *mode)
{
	return OpenFile(filepath.c_str(), mode);
}

bool CloseFile(FILE *file)
{
	if (NULL == file)
		return true;
	return fclose(file) == 0;
}

int ReadFile(const PathString &filepath, void *data_out, size_t size)
{
	return ReadFile(filepath.c_str(), data_out, size);
}

int WriteFile(const PathString &filepath, const std::string &data)
{
	return WriteFile(filepath.c_str(), data.c_str(), data.size());
}

FileHandle::FileHandle() = default;

FileHandle::~FileHandle()
{
	if (file_ != nullptr)
	{
		CloseFile(AsFile(file_));
		file_ = nullptr;
	}
}

FileHandle::FileHandle(FileHandle&& other) noexcept
	: file_(other.file_),
	  readable_(other.readable_),
	  writable_(other.writable_),
	  last_error_(std::move(other.last_error_))
{
	other.Reset();
}

FileHandle& FileHandle::operator=(FileHandle&& other) noexcept
{
	if (this != &other)
	{
		if (file_ != nullptr)
			CloseFile(AsFile(file_));
		file_ = other.file_;
		readable_ = other.readable_;
		writable_ = other.writable_;
		last_error_ = std::move(other.last_error_);
		other.Reset();
	}
	return *this;
}

void FileHandle::SetError(const std::string& error)
{
	last_error_ = error;
}

void FileHandle::Reset() noexcept
{
	file_ = nullptr;
	readable_ = false;
	writable_ = false;
	last_error_.clear();
}

bool FileHandle::Open(const PathString& path, FileOpenMode mode)
{
	last_error_.clear();
	if (file_ != nullptr)
	{
		SetError("file handle is already open");
		return false;
	}
	if (path.empty())
	{
		SetError("file path is empty");
		return false;
	}

	const PathChar* mode_string = nullptr;
	bool readable = false;
	bool writable = false;
	bool append = false;
	switch (mode)
	{
	case FileOpenMode::kRead:
		mode_string = kFileModeRead;
		readable = true;
		break;
	case FileOpenMode::kWrite:
		mode_string = kFileModeWrite;
		writable = true;
		break;
	case FileOpenMode::kReadWrite:
		mode_string = kFileModeReadWrite;
		readable = true;
		writable = true;
		break;
	case FileOpenMode::kReadWriteCreate:
		mode_string = kFileModeReadWriteCreate;
		readable = true;
		writable = true;
		break;
	case FileOpenMode::kAppend:
		mode_string = kFileModeAppend;
		writable = true;
		append = true;
		break;
	default:
		SetError("invalid file open mode");
		return false;
	}

	FILE* file = OpenFile(path, mode_string);
	if (file == nullptr)
	{
		const int code = errno;
		SetError("cannot open file: " + PathForError(path) +
		         " (errno " + std::to_string(code) + ")");
		return false;
	}

	if (append && SeekFile64(file, 0, SEEK_END) != 0)
	{
		const int code = errno;
		CloseFile(file);
		SetError("cannot seek to end of file: " + PathForError(path) +
		         " (errno " + std::to_string(code) + ")");
		return false;
	}

	file_ = file;
	readable_ = readable;
	writable_ = writable;
	return true;
}

bool FileHandle::IsOpen() const
{
	return file_ != nullptr;
}

bool FileHandle::Close()
{
	last_error_.clear();
	if (file_ == nullptr)
		return true;

	FILE* file = AsFile(file_);
	file_ = nullptr;
	readable_ = false;
	writable_ = false;
	if (!CloseFile(file))
	{
		const int code = errno;
		SetError(ErrnoText("close file", code));
		return false;
	}
	return true;
}

bool FileHandle::Read(void* buffer, size_t size, size_t* bytes_read)
{
	last_error_.clear();
	if (bytes_read != nullptr)
		*bytes_read = 0;
	if (file_ == nullptr)
	{
		SetError("file handle is not open");
		return false;
	}
	if (!readable_)
	{
		SetError("file is not open for reading");
		return false;
	}
	if (size == 0)
		return true;
	if (buffer == nullptr)
	{
		SetError("read buffer is null");
		return false;
	}

	const size_t read = fread(buffer, 1, size, AsFile(file_));
	if (bytes_read != nullptr)
		*bytes_read = read;
	if (read < size && ferror(AsFile(file_)) != 0)
	{
		const int code = errno;
		SetError(ErrnoText("read file", code));
		return false;
	}
	return true;
}

bool FileHandle::Write(const void* data, size_t size, size_t* bytes_written)
{
	last_error_.clear();
	if (bytes_written != nullptr)
		*bytes_written = 0;
	if (file_ == nullptr)
	{
		SetError("file handle is not open");
		return false;
	}
	if (!writable_)
	{
		SetError("file is not open for writing");
		return false;
	}
	if (size == 0)
		return true;
	if (data == nullptr)
	{
		SetError("write buffer is null");
		return false;
	}

	const size_t written = fwrite(data, 1, size, AsFile(file_));
	if (bytes_written != nullptr)
		*bytes_written = written;
	if (written < size && ferror(AsFile(file_)) != 0)
	{
		const int code = errno;
		SetError(ErrnoText("write file", code));
		return false;
	}
	return true;
}

bool FileHandle::WriteAll(const void* data, size_t size)
{
	last_error_.clear();
	if (file_ == nullptr)
	{
		SetError("file handle is not open");
		return false;
	}
	if (!writable_)
	{
		SetError("file is not open for writing");
		return false;
	}
	if (size == 0)
		return true;
	if (data == nullptr)
	{
		SetError("write buffer is null");
		return false;
	}

	const char* current = static_cast<const char*>(data);
	size_t remaining = size;
	while (remaining > 0)
	{
		size_t written = 0;
		if (!Write(current, remaining, &written))
			return false;
		if (written == 0)
		{
			SetError("write made no progress");
			return false;
		}
		current += written;
		remaining -= written;
	}
	return true;
}

bool FileHandle::Seek(int64_t offset, FileSeekOrigin origin)
{
	last_error_.clear();
	if (file_ == nullptr)
	{
		SetError("file handle is not open");
		return false;
	}

	int whence = 0;
	switch (origin)
	{
	case FileSeekOrigin::kBegin:
		whence = SEEK_SET;
		break;
	case FileSeekOrigin::kCurrent:
		whence = SEEK_CUR;
		break;
	case FileSeekOrigin::kEnd:
		whence = SEEK_END;
		break;
	default:
		SetError("invalid file seek origin");
		return false;
	}

	if (SeekFile64(AsFile(file_), offset, whence) != 0)
	{
		const int code = errno;
		SetError(ErrnoText("seek file", code));
		return false;
	}
	clearerr(AsFile(file_));
	return true;
}

bool FileHandle::Tell(int64_t* offset)
{
	last_error_.clear();
	if (offset == nullptr)
	{
		SetError("tell output is null");
		return false;
	}
	if (file_ == nullptr)
	{
		SetError("file handle is not open");
		return false;
	}

	const int64_t position = TellFile64(AsFile(file_));
	if (position < 0)
	{
		const int code = errno;
		SetError(ErrnoText("tell file", code));
		return false;
	}
	*offset = position;
	return true;
}

bool FileHandle::Flush()
{
	last_error_.clear();
	if (file_ == nullptr)
	{
		SetError("file handle is not open");
		return false;
	}
	if (!writable_)
		return true;
	if (fflush(AsFile(file_)) != 0)
	{
		const int code = errno;
		SetError(ErrnoText("flush file", code));
		return false;
	}
	return true;
}

bool FileHandle::HasError() const
{
	if (file_ == nullptr)
		return false;
	return ferror(AsFile(file_)) != 0 || !last_error_.empty();
}

const std::string& FileHandle::LastError() const
{
	return last_error_;
}

bool ReadFileToString(const PathString &filepath, std::string &out)
{
	std::unique_ptr<FILE, nbase::DeleterFileClose> file;
#if defined(OS_WIN)
	file.reset(OpenFile(filepath.c_str(), L"rb"));
#else
	file.reset(OpenFile(filepath.c_str(), "rb"));
#endif

	if (!file)
		return false;

	size_t file_size = (size_t)GetFileSize(filepath);
	if (file_size > (std::numeric_limits<size_t>::max)()) //x64编译条件下，size_t的最大值转为int64_t会溢出，因此用无符号
		return false; // Too large

	bool read_ok = true;
	out.resize(file_size);
	if (!out.empty()) {
		read_ok = fread(&out[0], 1, out.size(), file.get()) == out.size();
	}

	return read_ok;
}

}  // namespace nbase

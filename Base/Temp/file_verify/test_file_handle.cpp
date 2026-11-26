// file_util FileHandle 流式读 / 写验证程序。
// 该文件只用于本地验证，不参与 base 工程编译。

#include "base/file/file_util.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

int g_failures = 0;

void Check(const char* name, bool ok) {
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

void CheckError(const char* name, bool ok, const std::string& error) {
    Check(name, ok);
    if (!ok && !error.empty()) {
        std::printf("     error: %s\n", error.c_str());
    }
}

nbase::PathString WorkDir() {
    return L"file_verify_work";
}

nbase::PathString Work(const wchar_t* name) {
    nbase::PathString path = WorkDir();
    path.push_back(L'\\');
    path += name;
    return path;
}

std::string MakePattern(size_t size, uint32_t seed) {
    std::string data(size, '\0');
    uint32_t state = seed;
    for (size_t i = 0; i < size; ++i) {
        state = state * 1664525u + 1013904223u;
        data[i] = static_cast<char>((state >> 16) & 0xFF);
    }
    return data;
}

bool ReadAll(const nbase::PathString& path, std::string* data) {
    return nbase::ReadFileToString(path, *data);
}

void TestWriteRead() {
    const std::string data = MakePattern(1024 * 1024 + 37, 3);
    const nbase::PathString path = Work(L"stream.bin");

    nbase::FileHandle out;
    CheckError("open write", out.Open(path, nbase::FileOpenMode::kWrite),
               out.LastError());
    Check("is open", out.IsOpen());
    CheckError("write all", out.WriteAll(data.data(), data.size()),
               out.LastError());

    int64_t position = -1;
    CheckError("tell after write", out.Tell(&position), out.LastError());
    Check("tell after write value",
          position == static_cast<int64_t>(data.size()));
    CheckError("flush", out.Flush(), out.LastError());
    CheckError("close write", out.Close(), out.LastError());
    Check("closed after close", !out.IsOpen());

    std::string content;
    Check("read file size", ReadAll(path, &content));
    Check("file content", content == data);
    Check("file size", nbase::GetFileSize(path) ==
                           static_cast<int64_t>(data.size()));

    nbase::FileHandle in;
    CheckError("open read", in.Open(path, nbase::FileOpenMode::kRead),
               in.LastError());
    std::vector<char> head(7, 0);
    size_t read = 0;
    CheckError("read head", in.Read(head.data(), head.size(), &read),
               in.LastError());
    Check("read head count", read == head.size());
    Check("read head content", std::string(head.data(), head.size()) ==
                                   data.substr(0, head.size()));
    CheckError("tell after read", in.Tell(&position), in.LastError());
    Check("tell after read value", position == static_cast<int64_t>(head.size()));

    std::string rest(data.size() - head.size(), '\0');
    CheckError("read rest", in.Read(&rest[0], rest.size(), &read),
               in.LastError());
    Check("read rest count", read == rest.size());
    Check("read rest content", rest == data.substr(head.size()));

    char eof_byte = 0;
    CheckError("read eof", in.Read(&eof_byte, 1, &read), in.LastError());
    Check("read eof count", read == 0);

    CheckError("seek begin", in.Seek(0, nbase::FileSeekOrigin::kBegin),
               in.LastError());
    CheckError("seek end", in.Seek(-5, nbase::FileSeekOrigin::kEnd),
               in.LastError());
    CheckError("tell at end", in.Tell(&position), in.LastError());
    Check("tell at end value",
          position == static_cast<int64_t>(data.size()) - 5);
    char tail[5] = {};
    CheckError("read tail", in.Read(tail, sizeof(tail), &read), in.LastError());
    Check("read tail count", read == sizeof(tail));
    Check("read tail content",
          std::string(tail, sizeof(tail)) == data.substr(data.size() - 5));

    CheckError("close read", in.Close(), in.LastError());
    Check("read after close", !in.Read(&eof_byte, 1, &read));
    Check("read after close error", !in.LastError().empty());
    Check("tell after close", !in.Tell(&position));
    Check("flush after close", !in.Flush());
}

void TestReadWrite() {
    const nbase::PathString path = Work(L"rw.txt");
    {
        nbase::FileHandle file;
        Check("rw create", file.Open(path, nbase::FileOpenMode::kWrite));
        Check("rw create content",
              file.WriteAll("0123456789", 10) && file.Close());
    }

    nbase::FileHandle file;
    Check("rw open", file.Open(path, nbase::FileOpenMode::kReadWrite));
    Check("rw seek", file.Seek(3, nbase::FileSeekOrigin::kBegin));
    char buffer[2] = {};
    size_t read = 0;
    Check("rw read", file.Read(buffer, sizeof(buffer), &read) &&
                         read == sizeof(buffer) &&
                         std::string(buffer, sizeof(buffer)) == "34");
    Check("rw seek write", file.Seek(3, nbase::FileSeekOrigin::kBegin));
    Check("rw write", file.WriteAll("XYZ", 3));
    Check("rw close", file.Close());

    std::string content;
    Check("rw read back", ReadAll(path, &content));
    Check("rw content", content == "012XYZ6789");

    nbase::FileHandle short_read;
    Check("short read open",
          short_read.Open(path, nbase::FileOpenMode::kRead));
    char oversized[100] = {};
    size_t short_count = 0;
    Check("short read", short_read.Read(oversized, sizeof(oversized),
                                        &short_count) &&
                            short_count == 10);
    Check("short read close", short_read.Close());

    nbase::FileHandle missing;
    Check("rw missing", !missing.Open(Work(L"missing.bin"),
                                      nbase::FileOpenMode::kReadWrite));
    Check("rw missing error", !missing.LastError().empty());
}

void TestCreateTruncate() {
    const nbase::PathString path = Work(L"truncate.txt");
    {
        nbase::FileHandle file;
        Check("truncate initial",
              file.Open(path, nbase::FileOpenMode::kWrite) &&
                  file.WriteAll("old-content", 11) && file.Close());
    }
    {
        nbase::FileHandle file;
        Check("truncate open",
              file.Open(path, nbase::FileOpenMode::kReadWriteCreate));
        Check("truncate write", file.WriteAll("new", 3) && file.Close());
    }
    std::string content;
    Check("truncate read", ReadAll(path, &content));
    Check("truncate content", content == "new");
}

void TestAppend() {
    const nbase::PathString path = Work(L"append.txt");
    {
        nbase::FileHandle file;
        Check("append create",
              file.Open(path, nbase::FileOpenMode::kWrite) &&
                  file.WriteAll("a", 1) && file.Close());
    }
    {
        nbase::FileHandle file;
        Check("append open", file.Open(path, nbase::FileOpenMode::kAppend));
        int64_t position = -1;
        Check("append tell", file.Tell(&position) && position == 1);
        Check("append write", file.WriteAll("b", 1) && file.Close());
    }
    {
        nbase::FileHandle file;
        Check("append open 2", file.Open(path, nbase::FileOpenMode::kAppend));
        Check("append write 2", file.WriteAll("c", 1) && file.Close());
    }
    std::string content;
    Check("append read", ReadAll(path, &content));
    Check("append content", content == "abc");

    nbase::FileHandle file;
    Check("append open read check",
          file.Open(path, nbase::FileOpenMode::kAppend));
    char buffer = 0;
    Check("append cannot read", !file.Read(&buffer, 1));
    Check("append close", file.Close());
}

void TestErrors() {
    nbase::FileHandle file;
    Check("missing open", !file.Open(Work(L"no-such-file.bin"),
                                     nbase::FileOpenMode::kRead));
    Check("missing error", !file.LastError().empty());
    Check("missing is closed", !file.IsOpen());
    Check("missing close", file.Close());

    Check("empty path", !file.Open(nbase::PathString(),
                                   nbase::FileOpenMode::kRead));

    Check("invalid mode", !file.Open(Work(L"invalid.bin"),
                                     static_cast<nbase::FileOpenMode>(99)));

    Check("open read", file.Open(Work(L"stream.bin"),
                                 nbase::FileOpenMode::kRead));
    Check("open twice fails",
          !file.Open(Work(L"stream.bin"), nbase::FileOpenMode::kRead));
    Check("open twice error", !file.LastError().empty());

    char byte = 0;
    Check("write on read fails", !file.Write(&byte, 1));
    Check("write on read error", !file.LastError().empty());

    Check("read null buffer", !file.Read(nullptr, 1));
    Check("read null buffer error", !file.LastError().empty());
    Check("read zero null ok", file.Read(nullptr, 0));

    int64_t position = 0;
    Check("tell null", !file.Tell(nullptr));
    Check("seek invalid origin",
          !file.Seek(0, static_cast<nbase::FileSeekOrigin>(99)));
    Check("seek negative", !file.Seek(-1, nbase::FileSeekOrigin::kBegin));
    Check("flush on read", file.Flush());

    Check("read success clears error",
          file.Seek(0, nbase::FileSeekOrigin::kBegin) &&
              file.Read(&byte, 1) && file.LastError().empty());
    Check("close", file.Close());

    Check("write after close", !file.Write(&byte, 1));
    Check("seek after close", !file.Seek(0, nbase::FileSeekOrigin::kBegin));
    Check("tell after close", !file.Tell(&position));

    nbase::FileHandle write_only;
    Check("write only open",
          write_only.Open(Work(L"write_only.bin"),
                          nbase::FileOpenMode::kWrite));
    Check("read on write only", !write_only.Read(&byte, 1));
    Check("write null buffer", !write_only.Write(nullptr, 1));
    Check("write zero null ok", write_only.Write(nullptr, 0));
    Check("write only close", write_only.Close());
}

void TestMove() {
    const nbase::PathString first = Work(L"move_first.bin");
    const nbase::PathString second = Work(L"move_second.bin");

    {
        nbase::FileHandle raii;
        Check("raii open", raii.Open(Work(L"raii.txt"),
                                     nbase::FileOpenMode::kWrite));
        Check("raii write", raii.WriteAll("raii", 4));
    }
    std::string raii_content;
    Check("raii destructor close", ReadAll(Work(L"raii.txt"), &raii_content) &&
                                        raii_content == "raii");

    nbase::FileHandle a;
    Check("move a open", a.Open(first, nbase::FileOpenMode::kWrite));
    Check("move a write", a.WriteAll("A", 1));

    nbase::FileHandle b(std::move(a));
    Check("move source closed", !a.IsOpen());
    Check("move target open", b.IsOpen());
    Check("move target write", b.WriteAll("1", 1) && b.Close());

    nbase::FileHandle c;
    Check("move c open", c.Open(second, nbase::FileOpenMode::kWrite));
    Check("move c write", c.WriteAll("B", 1));

    a = std::move(c);
    Check("move assign source closed", !c.IsOpen());
    Check("move assign target open", a.IsOpen());
    Check("move assign write", a.WriteAll("2", 1) && a.Close());

    std::string first_content;
    std::string second_content;
    Check("move first read", ReadAll(first, &first_content));
    Check("move second read", ReadAll(second, &second_content));
    Check("move first content", first_content == "A1");
    Check("move second content", second_content == "B2");
}

void TestLargeAndUnicode() {
    const std::string data = MakePattern(8 * 1024 * 1024 + 123, 17);
    const nbase::PathString path = Work(L"中文大文件.bin");

    nbase::FileHandle out;
    CheckError("large open", out.Open(path, nbase::FileOpenMode::kWrite),
               out.LastError());
    bool write_ok = true;
    size_t offset = 0;
    while (offset < data.size()) {
        const size_t chunk = std::min<size_t>(64 * 1024, data.size() - offset);
        if (!out.WriteAll(data.data() + offset, chunk)) {
            write_ok = false;
            break;
        }
        offset += chunk;
    }
    CheckError("large write", write_ok, out.LastError());
    Check("large close", out.Close());

    nbase::FileHandle in;
    CheckError("large open read", in.Open(path, nbase::FileOpenMode::kRead),
               in.LastError());
    std::string read_back;
    read_back.reserve(data.size());
    char buffer[10000];
    size_t read = 0;
    bool read_ok = true;
    while (true) {
        if (!in.Read(buffer, sizeof(buffer), &read)) {
            read_ok = false;
            break;
        }
        if (read == 0) {
            break;
        }
        read_back.append(buffer, read);
    }
    CheckError("large read", read_ok, in.LastError());
    Check("large close read", in.Close());
    Check("large size", read_back.size() == data.size());
    Check("large content", read_back == data);
}

}  // namespace

int main() {
    nbase::CreateDirectory(WorkDir());

    TestWriteRead();
    TestReadWrite();
    TestCreateTruncate();
    TestAppend();
    TestErrors();
    TestMove();
    TestLargeAndUnicode();

    if (g_failures == 0) {
        std::printf("ALL FILE HANDLE TESTS PASSED\n");
        return 0;
    }
    std::printf("%d FILE HANDLE TEST(S) FAILED\n", g_failures);
    return 1;
}

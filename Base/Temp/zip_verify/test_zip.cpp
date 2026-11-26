// zip_util 验证程序：覆盖文件 / 内存来源、单个 / 多个解压、密码、查找、
// 密码重写、路径穿越防护与异常路径。该文件只用于本地验证，不参与 base 工程编译。

#include "base/util/zip_util.h"

#include "base/file/file_util.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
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
    return L"zip_verify_work";
}

nbase::PathString Work(const wchar_t* name) {
    nbase::PathString path = WorkDir();
    path.push_back(L'\\');
    path += name;
    return path;
}

std::string MakeText() {
    std::string text;
    for (int i = 0; i < 200; ++i) {
        text += "hello zip 你好\n";
    }
    return text;
}

std::string MakeRandom(size_t size, uint32_t seed) {
    std::string data(size, '\0');
    uint32_t state = seed;
    for (size_t i = 0; i < size; ++i) {
        state = state * 1664525u + 1013904223u;
        data[i] = static_cast<char>((state >> 16) & 0xFF);
    }
    return data;
}

bool WriteBinary(const nbase::PathString& path, const std::string& data) {
    return nbase::WriteFile(path, data) == static_cast<int>(data.size());
}

bool ReadBinary(const nbase::PathString& path, std::string* data) {
    return nbase::ReadFileToString(path, *data);
}

bool Contains(const std::vector<std::string>& names, const std::string& name) {
    for (const std::string& item : names) {
        if (item == name) {
            return true;
        }
    }
    return false;
}

uint16_t ReadU16(const std::string& data, size_t offset) {
    return static_cast<uint16_t>(
        static_cast<unsigned char>(data[offset]) |
        (static_cast<uint16_t>(static_cast<unsigned char>(data[offset + 1]))
         << 8));
}

uint32_t ReadU32(const std::string& data, size_t offset) {
    return static_cast<uint32_t>(static_cast<unsigned char>(data[offset])) |
           (static_cast<uint32_t>(
                static_cast<unsigned char>(data[offset + 1]))
            << 8) |
           (static_cast<uint32_t>(
                static_cast<unsigned char>(data[offset + 2]))
            << 16) |
           (static_cast<uint32_t>(
                static_cast<unsigned char>(data[offset + 3]))
            << 24);
}

const nbase::ZipMemoryEntry* FindMemoryEntry(
    const std::vector<nbase::ZipMemoryEntry>& entries,
    const std::string& name) {
    for (const nbase::ZipMemoryEntry& entry : entries) {
        if (entry.name == name) {
            return &entry;
        }
    }
    return nullptr;
}

void TestFileArchive() {
    const std::string text = MakeText();
    const std::string binary = MakeRandom(1024 * 1024, 7);
    Check("write a.txt", WriteBinary(Work(L"a.txt"), text));
    Check("write b.bin", WriteBinary(Work(L"b.bin"), binary));
    Check("write empty.bin", WriteBinary(Work(L"empty.bin"), std::string()));

    nbase::ZipOptions options;
    options.compression = nbase::ZipCompression::kDeflate;
    options.level = 6;
    options.comment = u8"文件归档注释";

    std::string error;
    const std::vector<nbase::PathString> files = {
        Work(L"a.txt"), Work(L"b.bin"), Work(L"empty.bin")};
    CheckError("compress files",
               nbase::ZipCompressFiles(files, Work(L"plain.zip"), options,
                                       &error),
               error);

    nbase::ZipReader reader;
    CheckError("open plain.zip", reader.OpenFile(Work(L"plain.zip")), reader.LastError());

    std::vector<nbase::ZipEntryInfo> entries;
    Check("entries plain.zip", reader.GetEntries(entries));
    Check("plain entry count", entries.size() == 3);
    std::vector<std::string> names;
    for (const auto& entry : entries) {
        names.push_back(entry.name);
    }
    Check("plain a.txt present", Contains(names, "a.txt"));
    Check("plain b.bin present", Contains(names, "b.bin"));
    Check("plain empty.bin present", Contains(names, "empty.bin"));

    std::string comment;
    Check("comment", reader.GetComment(comment) &&
                         comment == u8"文件归档注释");

    std::string extracted;
    CheckError("extract a.txt", reader.ExtractToMemory("a.txt", extracted),
               reader.LastError());
    Check("a.txt content", extracted == text);
    CheckError("extract b.bin", reader.ExtractToMemory("b.bin", extracted),
               reader.LastError());
    Check("b.bin content", extracted == binary);
    CheckError("extract empty.bin",
               reader.ExtractToMemory("empty.bin", extracted),
               reader.LastError());
    Check("empty content", extracted.empty());

    std::vector<nbase::ZipMemoryEntry> all;
    CheckError("extract all memory", reader.ExtractAllToMemory(all),
               reader.LastError());
    Check("extract all count", all.size() == 3);
    const nbase::ZipMemoryEntry* all_a = FindMemoryEntry(all, "a.txt");
    Check("extract all a.txt", all_a != nullptr && all_a->data == text);

    CheckError("extract single to file",
               reader.ExtractToFile("b.bin", Work(L"b_out.bin"), true),
               reader.LastError());
    std::string extracted_file;
    Check("read extracted b.bin",
          ReadBinary(Work(L"b_out.bin"), &extracted_file) &&
              extracted_file == binary);
    CheckError("extract again no overwrite",
               !reader.ExtractToFile("b.bin", Work(L"b_out.bin"), false),
               reader.LastError());

    CheckError("extract all to dir",
               reader.ExtractToDirectory(Work(L"plain_dir"), true),
               reader.LastError());
    std::string dir_a;
    Check("plain_dir a.txt",
          ReadBinary(Work(L"plain_dir\\a.txt"), &dir_a) && dir_a == text);

    nbase::ZipEntryInfo info;
    Check("find a.txt", reader.FindEntry("a.txt", &info));
    Check("find a.txt size", info.uncompressed_size == text.size());
    Check("find missing", !reader.FindEntry("missing.txt", &info));
    Check("find missing error", !reader.LastError().empty());

    // 同一个 reader 可以重新打开。
    reader.Close();
    Check("reopen plain.zip", reader.OpenFile(Work(L"plain.zip")));
    Check("reopen entries", reader.GetEntries(entries) && entries.size() == 3);

    // 中文归档路径（验证 minizip-ng 经由 FileHandle 的宽字符路径）。
    CheckError("compress unicode archive path",
               nbase::ZipCompressFiles({Work(L"a.txt")},
                                       Work(L"中文归档.zip"), options, &error),
               error);
    nbase::ZipReader unicode_reader;
    Check("open unicode archive path",
          unicode_reader.OpenFile(Work(L"中文归档.zip")));
    std::string unicode_text;
    CheckError("extract unicode archive path",
               unicode_reader.ExtractToMemory("a.txt", unicode_text),
               unicode_reader.LastError());
    Check("unicode archive path content", unicode_text == text);
}

void TestMemoryArchive() {
    const std::string text = u8"内存压缩 你好\n";
    const std::string binary = MakeRandom(256 * 1024, 11);
    const std::vector<nbase::ZipMemoryEntry> input = {
        {u8"目录/一.txt", text},
        {u8"目录/two.bin", binary},
        {u8"empty.txt", std::string()},
    };

    nbase::ZipOptions options;
    options.compression = nbase::ZipCompression::kStore;
    options.comment = u8"内存归档";
    std::string zip_data;
    std::string error;
    CheckError("compress memory to memory",
               nbase::ZipCompressMemoryToMemory(input, zip_data, options,
                                                &error),
               error);
    Check("memory zip not empty", !zip_data.empty());

    nbase::ZipReader reader;
    CheckError("open memory zip", reader.OpenMemory(zip_data), reader.LastError());
    std::vector<nbase::ZipEntryInfo> entries;
    Check("memory entries", reader.GetEntries(entries));
    Check("memory entry count", entries.size() == 3);
    for (const auto& entry : entries) {
        Check("store method", entry.compression_method == 0);
    }

    std::string comment;
    Check("memory comment",
          reader.GetComment(comment) && comment == u8"内存归档");

    std::string extracted;
    CheckError("memory extract single",
               reader.ExtractToMemory(u8"目录/一.txt", extracted),
               reader.LastError());
    Check("memory single content", extracted == text);

    const std::vector<std::string> names = {u8"目录/two.bin", u8"目录/一.txt"};
    std::vector<nbase::ZipMemoryEntry> selected;
    CheckError("memory extract multiple",
               reader.ExtractToMemory(names, selected), reader.LastError());
    Check("memory multiple count", selected.size() == 2);
    const nbase::ZipMemoryEntry* selected_bin =
        FindMemoryEntry(selected, u8"目录/two.bin");
    Check("memory multiple content", selected_bin != nullptr &&
                                          selected_bin->data == binary);

    CheckError("memory extract all to dir",
               reader.ExtractToDirectory(Work(L"memory_dir"), true),
               reader.LastError());
    std::string dir_text;
    Check("memory_dir text",
          ReadBinary(Work(L"memory_dir\\目录\\一.txt"), &dir_text) &&
              dir_text == text);

    // 文件 -> 内存；内存 -> 文件。
    std::string file_zip;
    CheckError("compress files to memory",
               nbase::ZipCompressFilesToMemory({Work(L"a.txt")}, file_zip,
                                               nbase::ZipOptions(), &error),
               error);
    nbase::ZipReader file_reader;
    Check("open files-to-memory", file_reader.OpenMemory(file_zip));
    std::string file_text;
    Check("extract files-to-memory",
          file_reader.ExtractToMemory("a.txt", file_text) && file_text == MakeText());

    CheckError("compress memory to file",
               nbase::ZipCompressMemory(input, Work(L"memory.zip"),
                                        nbase::ZipOptions(), &error),
               error);
    nbase::ZipReader memory_file_reader;
    Check("open memory.zip", memory_file_reader.OpenFile(Work(L"memory.zip")));
    Check("memory.zip entry count",
          memory_file_reader.GetEntries(entries) && entries.size() == 3);
}

void TestAes() {
    const std::string text = u8"WinZip AES 内容\n";
    const std::string binary = MakeRandom(8192, 31);
    const std::vector<nbase::ZipMemoryEntry> input = {
        {u8"aes/one.txt", text},
        {u8"aes/two.bin", binary},
        {u8"aes/empty.txt", std::string()},
    };

    struct StrengthCase {
        nbase::ZipAesStrength strength;
        const wchar_t* name;
        const char* password;
    };
    const StrengthCase cases[] = {
        {nbase::ZipAesStrength::kAes128, L"aes_128.zip", "aes-128-pass"},
        {nbase::ZipAesStrength::kAes192, L"aes_192.zip", "aes-192-pass"},
        {nbase::ZipAesStrength::kAes256, L"aes_256.zip", "aes-256-pass"},
    };

    for (const StrengthCase& item : cases) {
        nbase::ZipOptions options;
        options.password = item.password;
        options.encryption = nbase::ZipEncryption::kWinZipAes;
        options.aes_strength = item.strength;
        std::string zip_data;
        std::string error;
        CheckError("aes compress memory",
                   nbase::ZipCompressMemoryToMemory(input, zip_data, options,
                                                    &error),
                   error);
        CheckError("aes save file",
                   nbase::ZipCompressMemory(input, Work(item.name), options,
                                            &error),
                   error);

        nbase::ZipReader reader;
        Check("aes open memory", reader.OpenMemory(zip_data));
        std::vector<nbase::ZipEntryInfo> entries;
        Check("aes entries", reader.GetEntries(entries));
        Check("aes entry count", entries.size() == 3);
        for (const auto& entry : entries) {
            Check("aes entry encrypted", entry.is_encrypted);
            Check("aes entry is aes", entry.is_aes);
            Check("aes entry strength",
                  entry.aes_strength ==
                      static_cast<uint8_t>(item.strength));
            Check("aes entry version", entry.aes_version == 1);
            Check("aes entry method", entry.compression_method == 8);
        }

        std::string extracted;
        Check("aes no password", !reader.ExtractToMemory(u8"aes/one.txt",
                                                          extracted));
        reader.SetPassword("wrong");
        Check("aes wrong password",
              !reader.ExtractToMemory(u8"aes/one.txt", extracted));
        Check("aes wrong password empty",
              !reader.ExtractToMemory(u8"aes/empty.txt", extracted));
        reader.SetPassword(item.password);
        CheckError("aes correct password",
                   reader.ExtractToMemory(u8"aes/one.txt", extracted),
                   reader.LastError());
        Check("aes text", extracted == text);
        CheckError("aes empty",
                   reader.ExtractToMemory(u8"aes/empty.txt", extracted),
                   reader.LastError());
        Check("aes empty content", extracted.empty());
        CheckError("aes binary",
                   reader.ExtractToMemory(u8"aes/two.bin", extracted),
                   reader.LastError());
        Check("aes binary content", extracted == binary);

        // AES + store.
        if (item.strength == nbase::ZipAesStrength::kAes256) {
            nbase::ZipOptions store_options = options;
            store_options.compression = nbase::ZipCompression::kStore;
            std::string store_data;
            CheckError("aes store compress",
                       nbase::ZipCompressMemoryToMemory(input, store_data,
                                                        store_options, &error),
                       error);
            nbase::ZipReader store_reader;
            Check("aes store open", store_reader.OpenMemory(store_data));
            Check("aes store entries", store_reader.GetEntries(entries));
            for (const auto& entry : entries) {
                Check("aes store method", entry.compression_method == 0);
            }
            store_reader.SetPassword(item.password);
            Check("aes store extract",
                  store_reader.ExtractToMemory(u8"aes/two.bin", extracted) &&
                      extracted == binary);
        }
    }

    // 对 AES 归档换密码：保持 AES-256，再取消密码。
    const nbase::PathString aes_path = Work(L"aes_256.zip");
    std::string before;
    Check("aes read before", ReadBinary(aes_path, &before));
    std::string error;
    CheckError("aes change password",
               nbase::ZipChangePassword(aes_path, "aes-256-pass",
                                        "aes-new-pass", &error),
               error);
    nbase::ZipReader changed;
    Check("aes changed open", changed.OpenFile(aes_path));
    std::vector<nbase::ZipEntryInfo> entries;
    Check("aes changed entries", changed.GetEntries(entries));
    for (const auto& entry : entries) {
        Check("aes changed still aes", entry.is_aes);
        Check("aes changed strength",
              entry.aes_strength ==
                  static_cast<uint8_t>(nbase::ZipAesStrength::kAes256));
    }
    std::string extracted;
    changed.SetPassword("aes-256-pass");
    Check("aes old password fails",
          !changed.ExtractToMemory(u8"aes/one.txt", extracted));
    changed.SetPassword("aes-new-pass");
    CheckError("aes new password works",
               changed.ExtractToMemory(u8"aes/one.txt", extracted),
               changed.LastError());
    Check("aes new password content", extracted == text);
    changed.Close();  // 密码重写需要先关闭 reader。

    std::string after_failed;
    Check("aes read after change", ReadBinary(aes_path, &after_failed));
    CheckError("aes wrong old password",
               !nbase::ZipChangePassword(aes_path, "bad-old", "x", &error),
               error);
    std::string unchanged;
    Check("aes failed rewrite leaves file",
          ReadBinary(aes_path, &unchanged) && unchanged == after_failed);

    CheckError("aes remove password",
               nbase::ZipChangePassword(aes_path, "aes-new-pass", "", &error),
               error);
    nbase::ZipReader opened;
    Check("aes removed open", opened.OpenFile(aes_path));
    Check("aes removed entries", opened.GetEntries(entries));
    for (const auto& entry : entries) {
        Check("aes removed unencrypted", !entry.is_encrypted &&
                                              !entry.is_aes);
    }
    CheckError("aes removed extract",
               opened.ExtractToMemory(u8"aes/one.txt", extracted),
               opened.LastError());
    Check("aes removed content", extracted == text);

    // 文件来源 + AES。
    nbase::ZipOptions file_options;
    file_options.password = "file-aes-pass";
    file_options.encryption = nbase::ZipEncryption::kWinZipAes;
    file_options.aes_strength = nbase::ZipAesStrength::kAes128;
    CheckError("aes compress files",
               nbase::ZipCompressFiles({Work(L"a.txt")},
                                       Work(L"aes_file.zip"), file_options,
                                       &error),
               error);
    nbase::ZipReader file_reader;
    Check("aes file open", file_reader.OpenFile(Work(L"aes_file.zip")));
    file_reader.SetPassword("file-aes-pass");
    CheckError("aes file extract",
               file_reader.ExtractToMemory("a.txt", extracted),
               file_reader.LastError());
    Check("aes file content", extracted == MakeText());
}

void TestPassword() {
    const std::string text = u8"密码内容 password\n";
    const std::vector<nbase::ZipMemoryEntry> input = {
        {u8"secret/one.txt", text},
        {u8"secret/two.bin", MakeRandom(4096, 21)},
        {u8"secret/empty.txt", std::string()},
    };

    nbase::ZipOptions options;
    options.password = "p@ss-密码";
    std::string zip_data;
    std::string error;
    CheckError("compress with password",
               nbase::ZipCompressMemoryToMemory(input, zip_data, options,
                                                &error),
               error);

    nbase::ZipReader reader;
    CheckError("open password zip", reader.OpenMemory(zip_data), reader.LastError());
    std::vector<nbase::ZipEntryInfo> entries;
    Check("password entries", reader.GetEntries(entries));
    for (const auto& entry : entries) {
        Check("password entry encrypted", entry.is_encrypted);
    }

    std::string extracted;
    error.clear();
    CheckError("password required",
               !reader.ExtractToMemory(u8"secret/one.txt", extracted),
               reader.LastError());
    Check("password required error", !reader.LastError().empty());

    reader.SetPassword("wrong");
    CheckError("wrong password",
               !reader.ExtractToMemory(u8"secret/one.txt", extracted),
               reader.LastError());
    CheckError("wrong password empty entry",
               !reader.ExtractToMemory(u8"secret/empty.txt", extracted),
               reader.LastError());

    reader.SetPassword("p@ss-密码");
    CheckError("correct password",
               reader.ExtractToMemory(u8"secret/one.txt", extracted),
               reader.LastError());
    Check("correct password content", extracted == text);
    CheckError("correct password empty entry",
               reader.ExtractToMemory(u8"secret/empty.txt", extracted),
               reader.LastError());
    Check("correct password empty content", extracted.empty());

    std::vector<nbase::ZipMemoryEntry> all;
    CheckError("all with password", reader.ExtractAllToMemory(all),
               reader.LastError());
    Check("all with password count", all.size() == 3);

    // 文件密码。
    nbase::ZipOptions file_options;
    file_options.password = "file-pass";
    CheckError("compress file with password",
               nbase::ZipCompressFiles({Work(L"a.txt")}, Work(L"pw_file.zip"),
                                       file_options, &error),
               error);
    nbase::ZipReader file_reader;
    Check("open pw_file.zip", file_reader.OpenFile(Work(L"pw_file.zip")));
    file_reader.SetPassword("file-pass");
    CheckError("extract pw_file", file_reader.ExtractToMemory("a.txt", extracted),
               file_reader.LastError());
    Check("pw_file content", extracted == MakeText());

    // 密码重写：无密码 -> 有密码 -> 换密码 -> 取消密码。
    const nbase::PathString path = Work(L"plain.zip");
    std::string before;
    Check("read plain bytes", ReadBinary(path, &before));

    CheckError("set password", nbase::ZipChangePassword(path, "", "newpass",
                                                       &error),
               error);
    nbase::ZipReader changed;
    Check("open changed zip", changed.OpenFile(path));
    Check("changed entries", changed.GetEntries(entries));
    for (const auto& entry : entries) {
        Check("changed entry encrypted", entry.is_encrypted);
    }
    Check("changed no password fails",
          !changed.ExtractToMemory("a.txt", extracted));
    changed.SetPassword("wrong");
    CheckError("changed wrong password empty entry",
               !changed.ExtractToMemory("empty.bin", extracted),
               changed.LastError());
    changed.SetPassword("newpass");
    CheckError("changed correct password",
               changed.ExtractToMemory("a.txt", extracted),
               changed.LastError());
    Check("changed content", extracted == MakeText());
    CheckError("changed empty entry",
               changed.ExtractToMemory("empty.bin", extracted),
               changed.LastError());
    Check("changed empty content", extracted.empty());
    std::string comment;
    Check("changed comment preserved",
          changed.GetComment(comment) && comment == u8"文件归档注释");
    changed.Close();  // 密码重写会替换文件，必须先关闭其它 reader。

    std::string after_wrong;
    Check("read changed bytes", ReadBinary(path, &after_wrong));
    error.clear();
    CheckError("wrong old password",
               !nbase::ZipChangePassword(path, "wrong", "another", &error),
               error);
    std::string after_failed;
    Check("failed rewrite leaves file",
          ReadBinary(path, &after_failed) && after_failed == after_wrong);

    CheckError("change password",
               nbase::ZipChangePassword(path, "newpass", "second", &error),
               error);
    changed.Close();
    Check("open after change", changed.OpenFile(path));
    changed.SetPassword("newpass");
    Check("old password fails", !changed.ExtractToMemory("a.txt", extracted));
    changed.SetPassword("second");
    CheckError("new password works",
               changed.ExtractToMemory("a.txt", extracted),
               changed.LastError());
    Check("new password content", extracted == MakeText());
    changed.Close();

    CheckError("remove password",
               nbase::ZipChangePassword(path, "second", "", &error), error);
    changed.Close();
    Check("open after remove", changed.OpenFile(path));
    Check("removed entries", changed.GetEntries(entries));
    for (const auto& entry : entries) {
        Check("removed entry unencrypted", !entry.is_encrypted);
    }
    CheckError("removed no password works",
               changed.ExtractToMemory("a.txt", extracted),
               changed.LastError());
    Check("removed content", extracted == MakeText());

    // store 方式在密码重写后应保留。
    nbase::ZipOptions store_options;
    store_options.compression = nbase::ZipCompression::kStore;
    CheckError("compress store",
               nbase::ZipCompressFiles({Work(L"a.txt")}, Work(L"store.zip"),
                                       store_options, &error),
               error);
    CheckError("store set password",
               nbase::ZipChangePassword(Work(L"store.zip"), "", "store-pass",
                                        &error),
               error);
    nbase::ZipReader store_reader;
    Check("open store.zip", store_reader.OpenFile(Work(L"store.zip")));
    Check("store entries", store_reader.GetEntries(entries));
    Check("store method preserved", entries.size() == 1 &&
                                        entries[0].compression_method == 0);
    store_reader.SetPassword("store-pass");
    Check("store encrypted content",
          store_reader.ExtractToMemory("a.txt", extracted) &&
              extracted == MakeText());
}

void TestDirectoryFixtures() {
    // 由 Python 生成的恶意 / 外部归档。
    nbase::ZipReader reader;
    std::string error;

    Check("open slip.zip", reader.OpenFile(Work(L"slip.zip")));
    CheckError("slip extraction rejected",
               !reader.ExtractToDirectory(Work(L"slip_out"), true),
               reader.LastError());
    Check("slip did not write escape",
          !nbase::FilePathIsExist(Work(L"escape.txt"), false));
    Check("slip did not write safe",
          !nbase::FilePathIsExist(Work(L"slip_out\\safe.txt"), false));

    Check("open reserved.zip", reader.OpenFile(Work(L"reserved.zip")));
    CheckError("reserved extraction rejected",
               !reader.ExtractToDirectory(Work(L"reserved_out"), true),
               reader.LastError());

    Check("open ads.zip", reader.OpenFile(Work(L"ads.zip")));
    CheckError("ADS extraction rejected",
               !reader.ExtractToDirectory(Work(L"ads_out"), true),
               reader.LastError());
    Check("ADS did not write file",
          !nbase::FilePathIsExist(Work(L"ads_out\\ads.txt"), false));

    Check("open external.zip", reader.OpenFile(Work(L"external.zip")));
    std::vector<nbase::ZipEntryInfo> entries;
    Check("external entries", reader.GetEntries(entries));
    Check("external entry count", entries.size() >= 4);
    bool entry_comment_found = false;
    for (const auto& entry : entries) {
        if (entry.name == u8"dir/ü.txt") {
            entry_comment_found = entry.comment == u8"条目注释";
        }
    }
    Check("external entry comment", entry_comment_found);
    std::string comment;
    Check("external comment", reader.GetComment(comment) && !comment.empty());
    CheckError("external extract",
               reader.ExtractToDirectory(Work(L"external_out"), true),
               reader.LastError());
    std::string external_text;
    Check("external utf8 file",
          ReadBinary(Work(L"external_out\\dir\\ü.txt"), &external_text) &&
              external_text == u8"外部 UTF-8 文件\n");

    const std::vector<std::string> selected = {u8"dir/ü.txt",
                                               u8"dir/sub/hello.txt"};
    CheckError("external selected extract",
               reader.ExtractToDirectory(selected, Work(L"external_selected"),
                                         true),
               reader.LastError());
    std::string selected_text;
    Check("external selected file",
          ReadBinary(Work(L"external_selected\\dir\\sub\\hello.txt"),
                     &selected_text) &&
              selected_text == "hello\n");
    Check("external selected skipped",
          !nbase::FilePathIsExist(
              Work(L"external_selected\\dir\\sub\\other.txt"), false));

    // 带目录条目 / 条目注释的归档重设密码。
    std::string nested;
    std::string external_bytes;
    Check("read external bytes",
          ReadBinary(Work(L"external.zip"), &external_bytes));
    Check("copy external",
          WriteBinary(Work(L"external_pw.zip"), external_bytes));
    CheckError("external set password",
               nbase::ZipChangePassword(Work(L"external_pw.zip"), "",
                                        "external-new", &error),
               error);
    Check("open external_pw", reader.OpenFile(Work(L"external_pw.zip")));
    Check("external_pw entries", reader.GetEntries(entries));
    bool external_pw_ok = true;
    for (const auto& entry : entries) {
        if (entry.is_directory && entry.is_encrypted) {
            external_pw_ok = false;
        }
        if (!entry.is_directory && !entry.is_encrypted) {
            external_pw_ok = false;
        }
    }
    Check("external_pw encryption layout", external_pw_ok);
    Check("external_pw comment",
          reader.GetComment(comment) && comment == u8"外部归档注释");
    reader.SetPassword("external-new");
    CheckError("external_pw extract",
               reader.ExtractToDirectory(Work(L"external_pw_out"), true),
               reader.LastError());
    Check("external_pw nested",
          ReadBinary(Work(L"external_pw_out\\dir\\sub\\hello.txt"),
                     &nested) &&
              nested == "hello\n");

    Check("open longname.zip", reader.OpenFile(Work(L"longname.zip")));
    std::string longname(300, 'x');
    longname += ".txt";
    nbase::ZipEntryInfo long_info;
    Check("find long name", reader.FindEntry(longname, &long_info));
    std::string long_data;
    CheckError("extract long name",
               reader.ExtractToMemory(longname, long_data),
               reader.LastError());
    Check("long name content", long_data == "long name content\n");

    Check("open badcrc.zip", reader.OpenFile(Work(L"badcrc.zip")));
    CheckError("bad crc rejected",
               !reader.ExtractToMemory("data.bin", long_data),
               reader.LastError());

    Check("open empty.zip", reader.OpenFile(Work(L"empty.zip")));
    Check("empty entries", reader.GetEntries(entries) && entries.empty());
    std::vector<nbase::ZipMemoryEntry> empty_entries;
    Check("empty extract all",
          reader.ExtractAllToMemory(empty_entries) && empty_entries.empty());
    CheckError("empty extract dir",
               reader.ExtractToDirectory(Work(L"empty_out"), true),
               reader.LastError());

    std::string empty_bytes;
    Check("read empty bytes", ReadBinary(Work(L"empty.zip"), &empty_bytes));
    Check("copy empty", WriteBinary(Work(L"empty_pw.zip"), empty_bytes));
    CheckError("empty rewrite",
               nbase::ZipChangePassword(Work(L"empty_pw.zip"), "", "empty-pass",
                                        &error),
               error);
    Check("open empty_pw", reader.OpenFile(Work(L"empty_pw.zip")));
    Check("empty_pw entries", reader.GetEntries(entries) && entries.empty());

    Check("open crypto_external.zip",
          reader.OpenFile(Work(L"crypto_external.zip")));
    reader.SetPassword("external-pass");
    std::string crypto_text;
    CheckError("extract external crypto",
               reader.ExtractToMemory("secret.txt", crypto_text),
               reader.LastError());
    Check("external crypto content",
          crypto_text == u8"外部 ZipCrypto 内容\n");

    Check("open crypto_deflate_external.zip",
          reader.OpenFile(Work(L"crypto_deflate_external.zip")));
    reader.SetPassword("external-pass");
    std::string deflate_text;
    CheckError("extract external crypto deflate",
               reader.ExtractToMemory("deflate/one.txt", deflate_text),
               reader.LastError());
    std::string expected_text;
    for (int i = 0; i < 100; ++i) {
        expected_text += "deflate one\n";
    }
    Check("external crypto deflate content", deflate_text == expected_text);
    std::string deflate_bin;
    std::string expected_bin;
    Check("external crypto deflate bin",
          reader.ExtractToMemory("deflate/two.bin", deflate_bin) &&
              ReadBinary(Work(L"crypto_two_expected.bin"), &expected_bin) &&
              deflate_bin == expected_bin);

    struct ExternalAesCase {
        const wchar_t* file;
        uint8_t strength;
        uint16_t version;
        const char* password;
    };
    const ExternalAesCase external_aes[] = {
        {L"aes_external_128.zip", 1, 1, "external-aes-pass"},
        {L"aes_external_192.zip", 2, 1, "external-aes-pass"},
        {L"aes_external_256.zip", 3, 1, "external-aes-pass"},
        {L"aes_external_ae2.zip", 3, 2, "external-aes-pass"},
    };
    for (const ExternalAesCase& item : external_aes) {
        if (!nbase::FilePathIsExist(Work(item.file), false)) {
            continue;
        }
        Check("open external aes", reader.OpenFile(Work(item.file)));
        std::vector<nbase::ZipEntryInfo> aes_entries;
        Check("external aes entries", reader.GetEntries(aes_entries));
        for (const auto& entry : aes_entries) {
            Check("external aes is aes", entry.is_aes);
            Check("external aes strength",
                  entry.aes_strength == item.strength);
            Check("external aes version",
                  entry.aes_version == item.version);
        }
        std::string aes_text;
        reader.SetPassword("wrong");
        Check("external aes wrong password",
              !reader.ExtractToMemory("secret.txt", aes_text));
        reader.SetPassword(item.password);
        CheckError("external aes extract",
                   reader.ExtractToMemory("secret.txt", aes_text),
                   reader.LastError());
        Check("external aes content",
              aes_text == u8"外部 WinZip AES 内容\n");
        CheckError("external aes empty",
                   reader.ExtractToMemory("empty.txt", aes_text),
                   reader.LastError());
        Check("external aes empty content", aes_text.empty());
    }

    if (nbase::FilePathIsExist(Work(L"aes.zip"), false)) {
        Check("open aes.zip", reader.OpenFile(Work(L"aes.zip")));
        reader.SetPassword("aes-pass");
        std::string aes_text;
        CheckError("aes extract",
                   reader.ExtractToMemory("aes.txt", aes_text),
                   reader.LastError());
        Check("aes content", aes_text == "aes data\n");
    } else {
        std::printf("SKIP AES fixture (install pyzipper to enable)\n");
    }

    // AE-2 外部归档换密码：重写为 AE-1，仍为 AES-256。
    if (nbase::FilePathIsExist(Work(L"aes_external_ae2.zip"), false)) {
        if (ReadBinary(Work(L"aes_external_ae2.zip"), &external_bytes)) {
            Check("copy external ae2",
                  WriteBinary(Work(L"aes_ae2_changed.zip"), external_bytes));
            CheckError("external ae2 change password",
                       nbase::ZipChangePassword(Work(L"aes_ae2_changed.zip"),
                                                "external-aes-pass",
                                                "ae2-new-pass", &error),
                       error);
            nbase::ZipReader ae2_reader;
            Check("external ae2 changed open",
                  ae2_reader.OpenFile(Work(L"aes_ae2_changed.zip")));
            std::vector<nbase::ZipEntryInfo> ae2_entries;
            Check("external ae2 changed entries",
                  ae2_reader.GetEntries(ae2_entries));
            for (const auto& entry : ae2_entries) {
                Check("external ae2 changed is aes", entry.is_aes);
                Check("external ae2 changed strength", entry.aes_strength == 3);
                Check("external ae2 changed version", entry.aes_version == 1);
            }
            ae2_reader.SetPassword("ae2-new-pass");
            std::string ae2_text;
            CheckError("external ae2 changed extract",
                       ae2_reader.ExtractToMemory("secret.txt", ae2_text),
                       ae2_reader.LastError());
            Check("external ae2 changed content",
                  ae2_text == u8"外部 WinZip AES 内容\n");
        }
    }

    Check("open dirs_external.zip",
          reader.OpenFile(Work(L"dirs_external.zip")));
    CheckError("extract external dirs",
               reader.ExtractToDirectory(Work(L"dirs_out"), true),
               reader.LastError());
    Check("external nested file",
          ReadBinary(Work(L"dirs_out\\parent\\child\\nested.txt"), &nested) &&
              nested == "nested\n");

    Check("open zip64_forced.zip",
          reader.OpenFile(Work(L"zip64_forced.zip")));
    std::string zip64_text;
    CheckError("extract zip64 forced",
               reader.ExtractToMemory("forced64.txt", zip64_text),
               reader.LastError());
    Check("zip64 forced content",
          zip64_text == "forced zip64 content\n");

    Check("open descriptor.zip",
          reader.OpenFile(Work(L"descriptor.zip")));
    std::string descriptor_text;
    CheckError("extract descriptor",
               reader.ExtractToMemory("descriptor.txt", descriptor_text),
               reader.LastError());
    Check("descriptor content", descriptor_text == "descriptor content\n");
}

void TestValidation() {
    const std::vector<nbase::ZipMemoryEntry> bad_names = {
        {"../escape.txt", "x"},
    };
    std::string data;
    std::string error;
    CheckError("reject parent traversal",
               !nbase::ZipCompressMemoryToMemory(bad_names, data,
                                                 nbase::ZipOptions(), &error),
               error);

    const std::vector<nbase::ZipMemoryEntry> absolute = {
        {"/absolute.txt", "x"},
    };
    CheckError("reject absolute",
               !nbase::ZipCompressMemoryToMemory(absolute, data,
                                                 nbase::ZipOptions(), &error),
               error);

    const std::vector<nbase::ZipMemoryEntry> duplicate = {
        {"same.txt", "a"}, {"same.txt", "b"},
    };
    CheckError("reject duplicate",
               !nbase::ZipCompressMemoryToMemory(duplicate, data,
                                                 nbase::ZipOptions(), &error),
               error);

    nbase::ZipOptions bad_level;
    bad_level.level = 10;
    CheckError("reject bad level",
               !nbase::ZipCompressMemoryToMemory(
                   {{"a.txt", "x"}}, data, bad_level, &error),
               error);

    CheckError("reject empty entries",
               !nbase::ZipCompressMemoryToMemory({}, data, nbase::ZipOptions(),
                                                 &error),
               error);
    CheckError("reject directory input name",
               !nbase::ZipCompressMemoryToMemory({{"dir/", "x"}}, data,
                                                 nbase::ZipOptions(), &error),
               error);
    CheckError("reject directory source",
               !nbase::ZipCompressFiles({Work(L"plain_dir")}, Work(L"x.zip"),
                                        nbase::ZipOptions(), &error),
               error);
    CheckError("reject missing source",
               !nbase::ZipCompressFiles({Work(L"missing.bin")},
                                        Work(L"x.zip"), nbase::ZipOptions(),
                                        &error),
               error);

    nbase::ZipReader reader;
    Check("open corrupt data",
          !reader.OpenMemory("not a zip file", 14));
    Check("corrupt data error", !reader.LastError().empty());

    std::string plain;
    Check("read plain", ReadBinary(Work(L"plain.zip"), &plain));
    Check("plain local header", plain.size() > 30 &&
                                    ReadU32(plain, 0) == 0x04034B50);
    if (plain.size() > 30 && ReadU32(plain, 0) == 0x04034B50) {
        const size_t data_offset =
            30 + ReadU16(plain, 26) + ReadU16(plain, 28);
        Check("plain data offset", data_offset < plain.size());
        if (data_offset < plain.size()) {
            plain[data_offset] ^= 0x5A;
            Check("open corrupted plain", reader.OpenMemory(plain));
            CheckError("corrupted data rejected",
                       !reader.ExtractToMemory("a.txt", data),
                       reader.LastError());
        }
    }
}

}  // namespace

int main() {
    nbase::CreateDirectory(WorkDir());

    TestFileArchive();
    TestMemoryArchive();
    TestPassword();
    TestAes();
    TestDirectoryFixtures();
    TestValidation();

    if (g_failures == 0) {
        std::printf("ALL ZIP TESTS PASSED\n");
        return 0;
    }
    std::printf("%d ZIP TEST(S) FAILED\n", g_failures);
    return 1;
}

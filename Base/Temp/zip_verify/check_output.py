"""Cross-check archives produced by the C++ zip_util verification program.

Uses Python's independent zipfile implementation to validate container layout,
names, CRC and ZipCrypto interoperability.
"""

import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(HERE, "zip_verify_work")

failures = []


def check(name, condition, detail=""):
    if not condition:
        failures.append(name)
        print("FAIL", name, detail)


def read_local(relative):
    with open(os.path.join(WORK, relative), "rb") as f:
        return f.read()


def main():
    # plain.zip: 由 C++ 端生成、经密码重写后又取消密码。
    plain_path = os.path.join(WORK, "plain.zip")
    with zipfile.ZipFile(plain_path) as zf:
        check("plain comment", zf.comment == "文件归档注释".encode("utf-8"), repr(zf.comment))
        names = zf.namelist()
        check("plain names", set(names) == {"a.txt", "b.bin", "empty.bin"}, names)
        check("plain testzip", zf.testzip() is None)
        check("plain a.txt", zf.read("a.txt") == read_local("a.txt"))
        check("plain b.bin", zf.read("b.bin") == read_local("b.bin"))
        check("plain empty.bin", zf.read("empty.bin") == b"")
        check("plain methods", all(i.compress_type == 8 for i in zf.infolist()))

    # pw_file.zip: C++ 写入的 ZipCrypto。
    with zipfile.ZipFile(os.path.join(WORK, "pw_file.zip")) as zf:
        check("pw_file encrypted", zf.infolist()[0].flag_bits & 1)
        check("pw_file read", zf.read("a.txt", pwd=b"file-pass") == read_local("a.txt"))
        try:
            zf.read("a.txt")
            check("pw_file requires password", False)
        except RuntimeError:
            pass

    # store.zip: 密码重写后 store 方式应保留。
    with zipfile.ZipFile(os.path.join(WORK, "store.zip")) as zf:
        info = zf.infolist()[0]
        check("store method", info.compress_type == 0, info.compress_type)
        check("store encrypted", info.flag_bits & 1)
        check("store content", zf.read("a.txt", pwd=b"store-pass") == read_local("a.txt"))

    # memory.zip: 中文名称 + 嵌套路径 + 空条目。
    with zipfile.ZipFile(os.path.join(WORK, "memory.zip")) as zf:
        check("memory names", set(zf.namelist()) == {"目录/一.txt", "目录/two.bin", "empty.txt"})
        check("memory testzip", zf.testzip() is None)
        check("memory utf8 text", zf.read("目录/一.txt") == "内存压缩 你好\n".encode("utf-8"))
        check("memory binary size", len(zf.read("目录/two.bin")) == 256 * 1024)
        check("memory empty", zf.read("empty.txt") == b"")

    # external_pw.zip: 目录条目不加密，文件条目加密，注释保留。
    with zipfile.ZipFile(os.path.join(WORK, "external_pw.zip")) as zf:
        check("external_pw comment", zf.comment == "外部归档注释".encode("utf-8"))
        found = False
        for info in zf.infolist():
            if info.filename == "dir/ü.txt":
                found = True
                check("external_pw entry comment", info.comment == "条目注释".encode("utf-8"))
                check("external_pw file encrypted", bool(info.flag_bits & 1))
                check(
                    "external_pw content",
                    zf.read("dir/ü.txt", pwd=b"external-new")
                    == "外部 UTF-8 文件\n".encode("utf-8"),
                )
            if info.filename.endswith("/"):
                check("external_pw dir unencrypted", not (info.flag_bits & 1), info.filename)
        check("external_pw found utf8 entry", found)

    # WinZip AES 输出：128/192 保持 AES，256 在测试末尾被取消密码。
    sys.path.insert(0, os.path.join(HERE, "pylibs"))
    try:
        import pyzipper
    except Exception:
        pyzipper = None

    if pyzipper is not None and os.path.exists(os.path.join(WORK, "aes_128.zip")):
        for filename, strength, password in [
            ("aes_128.zip", 1, b"aes-128-pass"),
            ("aes_192.zip", 2, b"aes-192-pass"),
            ("aes_file.zip", 1, b"file-aes-pass"),
        ]:
            with pyzipper.AESZipFile(os.path.join(WORK, filename)) as zf:
                zf.setpassword(password)
                for info in zf.infolist():
                    check(
                        f"{filename} aes",
                        info.flag_bits & 1,
                        hex(info.flag_bits),
                    )
                    check(
                        f"{filename} strength",
                        info.wz_aes_strength == strength,
                        info.wz_aes_strength,
                    )
                if filename == "aes_file.zip":
                    content = zf.read("a.txt")
                    expected_content = read_local("a.txt")
                else:
                    content = zf.read("aes/one.txt")
                    expected_content = "WinZip AES 内容\n".encode("utf-8")
                    check(
                        f"{filename} empty",
                        zf.read("aes/empty.txt") == b"",
                    )
                check(f"{filename} content", content == expected_content)

    if os.path.exists(os.path.join(WORK, "aes_256.zip")):
        with zipfile.ZipFile(os.path.join(WORK, "aes_256.zip")) as zf:
            check(
                "aes_256 removed password",
                not any(i.flag_bits & 1 for i in zf.infolist()),
            )
            check(
                "aes_256 content",
                zf.read("aes/one.txt") == "WinZip AES 内容\n".encode("utf-8"),
            )

    # 解压到目录的内容。
    check("plain_dir a.txt", read_local("plain_dir/a.txt") == read_local("a.txt"))
    check("plain_dir b.bin", read_local("plain_dir/b.bin") == read_local("b.bin"))
    check(
        "memory_dir utf8",
        read_local("memory_dir/目录/一.txt") == "内存压缩 你好\n".encode("utf-8"),
    )
    check("b_out", read_local("b_out.bin") == read_local("b.bin"))
    check(
        "external_out nested",
        read_local("external_out/dir/sub/hello.txt") == b"hello\n",
    )
    check(
        "external_selected",
        read_local("external_selected/dir/sub/hello.txt") == b"hello\n",
    )
    check(
        "external_pw_out nested",
        read_local("external_pw_out/dir/sub/hello.txt") == b"hello\n",
    )
    check("dirs_out nested", read_local("dirs_out/parent/child/nested.txt") == b"nested\n")

    # 空归档解压目录存在。
    check("empty_out exists", os.path.isdir(os.path.join(WORK, "empty_out")))

    if failures:
        print(f"{len(failures)} CROSS-CHECK(S) FAILED")
        return 1
    print("ALL ZIP CROSS-CHECKS PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())

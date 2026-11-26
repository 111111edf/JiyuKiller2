"""Independent cross-check for the C++ FileHandle verification output."""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(HERE, "file_verify_work")

failures = []


def check(name, condition, detail=""):
    if not condition:
        failures.append(name)
        print("FAIL", name, detail)


def pattern(size, seed):
    data = bytearray(size)
    state = seed
    for i in range(size):
        state = (state * 1664525 + 1013904223) & 0xFFFFFFFF
        data[i] = (state >> 16) & 0xFF
    return bytes(data)


def read(relative):
    with open(os.path.join(WORK, relative), "rb") as f:
        return f.read()


def main():
    stream = pattern(1024 * 1024 + 37, 3)
    check("stream.bin content", read("stream.bin") == stream)
    check("stream.bin size", os.path.getsize(os.path.join(WORK, "stream.bin")) == len(stream))

    large = pattern(8 * 1024 * 1024 + 123, 17)
    check("large content", read("中文大文件.bin") == large)

    check("rw.txt", read("rw.txt") == b"012XYZ6789")
    check("truncate.txt", read("truncate.txt") == b"new")
    check("append.txt", read("append.txt") == b"abc")
    check("move first", read("move_first.bin") == b"A1")
    check("move second", read("move_second.bin") == b"B2")
    check("raii", read("raii.txt") == b"raii")
    check("write only empty", read("write_only.bin") == b"")

    if failures:
        print(f"{len(failures)} FILE CROSS-CHECK(S) FAILED")
        return 1
    print("ALL FILE CROSS-CHECKS PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())

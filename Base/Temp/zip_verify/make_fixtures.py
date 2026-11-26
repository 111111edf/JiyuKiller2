"""Create ZIP fixtures for the C++ zip_util verification program.

Only the standard library is required; pyzipper (installed under pylibs/) is used
for the WinZip AES fixture if available.
"""

import os
import random
import shutil
import struct
import sys
import time
import zipfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(HERE, "zip_verify_work")

# ---------------------------------------------------------------------------
# Minimal, independent ZipCrypto writer (stored / deflate).
# ---------------------------------------------------------------------------

CRC_TABLE = []
for _n in range(256):
    _c = _n
    for _ in range(8):
        _c = (_c >> 1) ^ 0xEDB88320 if (_c & 1) else _c >> 1
    CRC_TABLE.append(_c & 0xFFFFFFFF)


def _update_keys(keys, value):
    keys[0] = ((keys[0] >> 8) ^ CRC_TABLE[(keys[0] ^ value) & 0xFF]) & 0xFFFFFFFF
    keys[1] = ((keys[1] + (keys[0] & 0xFF)) * 134775813 + 1) & 0xFFFFFFFF
    keys[2] = ((keys[2] >> 8) ^ CRC_TABLE[(keys[2] ^ (keys[1] >> 24)) & 0xFF]) & 0xFFFFFFFF


def _decrypt_byte(keys):
    temp = (keys[2] & 0xFFFF) | 2
    return ((temp * (temp ^ 1)) >> 8) & 0xFF


def _encrypt_byte(keys, value):
    temp = _decrypt_byte(keys)
    _update_keys(keys, value)
    return value ^ temp


def _zipcrypto_encrypt(password, plaintext, crc):
    keys = [305419896, 591751049, 878082192]
    for b in password:
        _update_keys(keys, b)
    header = bytearray(os.urandom(10))
    header.append((crc >> 16) & 0xFF)
    header.append((crc >> 24) & 0xFF)
    out = bytearray(_encrypt_byte(keys, b) for b in header)
    out.extend(_encrypt_byte(keys, b) for b in plaintext)
    return bytes(out)


def _dos_datetime():
    now = time.localtime()
    date = ((now.tm_year - 1980) << 9) | (now.tm_mon << 5) | now.tm_mday
    clock = (now.tm_hour << 11) | (now.tm_min << 5) | (now.tm_sec // 2)
    return date, clock


def write_zipcrypto(path, entries, password, method=zipfile.ZIP_STORED, level=6):
    """entries: list of (name, data). method: ZIP_STORED or ZIP_DEFLATED."""
    password_bytes = password.encode("utf-8")
    dos_date, dos_time = _dos_datetime()
    local_parts = []
    central_parts = []
    offset = 0
    for name, data in entries:
        name_bytes = name.encode("utf-8")
        flags = 1  # encrypted
        if any(b >= 0x80 for b in name_bytes):
            flags |= 1 << 11
        crc = zlib.crc32(data) & 0xFFFFFFFF
        if method == zipfile.ZIP_DEFLATED:
            compressor = zlib.compressobj(level, zlib.DEFLATED, -15)
            compressed = compressor.compress(data) + compressor.flush()
            method_value = 8
        else:
            compressed = data
            method_value = 0
        encrypted = _zipcrypto_encrypt(password_bytes, compressed, crc)
        compressed_size = len(encrypted)
        local_header = struct.pack(
            "<IHHHHHIIIHH",
            0x04034B50,
            20,
            flags,
            method_value,
            dos_time,
            dos_date,
            crc,
            compressed_size,
            len(data),
            len(name_bytes),
            0,
        )
        local = local_header + name_bytes + encrypted
        central = struct.pack(
            "<IHHHHHHIIIHHHHHII",
            0x02014B50,
            20,
            20,
            flags,
            method_value,
            dos_time,
            dos_date,
            crc,
            compressed_size,
            len(data),
            len(name_bytes),
            0,
            0,
            0,
            0,
            0,
            offset,
        ) + name_bytes
        local_parts.append(local)
        central_parts.append(central)
        offset += len(local)
    central_offset = offset
    central = b"".join(central_parts)
    eocd = struct.pack(
        "<IHHHHIIH",
        0x06054B50,
        0,
        0,
        len(entries),
        len(entries),
        len(central),
        central_offset,
        0,
    )
    with open(path, "wb") as f:
        f.write(b"".join(local_parts))
        f.write(central)
        f.write(eocd)


# ---------------------------------------------------------------------------


def make_slip():
    path = os.path.join(WORK, "slip.zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("../escape.txt", b"escape")
        zf.writestr("/absolute.txt", b"absolute")
        zf.writestr("a/../../b.txt", b"b")
        zf.writestr("safe.txt", b"safe")


def make_reserved():
    path = os.path.join(WORK, "reserved.zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("CON.txt", b"reserved")
        zf.writestr("safe.txt", b"safe")


def make_ads():
    path = os.path.join(WORK, "ads.zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("ads.txt:evil", b"alternate data stream")
        zf.writestr("safe.txt", b"safe")


def make_external():
    path = os.path.join(WORK, "external.zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.comment = "外部归档注释".encode("utf-8")
        zf.writestr("dir/", b"")
        info = zipfile.ZipInfo("dir/ü.txt")
        info.comment = "条目注释".encode("utf-8")
        info.compress_type = zipfile.ZIP_DEFLATED
        zf.writestr(info, "外部 UTF-8 文件\n".encode("utf-8"))
        zf.writestr("dir/sub/", b"")
        zf.writestr("dir/sub/hello.txt", b"hello\n")


def make_longname():
    path = os.path.join(WORK, "longname.zip")
    name = "x" * 300 + ".txt"
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as zf:
        zf.writestr(name, b"long name content\n")


def make_badcrc():
    path = os.path.join(WORK, "badcrc.zip")
    content = b"badcrc-unique-content-1234567890"
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as zf:
        zf.writestr("data.bin", content)
    raw = bytearray(open(path, "rb").read())
    position = raw.find(content)
    if position < 0:
        raise RuntimeError("cannot locate stored payload")
    raw[position] ^= 0x5A
    open(path, "wb").write(raw)


def make_empty():
    path = os.path.join(WORK, "empty.zip")
    zipfile.ZipFile(path, "w").close()


def make_dirs_external():
    path = os.path.join(WORK, "dirs_external.zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("parent/", b"")
        zf.writestr("parent/child/", b"")
        zf.writestr("parent/child/nested.txt", b"nested\n")


def make_zip64_forced():
    path = os.path.join(WORK, "zip64_forced.zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as zf:
        info = zipfile.ZipInfo("forced64.txt")
        info.compress_type = zipfile.ZIP_DEFLATED
        with zf.open(info, "w", force_zip64=True) as f:
            f.write(b"forced zip64 content\n")


class _Unseekable:
    def __init__(self):
        self.data = bytearray()

    def write(self, data):
        self.data.extend(data)
        return len(data)

    def tell(self):
        return len(self.data)

    def flush(self):
        pass

    def seekable(self):
        return False


def make_descriptor():
    path = os.path.join(WORK, "descriptor.zip")
    sink = _Unseekable()
    with zipfile.ZipFile(sink, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("descriptor.txt", b"descriptor content\n")
    with open(path, "wb") as f:
        f.write(sink.data)


def make_crypto_external():
    write_zipcrypto(
        os.path.join(WORK, "crypto_external.zip"),
        [("secret.txt", "外部 ZipCrypto 内容\n".encode("utf-8"))],
        "external-pass",
    )
    rng = random.Random(3)
    two_bin = bytes(rng.randrange(256) for _ in range(4096))
    write_zipcrypto(
        os.path.join(WORK, "crypto_deflate_external.zip"),
        [
            ("deflate/one.txt", b"deflate one\n" * 100),
            ("deflate/two.bin", two_bin),
        ],
        "external-pass",
        method=zipfile.ZIP_DEFLATED,
    )
    with open(os.path.join(WORK, "crypto_two_expected.bin"), "wb") as f:
        f.write(two_bin)


def make_aes():
    try:
        sys.path.insert(0, os.path.join(HERE, "pylibs"))
        import pyzipper
    except Exception as exc:  # pragma: no cover - only when pyzipper missing
        print("skip AES fixture:", exc)
        return

    entries = {
        "secret.txt": "外部 WinZip AES 内容\n".encode("utf-8"),
        "empty.txt": b"",
    }
    cases = [
        ("aes_external_128.zip", 128, 1),
        ("aes_external_192.zip", 192, 1),
        ("aes_external_256.zip", 256, 1),
        ("aes_external_ae2.zip", 256, 2),
    ]
    for filename, nbits, version in cases:
        path = os.path.join(WORK, filename)
        with pyzipper.AESZipFile(
            path,
            "w",
            compression=pyzipper.ZIP_DEFLATED,
            encryption=pyzipper.WZ_AES,
        ) as zf:
            zf.setpassword(b"external-aes-pass")
            zf.setencryption(
                pyzipper.WZ_AES,
                nbits=nbits,
                force_wz_aes_version=version,
            )
            for name, data in entries.items():
                zf.writestr(name, data)

    # Keep a simple AES-256 archive name used by older checks.
    path = os.path.join(WORK, "aes.zip")
    with pyzipper.AESZipFile(
        path, "w", compression=pyzipper.ZIP_DEFLATED, encryption=pyzipper.WZ_AES
    ) as zf:
        zf.setpassword(b"aes-pass")
        zf.writestr("aes.txt", b"aes data\n")


def main():
    shutil.rmtree(WORK, ignore_errors=True)
    os.makedirs(WORK)
    make_slip()
    make_reserved()
    make_ads()
    make_external()
    make_longname()
    make_badcrc()
    make_empty()
    make_dirs_external()
    make_zip64_forced()
    make_descriptor()
    make_crypto_external()
    make_aes()

    # Sanity-check the independent ZipCrypto writer with Python's reader.
    with zipfile.ZipFile(os.path.join(WORK, "crypto_external.zip")) as zf:
        assert zf.read("secret.txt", pwd=b"external-pass") == "外部 ZipCrypto 内容\n".encode("utf-8")
    with zipfile.ZipFile(os.path.join(WORK, "crypto_deflate_external.zip")) as zf:
        assert zf.read("deflate/one.txt", pwd=b"external-pass") == b"deflate one\n" * 100
    print("fixtures created")


if __name__ == "__main__":
    main()

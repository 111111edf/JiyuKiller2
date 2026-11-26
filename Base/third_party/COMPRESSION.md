# gzip / zlib / minizip-ng merge decision

`gzip-1.15-raw` and `zlib-1.3.2-raw` are kept as two separate source trees.

They cannot be safely merged:

- GNU gzip ships a private, gzip-specific `inflate.c` / `deflate.c` with the
  gzip command-line interfaces and globals.
- zlib is a standalone library with a different public API (`inflateInit2`,
  `z_stream`, ...), threading model, and build files.
- The only overlap is the DEFLATE algorithm at the source level; there is no
  drop-in common module that both projects can link without modifying one of
  them.

For HTTP automatic decompression, zlib is the correct library because it
supports both gzip and zlib/raw DEFLATE via `inflateInit2`.  The zlib sources
are compiled into `base.lib` (with the project's `/MT` or `/MTd` CRT) and
`http_util.cpp` calls `inflate()` directly.  No separate zlib DLL or import
library is needed.

The gzip tree is retained in full, including its `COPYING` license, for future
tooling; it is not linked into the HTTP client.

## Layout

- `third_party/gzip/` - GNU gzip 1.15 source and `COPYING` (GPLv3).
- `third_party/zlib/` - zlib 1.3.2 source and `LICENSE` (zlib license).
- `third_party/minizip-ng/` - integrated minizip-ng 4.2.2 source plus a fixed
  `mz_config.h` and the backward-compatible `compat/` layer.  Only the ZIP /
  zlib / PKWARE / WinZip AES / OpenSSL crypto subset is compiled.
- `third_party/minizip-ng-4.2.2-raw/` - pristine minizip-ng 4.2.2 reference
  tree.
- The old `third_party/zlib/contrib/minizip/` tree is superseded and no longer
  present in the integrated zlib copy; the pristine zlib source still contains
  it for reference.

## minizip-ng / zip_util

`Base/util/zip_util.*` is the only general-purpose ZIP wrapper.  The ZIP
container is now minizip-ng 4.2.2, built on the existing zlib and OpenSSL:

- minizip-ng provides a superset of the old minizip feature set (ZIP64,
  WinZip AES, PKWARE ZipCrypto, comments, data descriptors, etc.), so it
  replaces the old zlib `contrib/minizip` implementation;
- the `compat/` layer preserves the legacy `zipOpen2_64` / `unzOpen2_64`
  API used by `zip_util`, so the wrapper keeps its public API and path /
  password / extraction semantics;
- `zip_util.cpp` still provides its own file / memory `zlib_filefunc64_def`
  adapters; the file adapter reuses `nbase::FileHandle` from
  `file/file_util.h`, so file open / read / write / seek / close logic is not
  duplicated;
- only the needed sources are compiled: `mz_zip.c`, `mz_strm.c`,
  `mz_strm_mem.c`, `mz_strm_zlib.c`, `mz_strm_pkcrypt.c`,
  `mz_strm_wzaes.c`, `mz_crypt.c`, `mz_crypt_openssl.c`, `mz_os.c`,
  `mz_os_win32.c`, `mz_strm_os_win32.c`, and `compat/{ioapi,unzip,zip}.c`.
  CLI tools and unused compression streams are not built;
- compile definitions: `HAVE_ZLIB`, `ZLIB_COMPAT`, `HAVE_PKCRYPT`,
  `HAVE_WZAES`; OpenSSL provides AES-CTR / HMAC-SHA1 / PBKDF2 through
  `mz_crypt_openssl.c` and the already-linked `libcrypto`.

### Compatibility-layer adaptations

The vendored `compat/` layer has two small project-specific adaptations:

- `zipSetAesMode(zipFile, strength)` selects WinZip AES for subsequently
  written entries (`0` = PKWARE ZipCrypto, `1/2/3` = AES-128/192/256).
  Without an explicit call, a password keeps the legacy ZipCrypto behavior;
- `zipOpenNewFileInZip5` passes `crc_for_crypting` into the PKWARE verifier and
  no longer forces AES for every password;
- `unz_file_info64` / `unz_file_info` expose `aes_version` and `aes_strength`;
  `unzGetGlobalComment` treats a missing comment as an empty comment (matching
  the old minizip API).

### WinZip AES

- writing: AE-1, AES-128/192/256, selected by `ZipOptions::encryption` +
  `ZipOptions::aes_strength`;
- reading: AE-1 and AE-2, all strengths; authentication code and AES
  password verifier are checked by minizip-ng;
- password changes preserve the source entry's scheme and AES strength;
- ZipCrypto remains the default for a password unless AES is explicitly
  selected, so existing archives and callers keep their behavior.

## HTTP behavior


- Request preset sends `Accept-Encoding: gzip, deflate`.
- `Content-Encoding: gzip`, `x-gzip`, `deflate`, and `identity` responses are
  decoded automatically (`HttpRequest::autoDecompress`, default `true`).
- Decompressed output is capped at 32 MiB to avoid decompression bombs.
- After decoding, `Content-Encoding` is removed and `Content-Length` is
  rewritten to the decoded size.

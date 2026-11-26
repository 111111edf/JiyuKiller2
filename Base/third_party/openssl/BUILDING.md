# OpenSSL 3.5.9 (vendored)

This directory contains the OpenSSL 3.5.9 source tree and prebuilt static
libraries used by `Base/encrypt/encrypt_openssl.*` for HTTPS.

## Layout

- `LICENSE.txt`, `AUTHORS.md`, `ACKNOWLEDGEMENTS.md`, `README.md` and the rest
  of the upstream documentation are kept at the root.
- `include/`, `crypto/`, `ssl/`, `providers/`, `Configurations/`, `util/`,
  `ms/` etc. are the upstream source tree.
- `dist/<arch>/<config>/include` contains the generated public headers.
- `dist/<arch>/<config>/lib/libcrypto.lib` and `libssl.lib` are the static
  libraries consumed by the MSBuild projects.
- `<arch>` is `x64` or `Win32`; `<config>` is `debug` or `release`.

## Build configuration

All four variants are built with:

```text
no-shared no-module no-dso no-tests no-apps no-docs no-comp no-zlib
```

This produces self-contained static libraries with the default provider built
in; no DLLs or `openssl.exe` are required at runtime. Debug builds additionally
use `--debug`.

OpenSSL's Windows build requires a native Windows Perl (Strawberry Perl is
tested). Git/MSYS/Cygwin Perl is rejected by `Configure` because it does not
produce Windows paths. NASM 2.16 or newer is required for the assembly build
and must be on `PATH` when `Configure` runs; the libraries in `dist/` are
built with assembly enabled (`perlasm_scheme = nasm`). In this workspace the
NASM executable is vendored at `Base/tool/nasm.exe` (2.16.03, with
`Base/tool/LICENSE`), and that file was the assembler used for `dist/`.

Example (x64 release):

```bat
mkdir build\x64-release
cd build\x64-release
perl ..\..\openssl\Configure VC-WIN64A ^
    no-shared no-module no-dso no-tests no-apps no-docs no-comp no-zlib ^
    --prefix=F:/proj/JK2/Base/third_party/openssl/dist/x64/release ^
    --openssldir=F:/proj/JK2/Base/third_party/openssl/dist/x64/release/ssl ^
    --libdir=lib
nmake
nmake install_sw
```

Use `VC-WIN32` and `vcvars32.bat` for Win32, and add `--debug` for a debug
build. The install prefix must use forward slashes.

On machines where `vcvars*.bat` selects a partial Windows SDK whose `um`
directory lacks `winsock.h`, prepend the complete SDK `um`/`shared`/`ucrt`
include directories to `INCLUDE` before building. That is a host SDK issue,
not an OpenSSL issue.

## Why static `/MT` libraries work with `/MTd` projects

For `no-shared` builds OpenSSL compiles its libraries with `/MT /Zl` and does
not embed a default CRT. The application supplies its own CRT (`/MT` or
`/MTd`). This was verified with Debug x64/Win32 and Release x64/Win32 clients.

## MSBuild integration

`Directory.Build.props` selects:

- include: `Base/third_party/openssl/dist/$(Platform)/<debug|release>/include`
- library: `Base/third_party/openssl/dist/$(Platform)/<debug|release>/lib`

`Directory.Build.targets` appends the library directory to every executable's
link step. Only objects that reference OpenSSL pull in `libssl.lib` and
`libcrypto.lib`, through the `#pragma comment(lib, ...)` directives in
`encrypt/encrypt_openssl.cpp`.

## Runtime trust

`HttpRequest::verifyPeer` defaults to `true`.  With no `caFile`/`caPath`,
Windows builds load the current user's `ROOT` store (falling back to the local
machine `ROOT` store) into OpenSSL, so system-installed roots are used.  If a
store cannot be opened, OpenSSL's default verify paths are used.  A private CA
can still be supplied explicitly with `HttpRequest::caFile` / `caPath`.
`verifyPeer = false` is intended only for local tests.

## License

OpenSSL 3.x is licensed under the Apache License 2.0. See `LICENSE.txt`.
Additional acknowledgements and source-level notices are kept in
`ACKNOWLEDGEMENTS.md`, `AUTHORS.md`, and the source tree.

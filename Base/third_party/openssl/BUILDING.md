# OpenSSL 3.5.9 (vendored)

This directory contains the OpenSSL 3.5.9 source tree and prebuilt static
libraries used by `Base/encrypt/encrypt_openssl.*` for HTTPS.

## Layout

- `LICENSE.txt`, `AUTHORS.md`, `ACKNOWLEDGEMENTS.md`, `README.md` and the rest
  of the upstream documentation are kept at the root.
- `include/`, `crypto/`, `ssl/`, `providers/`, `Configurations/`, `util/`,
  `ms/` etc. are the upstream source tree.
- `jk-windows-crt.conf` adds the workspace's per-CRT OpenSSL targets (see
  below); it does not modify any upstream configuration file.
- `build_windows_static.cmd` rebuilds every library variant in `dist/`.
- `dist/<arch>/<variant>/include` contains the generated public headers.
- `dist/<arch>/<variant>/lib/libcrypto.lib` and `libssl.lib` are the static
  libraries consumed by the MSBuild projects.
- `<arch>` is `x64` or `Win32`; `<variant>` is one of:

  | variant      | runtime | configuration | used by                                   |
  |--------------|---------|---------------|-------------------------------------------|
  | `release_mt` | `/MT`   | Release       | Base, Core, Media, Hook, Main (default)   |
  | `release_md` | `/MD`   | Release       | DuiLib, ui_components, libcef_dll_wrapper |
  | `debug_mtd`  | `/MTd`  | Debug         | all Debug configurations                  |

## Build configuration

Every variant is built with:

```text
no-shared no-module no-dso no-tests no-apps no-docs no-comp no-zlib
```

This produces self-contained static libraries with the default provider built
in; no DLLs or `openssl.exe` are required at runtime. `debug_mtd` additionally
uses `--debug`. Assembly is enabled (`perlasm_scheme = nasm`).

The compile flags follow the workspace projects (`Base/base.vcxproj`):

| setting | Release (`release_mt`, `release_md`) | Debug (`debug_mtd`) |
|---|---|---|
| toolset | v143, SDK 10.0.22621.0 | v143, SDK 10.0.22621.0 |
| runtime | `/MT` or `/MD` | `/MTd` |
| optimization | `/O2 /Ot /GF` | `/Od /GF` |
| function-level linking | `/Gy` | `/Gy` |
| whole program optimization | `/GL` | — |
| fiber-safe optimizations | `/GT` | — |
| intrinsics / arch | SSE2 (`/arch:SSE2` on Win32), `/utf-8` | SSE2 (`/arch:SSE2` on Win32), `/utf-8` |
| debug info | `/Zi` (`ossl_static.pdb`) | `/Zi` (`ossl_static.pdb`) |

`/Gy` (function-level linking) is applied to every variant, so the linker can
discard unreferenced OpenSSL functions instead of pulling whole object files
into the final binaries. Release archives additionally contain `/GL` objects,
matching the workspace's `WholeProgramOptimization` setting.

Upstream's VC targets compile static libraries with `/MT /Zl`, i.e. one
CRT-agnostic archive. `/Zl` is deliberately **not** used here: each archive
records its own CRT (`/DEFAULTLIB:LIBCMT`, `MSVCRT` or `LIBCMTD`) in the object
directives, so linking a variant against a project with a different runtime is
reported by the linker instead of silently mixing CRTs. The targets live in
`jk-windows-crt.conf` (`VC-WIN64A-MT/MD/MTd` and `VC-WIN32-MT/MD/MTd`) and are
selected with `--config=jk-windows-crt.conf`.

### Rebuilding

Run from a normal command prompt (not a VS developer prompt; the script sets
`INCLUDE`/`LIB`/`PATH` itself):

```bat
Base\third_party\openssl\build_windows_static.cmd            :: all 6 variants
Base\third_party\openssl\build_windows_static.cmd x64 MT     :: one variant
Base\third_party\openssl\build_windows_static.cmd Win32 all  :: all Win32 variants
```

Intermediate files go to `Temp\openssl-build\<arch>-<variant>` and are removed
after a successful install unless `KEEP_BUILD=1` is set. The script needs:

- `PERL_DIR`: a native Windows Perl (Strawberry Perl 5.40 portable is tested).
  Git/MSYS/Cygwin Perl is rejected by `Configure` because it does not produce
  Windows paths. Defaults to `D:\jk-tools\strawberry\perl\bin`.
- `NASM_DIR`: NASM 2.16 or newer (`perlasm_scheme = nasm`). Defaults to
  `D:\jk-tools\nasm\nasm-2.16.03`.
- `MSVC_DIR` / `SDK_DIR` / `SDK_VER`: MSVC v143 toolset and Windows SDK. The
  defaults are `F:\Program\MSVS\2022\Community\VC\Tools\MSVC\14.44.35207` and
  `C:\Program Files (x86)\Windows Kits\10` (`10.0.22621.0`).

All four variables can be overridden through the environment.

On machines where `vcvars*.bat` selects a partial Windows SDK whose `um`
directory lacks `winsock.h` (or where the sandbox blocks `reg.exe`, leaving
`INCLUDE`/`LIB` incomplete), the script's explicit SDK paths avoid the problem.

## MSBuild integration

`Directory.Build.props` selects:

- include: `Base/third_party/openssl/dist/$(Platform)/$(OpenSslVariant)/include`
- library: `Base/third_party/openssl/dist/$(Platform)/$(OpenSslVariant)/lib`

`OpenSslVariant` defaults to `debug_mtd` for Debug and `release_mt` otherwise.
Projects that link OpenSSL while compiling with `/MD` (DuiLib, ui_components,
libcef_dll_wrapper) must pass `/p:OpenSslVariant=release_md` or set the
property before `Directory.Build.props` is evaluated.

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

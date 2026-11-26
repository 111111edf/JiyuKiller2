// OpenSSL 依赖的 MSVC 自动链接声明。
//
// 该头文件只由 encrypt/ 下的 .cpp 包含，不对外公开；把 libssl/libcrypto
// 及其 Windows 系统依赖集中在一处，避免每个 OpenSSL 使用点重复 #pragma。
// 非 MSVC 构建（CMake / 其它编译器）由上层链接配置提供这些库。

#ifndef BASE_ENCRYPT_OPENSSL_LINK_H_
#define BASE_ENCRYPT_OPENSSL_LINK_H_

#if defined(_MSC_VER)
#pragma comment(lib, "libssl.lib")
#pragma comment(lib, "libcrypto.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "bcrypt.lib")
#endif  // _MSC_VER

#endif  // BASE_ENCRYPT_OPENSSL_LINK_H_

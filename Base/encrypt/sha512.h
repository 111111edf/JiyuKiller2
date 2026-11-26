// SHA-512 校验（512 位）。

#ifndef BASE_ENCRYPT_SHA512_H_
#define BASE_ENCRYPT_SHA512_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>
#include <string>

namespace nbase {

/// 计算 SHA-512。成功返回 true 并写入 64 字节摘要；失败时不修改 digest。
BASE_EXPORT bool Sha512(const void* data, size_t size, CryptoBuffer& digest);
BASE_EXPORT bool Sha512(const std::string& data, CryptoBuffer& digest);

}  // namespace nbase

#endif  // BASE_ENCRYPT_SHA512_H_

// HMAC-SHA256 消息认证码（RFC 2104 / RFC 4231）。
//
// 密钥可为任意二进制长度（包括 0，但空密钥没有安全强度）。

#ifndef BASE_ENCRYPT_HMAC_SHA256_H_
#define BASE_ENCRYPT_HMAC_SHA256_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>
#include <string>

namespace nbase {

/// 计算 HMAC-SHA256。成功返回 true 并写入 32 字节 mac；失败时不修改 mac。
BASE_EXPORT bool HmacSha256(const void* key, size_t key_size,
                            const void* data, size_t size, CryptoBuffer& mac);
BASE_EXPORT bool HmacSha256(const std::string& key, const std::string& data,
                            CryptoBuffer& mac);

}  // namespace nbase

#endif  // BASE_ENCRYPT_HMAC_SHA256_H_

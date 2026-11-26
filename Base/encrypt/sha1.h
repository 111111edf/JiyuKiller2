// SHA-1 校验（160 位）。
//
// 安全提示：SHA-1 已不具备抗碰撞性，仅用于兼容旧协议（如旧版 TLS/签名格式）
// 等非安全场景。安全场景请使用 sha256.h / hmac_sha256.h。

#ifndef BASE_ENCRYPT_SHA1_H_
#define BASE_ENCRYPT_SHA1_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>
#include <string>

namespace nbase {

/// 计算 SHA-1。成功返回 true 并写入 20 字节摘要；失败时不修改 digest。
BASE_EXPORT bool Sha1(const void* data, size_t size, CryptoBuffer& digest);
BASE_EXPORT bool Sha1(const std::string& data, CryptoBuffer& digest);

}  // namespace nbase

#endif  // BASE_ENCRYPT_SHA1_H_

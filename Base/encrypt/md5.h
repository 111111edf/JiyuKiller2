// MD5 校验（128 位）。
//
// 安全提示：MD5 已不具备抗碰撞性，仅用于兼容旧协议、缓存键等非安全场景。
// 安全场景请使用 sha256.h / hmac_sha256.h。

#ifndef BASE_ENCRYPT_MD5_H_
#define BASE_ENCRYPT_MD5_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>
#include <string>

namespace nbase {

/// 计算 MD5。成功返回 true 并写入 16 字节摘要；失败时不修改 digest。
BASE_EXPORT bool Md5(const void* data, size_t size, CryptoBuffer& digest);
BASE_EXPORT bool Md5(const std::string& data, CryptoBuffer& digest);

}  // namespace nbase

#endif  // BASE_ENCRYPT_MD5_H_

// SHA-256 校验（256 位）。
//
// 使用 OpenSSL 实现；结果通过 CryptoBuffer 同时支持原始字节、十六进制文本
// 和 Base64 文本三种导出形式，见 crypto_buffer.h。
//
// 本文件替换了原先的纯手写 SHA-256 实现（原实现不完整且已无调用方）。

#ifndef BASE_ENCRYPT_SHA256_H_
#define BASE_ENCRYPT_SHA256_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>
#include <string>

namespace nbase {

/// 计算 SHA-256。成功返回 true 并写入 32 字节摘要；失败时不修改 digest。
BASE_EXPORT bool Sha256(const void* data, size_t size, CryptoBuffer& digest);
BASE_EXPORT bool Sha256(const std::string& data, CryptoBuffer& digest);

}  // namespace nbase

#endif  // BASE_ENCRYPT_SHA256_H_

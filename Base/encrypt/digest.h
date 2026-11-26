// 摘要 / HMAC 通用封装（OpenSSL EVP）。
//
// 本文件是 encrypt/ 目录中所有校验算法的实现核心：md5.h、sha1.h、
// sha256.h、sha512.h、hmac_sha256.h 只是按算法名提供薄封装；需要其它
// 摘要算法时直接使用本文件的 HashAlgorithm 枚举，不必新增 EVP 调用代码。
//
// 输出统一为 CryptoBuffer，因此原始字节、十六进制文本、Base64 文本三种
// 形式都由同一个结果导出，见 crypto_buffer.h。

#ifndef BASE_ENCRYPT_DIGEST_H_
#define BASE_ENCRYPT_DIGEST_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>
#include <string>

namespace nbase {

enum class HashAlgorithm {
    kMd5,
    kSha1,
    kSha224,
    kSha256,
    kSha384,
    kSha512,
};

/// 算法名称（"MD5" / "SHA1" / "SHA224" ...）；未知算法返回 nullptr。
BASE_EXPORT const char* HashAlgorithmName(HashAlgorithm algorithm);

/// 摘要字节数；未知算法返回 0。
BASE_EXPORT size_t HashAlgorithmSize(HashAlgorithm algorithm);

/// 一次性摘要。成功时写入 digest 并返回 true；失败时不修改 digest。
BASE_EXPORT bool Digest(HashAlgorithm algorithm, const void* data, size_t size,
                        CryptoBuffer& digest);
BASE_EXPORT bool Digest(HashAlgorithm algorithm, const std::string& data,
                        CryptoBuffer& digest);

/// 一次性 HMAC。key 可为任意二进制（允许空 key，但空 key 没有安全强度）；
/// 成功时写入 mac 并返回 true；失败时不修改 mac。
BASE_EXPORT bool Hmac(HashAlgorithm algorithm, const void* key, size_t key_size,
                      const void* data, size_t size, CryptoBuffer& mac);
BASE_EXPORT bool Hmac(HashAlgorithm algorithm, const std::string& key,
                      const std::string& data, CryptoBuffer& mac);

}  // namespace nbase

#endif  // BASE_ENCRYPT_DIGEST_H_

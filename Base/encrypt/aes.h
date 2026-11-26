// AES 对称加密（OpenSSL EVP）。
//
// 支持 CBC 与 GCM 两种模式，密钥长度由 key_size 决定：
//   16 = AES-128，24 = AES-192，32 = AES-256。
//   - CBC：iv 必须 16 字节，默认 PKCS#7 填充（padding=false 时要求输入为
//     16 字节整数倍）；
//   - GCM：Aead，iv 推荐 12 字节（OpenSSL 允许其它长度），tag 固定 16 字节，
//     可附带 AAD。
//
// 输出为 CryptoBuffer，可取原始字节/十六进制/Base64。

#ifndef BASE_ENCRYPT_AES_H_
#define BASE_ENCRYPT_AES_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>

namespace nbase {

/// AES-CBC 加密。key_size 必须为 16/24/32；iv_size 必须为 16。
BASE_EXPORT bool AesCbcEncrypt(const void* key, size_t key_size,
                               const void* iv, size_t iv_size,
                               const void* plaintext, size_t size,
                               CryptoBuffer& ciphertext, bool padding = true);

/// AES-CBC 解密。padding 必须与加密时一致。
BASE_EXPORT bool AesCbcDecrypt(const void* key, size_t key_size,
                               const void* iv, size_t iv_size,
                               const void* ciphertext, size_t size,
                               CryptoBuffer& plaintext, bool padding = true);

/// AES-GCM 加密。key_size 必须为 16/24/32；iv_size 推荐 12；
/// tag 输出固定 16 字节；aad 可为空。
BASE_EXPORT bool AesGcmEncrypt(const void* key, size_t key_size,
                               const void* iv, size_t iv_size,
                               const void* plaintext, size_t size,
                               CryptoBuffer& ciphertext, CryptoBuffer& tag,
                               const void* aad = nullptr,
                               size_t aad_size = 0);

/// AES-GCM 解密。tag_size 必须为 16；tag 校验失败返回 false，
/// 且不修改 plaintext。
BASE_EXPORT bool AesGcmDecrypt(const void* key, size_t key_size,
                               const void* iv, size_t iv_size,
                               const void* ciphertext, size_t size,
                               const void* tag, size_t tag_size,
                               CryptoBuffer& plaintext,
                               const void* aad = nullptr,
                               size_t aad_size = 0);

}  // namespace nbase

#endif  // BASE_ENCRYPT_AES_H_

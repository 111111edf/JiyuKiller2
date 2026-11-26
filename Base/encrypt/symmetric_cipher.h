// 对称加密通用封装（OpenSSL EVP）。
//
// 本文件是 aes.h / des.h / chacha20.h 的实现核心：按 CipherAlgorithm 选择
// OpenSSL 算法名，并统一处理密钥/IV 校验、CBC 填充与 AEAD 的 AAD/tag。
//   - CBC：PKCS#7 填充，可由 padding 参数关闭；
//   - GCM / ChaCha20-Poly1305：AEAD，tag 固定 16 字节。
//
// 所有输出均为 CryptoBuffer，可取原始字节/十六进制/Base64，见 crypto_buffer.h。

#ifndef BASE_ENCRYPT_SYMMETRIC_CIPHER_H_
#define BASE_ENCRYPT_SYMMETRIC_CIPHER_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>

namespace nbase {

enum class CipherAlgorithm {
    kAes128Cbc,
    kAes192Cbc,
    kAes256Cbc,
    kAes128Gcm,
    kAes192Gcm,
    kAes256Gcm,
    kDesEde3Cbc,
    kChaCha20Poly1305,
};

/// 是否为 AEAD 算法（需要 tag）。
BASE_EXPORT bool CipherIsAead(CipherAlgorithm algorithm);

/// 算法要求的密钥字节数；未知算法返回 0。
BASE_EXPORT size_t CipherKeySize(CipherAlgorithm algorithm);

/// 算法的标准 IV / nonce 字节数；未知算法返回 0。
/// AES-GCM 也可传入其它长度（OpenSSL 支持，推荐 12）。
BASE_EXPORT size_t CipherIvSize(CipherAlgorithm algorithm);

/// 算法分组大小（GCM / ChaCha20 等流式算法返回 1）。
BASE_EXPORT size_t CipherBlockSize(CipherAlgorithm algorithm);

/// 一次性对称加密。padding 仅对 CBC 生效（true = PKCS#7）；AEAD 忽略该参数。
/// AEAD 算法必须传入 tag 输出（16 字节），aad 可为空。
BASE_EXPORT bool SymmetricEncrypt(CipherAlgorithm algorithm,
                                  const void* key, size_t key_size,
                                  const void* iv, size_t iv_size,
                                  const void* plaintext, size_t size,
                                  CryptoBuffer& ciphertext,
                                  CryptoBuffer* tag = nullptr,
                                  const void* aad = nullptr, size_t aad_size = 0,
                                  bool padding = true);

/// 一次性对称解密。AEAD 算法必须传入 16 字节 tag；
/// tag 校验失败返回 false，且不修改 plaintext。
BASE_EXPORT bool SymmetricDecrypt(CipherAlgorithm algorithm,
                                  const void* key, size_t key_size,
                                  const void* iv, size_t iv_size,
                                  const void* ciphertext, size_t size,
                                  CryptoBuffer& plaintext,
                                  const void* tag = nullptr, size_t tag_size = 0,
                                  const void* aad = nullptr, size_t aad_size = 0,
                                  bool padding = true);

}  // namespace nbase

#endif  // BASE_ENCRYPT_SYMMETRIC_CIPHER_H_

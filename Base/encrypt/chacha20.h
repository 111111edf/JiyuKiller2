// ChaCha20-Poly1305 AEAD 加密（OpenSSL EVP）。
//
// 密钥固定 32 字节，nonce 固定 12 字节，tag 固定 16 字节；可附带 AAD。
// 输出为 CryptoBuffer，可取原始字节/十六进制/Base64。

#ifndef BASE_ENCRYPT_CHACHA20_H_
#define BASE_ENCRYPT_CHACHA20_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>

namespace nbase {

/// ChaCha20-Poly1305 加密。key_size 必须为 32；nonce_size 必须为 12。
BASE_EXPORT bool ChaCha20Poly1305Encrypt(
    const void* key, size_t key_size, const void* nonce, size_t nonce_size,
    const void* plaintext, size_t size, CryptoBuffer& ciphertext,
    CryptoBuffer& tag, const void* aad = nullptr, size_t aad_size = 0);

/// ChaCha20-Poly1305 解密。tag_size 必须为 16；校验失败返回 false，
/// 且不修改 plaintext。
BASE_EXPORT bool ChaCha20Poly1305Decrypt(
    const void* key, size_t key_size, const void* nonce, size_t nonce_size,
    const void* ciphertext, size_t size, const void* tag, size_t tag_size,
    CryptoBuffer& plaintext, const void* aad = nullptr, size_t aad_size = 0);

}  // namespace nbase

#endif  // BASE_ENCRYPT_CHACHA20_H_

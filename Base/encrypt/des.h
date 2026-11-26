// 3DES（DES-EDE3）CBC 加密（OpenSSL EVP）。
//
// 密钥固定 24 字节，IV 固定 8 字节，默认 PKCS#7 填充。
//
// 安全提示：DES/3DES 已不安全，仅为兼容旧协议保留；新业务请使用
// aes.h 或 chacha20.h。本文件替换了原先自研的 yxDES 实现。

#ifndef BASE_ENCRYPT_DES_H_
#define BASE_ENCRYPT_DES_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>

namespace nbase {

/// 3DES-CBC 加密。key_size 必须为 24；iv_size 必须为 8。
BASE_EXPORT bool DesEde3CbcEncrypt(const void* key, size_t key_size,
                                   const void* iv, size_t iv_size,
                                   const void* plaintext, size_t size,
                                   CryptoBuffer& ciphertext,
                                   bool padding = true);

/// 3DES-CBC 解密。padding 必须与加密时一致。
BASE_EXPORT bool DesEde3CbcDecrypt(const void* key, size_t key_size,
                                   const void* iv, size_t iv_size,
                                   const void* ciphertext, size_t size,
                                   CryptoBuffer& plaintext,
                                   bool padding = true);

}  // namespace nbase

#endif  // BASE_ENCRYPT_DES_H_

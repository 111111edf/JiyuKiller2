#include "base/encrypt/des.h"

#include "base/encrypt/symmetric_cipher.h"

namespace nbase {

bool DesEde3CbcEncrypt(const void* key, size_t key_size, const void* iv,
                       size_t iv_size, const void* plaintext, size_t size,
                       CryptoBuffer& ciphertext, bool padding) {
    return SymmetricEncrypt(CipherAlgorithm::kDesEde3Cbc, key, key_size, iv,
                            iv_size, plaintext, size, ciphertext, nullptr,
                            nullptr, 0, padding);
}

bool DesEde3CbcDecrypt(const void* key, size_t key_size, const void* iv,
                       size_t iv_size, const void* ciphertext, size_t size,
                       CryptoBuffer& plaintext, bool padding) {
    return SymmetricDecrypt(CipherAlgorithm::kDesEde3Cbc, key, key_size, iv,
                            iv_size, ciphertext, size, plaintext, nullptr, 0,
                            nullptr, 0, padding);
}

}  // namespace nbase

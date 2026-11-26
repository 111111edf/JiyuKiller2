#include "base/encrypt/aes.h"

#include "base/encrypt/symmetric_cipher.h"

namespace nbase {
namespace {

bool AesCbcAlgorithm(size_t key_size, CipherAlgorithm& algorithm) {
    switch (key_size) {
    case 16:
        algorithm = CipherAlgorithm::kAes128Cbc;
        return true;
    case 24:
        algorithm = CipherAlgorithm::kAes192Cbc;
        return true;
    case 32:
        algorithm = CipherAlgorithm::kAes256Cbc;
        return true;
    default:
        return false;
    }
}

bool AesGcmAlgorithm(size_t key_size, CipherAlgorithm& algorithm) {
    switch (key_size) {
    case 16:
        algorithm = CipherAlgorithm::kAes128Gcm;
        return true;
    case 24:
        algorithm = CipherAlgorithm::kAes192Gcm;
        return true;
    case 32:
        algorithm = CipherAlgorithm::kAes256Gcm;
        return true;
    default:
        return false;
    }
}

}  // namespace

bool AesCbcEncrypt(const void* key, size_t key_size, const void* iv,
                   size_t iv_size, const void* plaintext, size_t size,
                   CryptoBuffer& ciphertext, bool padding) {
    CipherAlgorithm algorithm = CipherAlgorithm::kAes128Cbc;
    if (!AesCbcAlgorithm(key_size, algorithm)) {
        return false;
    }
    return SymmetricEncrypt(algorithm, key, key_size, iv, iv_size, plaintext,
                            size, ciphertext, nullptr, nullptr, 0, padding);
}

bool AesCbcDecrypt(const void* key, size_t key_size, const void* iv,
                   size_t iv_size, const void* ciphertext, size_t size,
                   CryptoBuffer& plaintext, bool padding) {
    CipherAlgorithm algorithm = CipherAlgorithm::kAes128Cbc;
    if (!AesCbcAlgorithm(key_size, algorithm)) {
        return false;
    }
    return SymmetricDecrypt(algorithm, key, key_size, iv, iv_size, ciphertext,
                            size, plaintext, nullptr, 0, nullptr, 0, padding);
}

bool AesGcmEncrypt(const void* key, size_t key_size, const void* iv,
                   size_t iv_size, const void* plaintext, size_t size,
                   CryptoBuffer& ciphertext, CryptoBuffer& tag,
                   const void* aad, size_t aad_size) {
    CipherAlgorithm algorithm = CipherAlgorithm::kAes128Gcm;
    if (!AesGcmAlgorithm(key_size, algorithm)) {
        return false;
    }
    return SymmetricEncrypt(algorithm, key, key_size, iv, iv_size, plaintext,
                            size, ciphertext, &tag, aad, aad_size, true);
}

bool AesGcmDecrypt(const void* key, size_t key_size, const void* iv,
                   size_t iv_size, const void* ciphertext, size_t size,
                   const void* tag, size_t tag_size, CryptoBuffer& plaintext,
                   const void* aad, size_t aad_size) {
    CipherAlgorithm algorithm = CipherAlgorithm::kAes128Gcm;
    if (!AesGcmAlgorithm(key_size, algorithm)) {
        return false;
    }
    return SymmetricDecrypt(algorithm, key, key_size, iv, iv_size, ciphertext,
                            size, plaintext, tag, tag_size, aad, aad_size,
                            true);
}

}  // namespace nbase

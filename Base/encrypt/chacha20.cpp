#include "base/encrypt/chacha20.h"

#include "base/encrypt/symmetric_cipher.h"

namespace nbase {

bool ChaCha20Poly1305Encrypt(const void* key, size_t key_size,
                             const void* nonce, size_t nonce_size,
                             const void* plaintext, size_t size,
                             CryptoBuffer& ciphertext, CryptoBuffer& tag,
                             const void* aad, size_t aad_size) {
    return SymmetricEncrypt(CipherAlgorithm::kChaCha20Poly1305, key, key_size,
                            nonce, nonce_size, plaintext, size, ciphertext,
                            &tag, aad, aad_size, true);
}

bool ChaCha20Poly1305Decrypt(const void* key, size_t key_size,
                             const void* nonce, size_t nonce_size,
                             const void* ciphertext, size_t size,
                             const void* tag, size_t tag_size,
                             CryptoBuffer& plaintext, const void* aad,
                             size_t aad_size) {
    return SymmetricDecrypt(CipherAlgorithm::kChaCha20Poly1305, key, key_size,
                            nonce, nonce_size, ciphertext, size,
                            plaintext, tag, tag_size, aad, aad_size, true);
}

}  // namespace nbase

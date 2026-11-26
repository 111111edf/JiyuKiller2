#include "base/encrypt/symmetric_cipher.h"

#include "base/encrypt/openssl_link.h"

#include <openssl/evp.h>

#include <algorithm>
#include <climits>
#include <limits>
#include <string>
#include <utility>

namespace nbase {
namespace {

constexpr size_t kAeadTagSize = 16;

class ScopedCipher {
public:
    explicit ScopedCipher(EVP_CIPHER* cipher) : cipher_(cipher) {}
    ~ScopedCipher() { EVP_CIPHER_free(cipher_); }

    ScopedCipher(const ScopedCipher&) = delete;
    ScopedCipher& operator=(const ScopedCipher&) = delete;

    EVP_CIPHER* get() const { return cipher_; }
    explicit operator bool() const { return cipher_ != nullptr; }

private:
    EVP_CIPHER* cipher_;
};

class ScopedCipherCtx {
public:
    explicit ScopedCipherCtx(EVP_CIPHER_CTX* ctx) : ctx_(ctx) {}
    ~ScopedCipherCtx() { EVP_CIPHER_CTX_free(ctx_); }

    ScopedCipherCtx(const ScopedCipherCtx&) = delete;
    ScopedCipherCtx& operator=(const ScopedCipherCtx&) = delete;

    EVP_CIPHER_CTX* get() const { return ctx_; }
    explicit operator bool() const { return ctx_ != nullptr; }

private:
    EVP_CIPHER_CTX* ctx_;
};

const char* CipherName(CipherAlgorithm algorithm) {
    switch (algorithm) {
    case CipherAlgorithm::kAes128Cbc:
        return "AES-128-CBC";
    case CipherAlgorithm::kAes192Cbc:
        return "AES-192-CBC";
    case CipherAlgorithm::kAes256Cbc:
        return "AES-256-CBC";
    case CipherAlgorithm::kAes128Gcm:
        return "AES-128-GCM";
    case CipherAlgorithm::kAes192Gcm:
        return "AES-192-GCM";
    case CipherAlgorithm::kAes256Gcm:
        return "AES-256-GCM";
    case CipherAlgorithm::kDesEde3Cbc:
        return "DES-EDE3-CBC";
    case CipherAlgorithm::kChaCha20Poly1305:
        return "ChaCha20-Poly1305";
    }
    return nullptr;
}

bool IsGcm(CipherAlgorithm algorithm) {
    return algorithm == CipherAlgorithm::kAes128Gcm ||
           algorithm == CipherAlgorithm::kAes192Gcm ||
           algorithm == CipherAlgorithm::kAes256Gcm;
}

bool IsCbc(CipherAlgorithm algorithm) {
    return algorithm == CipherAlgorithm::kAes128Cbc ||
           algorithm == CipherAlgorithm::kAes192Cbc ||
           algorithm == CipherAlgorithm::kAes256Cbc ||
           algorithm == CipherAlgorithm::kDesEde3Cbc;
}

// 校验所有算法共有的参数；data 是明文或密文。
bool ValidateArguments(CipherAlgorithm algorithm, const void* key,
                       size_t key_size, const void* iv, size_t iv_size,
                       const void* data, size_t size) {
    const size_t expected_key_size = CipherKeySize(algorithm);
    if (expected_key_size == 0 || key == nullptr ||
        key_size != expected_key_size) {
        return false;
    }
    if (iv == nullptr || iv_size == 0 ||
        iv_size > static_cast<size_t>(INT_MAX)) {
        return false;
    }
    if (data == nullptr && size != 0) {
        return false;
    }
    if (IsCbc(algorithm)) {
        // CBC 要求 IV 等于分组长度。
        return iv_size == CipherBlockSize(algorithm);
    }
    if (algorithm == CipherAlgorithm::kChaCha20Poly1305) {
        return iv_size == 12;
    }
    // AES-GCM 允许 1..INT_MAX 字节的 IV，常规取 12 字节。
    return true;
}

bool SetAeadIvLength(EVP_CIPHER_CTX* ctx, CipherAlgorithm algorithm,
                     size_t iv_size) {
    if (!IsGcm(algorithm)) {
        return true;
    }
    return EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN,
                               static_cast<int>(iv_size), nullptr) == 1;
}

// 输出缓冲区上界：按 INT_MAX 分段喂给 EVP_*Update，每段最坏膨胀一个分组。
// 计算溢出时返回 0（调用方据此失败，不会分配错误大小）。
size_t UpperBoundSize(size_t size, size_t block_size) {
    const size_t chunks =
        size == 0 ? 1 : (size / INT_MAX + (size % INT_MAX != 0 ? 1 : 0));
    const size_t limit = std::numeric_limits<size_t>::max();
    if (block_size > (limit - kAeadTagSize) / chunks) {
        return 0;
    }
    const size_t overhead = block_size * chunks + kAeadTagSize;
    if (size > limit - overhead) {
        return 0;
    }
    return size + overhead;
}

// AEAD 的附加认证数据：out 传 NULL 表示这段数据只参与认证。
bool UpdateAad(EVP_CIPHER_CTX* ctx, bool encrypt, const void* aad,
               size_t aad_size) {
    if (aad_size == 0) {
        return true;
    }
    const unsigned char* bytes = static_cast<const unsigned char*>(aad);
    size_t offset = 0;
    while (offset < aad_size) {
        const int chunk = static_cast<int>(
            std::min<size_t>(aad_size - offset, INT_MAX));
        int out_length = 0;
        const int result =
            encrypt ? EVP_EncryptUpdate(ctx, nullptr, &out_length,
                                        bytes + offset, chunk)
                    : EVP_DecryptUpdate(ctx, nullptr, &out_length,
                                        bytes + offset, chunk);
        if (result != 1) {
            return false;
        }
        offset += static_cast<size_t>(chunk);
    }
    return true;
}

}  // namespace

bool CipherIsAead(CipherAlgorithm algorithm) {
    return IsGcm(algorithm) || algorithm == CipherAlgorithm::kChaCha20Poly1305;
}

size_t CipherKeySize(CipherAlgorithm algorithm) {
    switch (algorithm) {
    case CipherAlgorithm::kAes128Cbc:
    case CipherAlgorithm::kAes128Gcm:
        return 16;
    case CipherAlgorithm::kAes192Cbc:
    case CipherAlgorithm::kAes192Gcm:
        return 24;
    case CipherAlgorithm::kAes256Cbc:
    case CipherAlgorithm::kAes256Gcm:
        return 32;
    case CipherAlgorithm::kDesEde3Cbc:
        return 24;
    case CipherAlgorithm::kChaCha20Poly1305:
        return 32;
    }
    return 0;
}

size_t CipherIvSize(CipherAlgorithm algorithm) {
    switch (algorithm) {
    case CipherAlgorithm::kAes128Cbc:
    case CipherAlgorithm::kAes192Cbc:
    case CipherAlgorithm::kAes256Cbc:
        return 16;
    case CipherAlgorithm::kAes128Gcm:
    case CipherAlgorithm::kAes192Gcm:
    case CipherAlgorithm::kAes256Gcm:
        return 12;
    case CipherAlgorithm::kDesEde3Cbc:
        return 8;
    case CipherAlgorithm::kChaCha20Poly1305:
        return 12;
    }
    return 0;
}

size_t CipherBlockSize(CipherAlgorithm algorithm) {
    if (IsCbc(algorithm)) {
        return algorithm == CipherAlgorithm::kDesEde3Cbc ? 8 : 16;
    }
    return 1;
}

bool SymmetricEncrypt(CipherAlgorithm algorithm, const void* key,
                      size_t key_size, const void* iv, size_t iv_size,
                      const void* plaintext, size_t size,
                      CryptoBuffer& ciphertext, CryptoBuffer* tag,
                      const void* aad, size_t aad_size, bool padding) {
    if (!ValidateArguments(algorithm, key, key_size, iv, iv_size, plaintext,
                           size)) {
        return false;
    }
    const bool aead = CipherIsAead(algorithm);
    if (aead && tag == nullptr) {
        return false;
    }
    if (aad == nullptr && aad_size != 0) {
        return false;
    }

    ScopedCipher cipher(EVP_CIPHER_fetch(nullptr, CipherName(algorithm), nullptr));
    if (!cipher) {
        return false;
    }

    ScopedCipherCtx ctx(EVP_CIPHER_CTX_new());
    if (!ctx) {
        return false;
    }

    if (EVP_EncryptInit_ex(ctx.get(), cipher.get(), nullptr, nullptr, nullptr) !=
        1) {
        return false;
    }
    if (!aead &&
        EVP_CIPHER_CTX_set_padding(ctx.get(), padding ? 1 : 0) != 1) {
        return false;
    }
    if (!SetAeadIvLength(ctx.get(), algorithm, iv_size)) {
        return false;
    }
    if (EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr,
                           static_cast<const unsigned char*>(key),
                           static_cast<const unsigned char*>(iv)) != 1) {
        return false;
    }

    if (!UpdateAad(ctx.get(), true, aad, aad_size)) {
        return false;
    }

    std::string output(UpperBoundSize(size, CipherBlockSize(algorithm)), '\0');
    if (output.empty()) {
        return false;
    }
    size_t total = 0;
    size_t offset = 0;
    const unsigned char* input = static_cast<const unsigned char*>(plaintext);
    while (offset < size) {
        const int chunk =
            static_cast<int>(std::min<size_t>(size - offset, INT_MAX));
        int written = 0;
        if (EVP_EncryptUpdate(
                ctx.get(), reinterpret_cast<unsigned char*>(&output[total]),
                &written, input + offset, chunk) != 1) {
            return false;
        }
        total += static_cast<size_t>(written);
        offset += static_cast<size_t>(chunk);
    }

    int written = 0;
    if (EVP_EncryptFinal_ex(
            ctx.get(), reinterpret_cast<unsigned char*>(&output[total]),
            &written) != 1) {
        return false;
    }
    total += static_cast<size_t>(written);
    output.resize(total);

    if (aead) {
        unsigned char tag_bytes[kAeadTagSize];
        if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_GET_TAG,
                                static_cast<int>(kAeadTagSize),
                                tag_bytes) != 1) {
            return false;
        }
        tag->Assign(tag_bytes, kAeadTagSize);
    }

    ciphertext.Assign(std::move(output));
    return true;
}

bool SymmetricDecrypt(CipherAlgorithm algorithm, const void* key,
                      size_t key_size, const void* iv, size_t iv_size,
                      const void* ciphertext, size_t size,
                      CryptoBuffer& plaintext, const void* tag, size_t tag_size,
                      const void* aad, size_t aad_size, bool padding) {
    if (!ValidateArguments(algorithm, key, key_size, iv, iv_size, ciphertext,
                           size)) {
        return false;
    }
    const bool aead = CipherIsAead(algorithm);
    if (aead && (tag == nullptr || tag_size != kAeadTagSize)) {
        return false;
    }
    if (aad == nullptr && aad_size != 0) {
        return false;
    }

    ScopedCipher cipher(EVP_CIPHER_fetch(nullptr, CipherName(algorithm), nullptr));
    if (!cipher) {
        return false;
    }

    ScopedCipherCtx ctx(EVP_CIPHER_CTX_new());
    if (!ctx) {
        return false;
    }

    if (EVP_DecryptInit_ex(ctx.get(), cipher.get(), nullptr, nullptr, nullptr) !=
        1) {
        return false;
    }
    if (!aead &&
        EVP_CIPHER_CTX_set_padding(ctx.get(), padding ? 1 : 0) != 1) {
        return false;
    }
    if (!SetAeadIvLength(ctx.get(), algorithm, iv_size)) {
        return false;
    }
    if (EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr,
                           static_cast<const unsigned char*>(key),
                           static_cast<const unsigned char*>(iv)) != 1) {
        return false;
    }

    if (!UpdateAad(ctx.get(), false, aad, aad_size)) {
        return false;
    }

    std::string output(UpperBoundSize(size, CipherBlockSize(algorithm)), '\0');
    if (output.empty()) {
        return false;
    }
    size_t total = 0;
    size_t offset = 0;
    const unsigned char* input = static_cast<const unsigned char*>(ciphertext);
    while (offset < size) {
        const int chunk =
            static_cast<int>(std::min<size_t>(size - offset, INT_MAX));
        int written = 0;
        if (EVP_DecryptUpdate(
                ctx.get(), reinterpret_cast<unsigned char*>(&output[total]),
                &written, input + offset, chunk) != 1) {
            return false;
        }
        total += static_cast<size_t>(written);
        offset += static_cast<size_t>(chunk);
    }

    if (aead &&
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_AEAD_SET_TAG,
                            static_cast<int>(kAeadTagSize),
                            const_cast<unsigned char*>(
                                static_cast<const unsigned char*>(tag))) != 1) {
        return false;
    }

    int written = 0;
    if (EVP_DecryptFinal_ex(
            ctx.get(), reinterpret_cast<unsigned char*>(&output[total]),
            &written) != 1) {
        return false;
    }
    total += static_cast<size_t>(written);
    output.resize(total);

    plaintext.Assign(std::move(output));
    return true;
}

}  // namespace nbase

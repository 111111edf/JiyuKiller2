#include "base/encrypt/digest.h"

#include "base/encrypt/openssl_link.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>

#include <climits>

namespace nbase {
namespace {

// EVP_MD 由 EVP_MD_fetch 返回，需要 EVP_MD_free 释放。
class ScopedMd {
public:
    explicit ScopedMd(EVP_MD* md) : md_(md) {}
    ~ScopedMd() { EVP_MD_free(md_); }

    ScopedMd(const ScopedMd&) = delete;
    ScopedMd& operator=(const ScopedMd&) = delete;

    const EVP_MD* get() const { return md_; }
    explicit operator bool() const { return md_ != nullptr; }

private:
    EVP_MD* md_;
};

EVP_MD* FetchMd(HashAlgorithm algorithm) {
    const char* name = HashAlgorithmName(algorithm);
    if (name == nullptr) {
        return nullptr;
    }
    return EVP_MD_fetch(nullptr, name, nullptr);
}

bool DigestImpl(HashAlgorithm algorithm, const void* data, size_t size,
                CryptoBuffer& digest) {
    if (data == nullptr && size != 0) {
        return false;
    }

    ScopedMd md(FetchMd(algorithm));
    if (!md) {
        return false;
    }

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (ctx == nullptr) {
        return false;
    }

    bool ok = EVP_DigestInit_ex(ctx, md.get(), nullptr) == 1 &&
              EVP_DigestUpdate(ctx, data != nullptr ? data : "", size) == 1;

    unsigned char buffer[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    if (ok) {
        ok = EVP_DigestFinal_ex(ctx, buffer, &length) == 1 && length > 0;
    }
    EVP_MD_CTX_free(ctx);

    if (!ok) {
        return false;
    }
    digest.Assign(buffer, length);
    return true;
}

bool HmacImpl(HashAlgorithm algorithm, const void* key, size_t key_size,
              const void* data, size_t size, CryptoBuffer& mac) {
    if ((key == nullptr && key_size != 0) || (data == nullptr && size != 0)) {
        return false;
    }
    if (key_size > static_cast<size_t>(INT_MAX)) {
        return false;
    }

    ScopedMd md(FetchMd(algorithm));
    if (!md) {
        return false;
    }

    unsigned char buffer[EVP_MAX_MD_SIZE];
    unsigned int length = 0;
    const unsigned char* result = HMAC(
        md.get(), key != nullptr ? key : "", static_cast<int>(key_size),
        static_cast<const unsigned char*>(data != nullptr ? data : ""), size,
        buffer, &length);
    if (result == nullptr || length == 0) {
        return false;
    }
    mac.Assign(buffer, length);
    return true;
}

}  // namespace

const char* HashAlgorithmName(HashAlgorithm algorithm) {
    switch (algorithm) {
    case HashAlgorithm::kMd5:
        return "MD5";
    case HashAlgorithm::kSha1:
        return "SHA1";
    case HashAlgorithm::kSha224:
        return "SHA224";
    case HashAlgorithm::kSha256:
        return "SHA256";
    case HashAlgorithm::kSha384:
        return "SHA384";
    case HashAlgorithm::kSha512:
        return "SHA512";
    }
    return nullptr;
}

size_t HashAlgorithmSize(HashAlgorithm algorithm) {
    switch (algorithm) {
    case HashAlgorithm::kMd5:
        return 16;
    case HashAlgorithm::kSha1:
        return 20;
    case HashAlgorithm::kSha224:
        return 28;
    case HashAlgorithm::kSha256:
        return 32;
    case HashAlgorithm::kSha384:
        return 48;
    case HashAlgorithm::kSha512:
        return 64;
    }
    return 0;
}

bool Digest(HashAlgorithm algorithm, const void* data, size_t size,
            CryptoBuffer& digest) {
    return DigestImpl(algorithm, data, size, digest);
}

bool Digest(HashAlgorithm algorithm, const std::string& data,
            CryptoBuffer& digest) {
    return DigestImpl(algorithm, data.data(), data.size(), digest);
}

bool Hmac(HashAlgorithm algorithm, const void* key, size_t key_size,
          const void* data, size_t size, CryptoBuffer& mac) {
    return HmacImpl(algorithm, key, key_size, data, size, mac);
}

bool Hmac(HashAlgorithm algorithm, const std::string& key,
          const std::string& data, CryptoBuffer& mac) {
    return HmacImpl(algorithm, key.data(), key.size(), data.data(), data.size(),
                    mac);
}

}  // namespace nbase

#include "base/encrypt/hmac_sha256.h"

#include "base/encrypt/digest.h"

namespace nbase {

bool HmacSha256(const void* key, size_t key_size, const void* data, size_t size,
                CryptoBuffer& mac) {
    return Hmac(HashAlgorithm::kSha256, key, key_size, data, size, mac);
}

bool HmacSha256(const std::string& key, const std::string& data,
                CryptoBuffer& mac) {
    return Hmac(HashAlgorithm::kSha256, key, data, mac);
}

}  // namespace nbase

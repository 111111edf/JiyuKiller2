#include "base/encrypt/sha256.h"

#include "base/encrypt/digest.h"

namespace nbase {

bool Sha256(const void* data, size_t size, CryptoBuffer& digest) {
    return Digest(HashAlgorithm::kSha256, data, size, digest);
}

bool Sha256(const std::string& data, CryptoBuffer& digest) {
    return Digest(HashAlgorithm::kSha256, data, digest);
}

}  // namespace nbase

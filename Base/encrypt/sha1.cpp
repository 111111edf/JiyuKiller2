#include "base/encrypt/sha1.h"

#include "base/encrypt/digest.h"

namespace nbase {

bool Sha1(const void* data, size_t size, CryptoBuffer& digest) {
    return Digest(HashAlgorithm::kSha1, data, size, digest);
}

bool Sha1(const std::string& data, CryptoBuffer& digest) {
    return Digest(HashAlgorithm::kSha1, data, digest);
}

}  // namespace nbase

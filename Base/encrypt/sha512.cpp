#include "base/encrypt/sha512.h"

#include "base/encrypt/digest.h"

namespace nbase {

bool Sha512(const void* data, size_t size, CryptoBuffer& digest) {
    return Digest(HashAlgorithm::kSha512, data, size, digest);
}

bool Sha512(const std::string& data, CryptoBuffer& digest) {
    return Digest(HashAlgorithm::kSha512, data, digest);
}

}  // namespace nbase

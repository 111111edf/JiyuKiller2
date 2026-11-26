#include "base/encrypt/md5.h"

#include "base/encrypt/digest.h"

namespace nbase {

bool Md5(const void* data, size_t size, CryptoBuffer& digest) {
    return Digest(HashAlgorithm::kMd5, data, size, digest);
}

bool Md5(const std::string& data, CryptoBuffer& digest) {
    return Digest(HashAlgorithm::kMd5, data, digest);
}

}  // namespace nbase

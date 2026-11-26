#include "base/encrypt/crypto_buffer.h"

#include "base/util/base64.h"
#include "base/util/string_util.h"

#include <utility>

namespace nbase {

CryptoBuffer::CryptoBuffer(std::string bytes)
    : bytes_(std::move(bytes)) {}

CryptoBuffer::CryptoBuffer(const void* data, size_t size) {
    Assign(data, size);
}

void CryptoBuffer::Assign(const void* data, size_t size) {
    if (size == 0 || data == nullptr) {
        bytes_.clear();
        return;
    }
    bytes_.assign(static_cast<const char*>(data), size);
}

void CryptoBuffer::Assign(std::string bytes) {
    bytes_ = std::move(bytes);
}

std::string CryptoBuffer::Hex() const {
    return nbase::BinaryToHexString(bytes_);
}

std::string CryptoBuffer::Base64() const {
    std::string encoded;
    if (!nbase::Base64Encode(bytes_, &encoded)) {
        encoded.clear();
    }
    return encoded;
}

}  // namespace nbase

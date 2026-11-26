// 密码学二进制数据容器（摘要、密文、tag、密钥等）。
//
// 内部只保存原始字节；十六进制与 Base64 文本按需生成，分别复用
// nbase::BinaryToHexString（util/string_util.h）与 nbase::Base64Encode
// （util/base64.h），不重复实现编码轮子。

#ifndef BASE_ENCRYPT_CRYPTO_BUFFER_H_
#define BASE_ENCRYPT_CRYPTO_BUFFER_H_

#include "base/base_export.h"

#include <cstddef>
#include <string>

namespace nbase {

class BASE_EXPORT CryptoBuffer {
public:
    CryptoBuffer() = default;
    /// 接管已有字节。
    explicit CryptoBuffer(std::string bytes);
    /// 拷贝一段二进制数据；data 为空且 size 为 0 时得到空缓冲区。
    CryptoBuffer(const void* data, size_t size);

    bool                  Empty() const { return bytes_.empty(); }
    size_t                Size() const { return bytes_.size(); }
    const std::string&    Bytes() const { return bytes_; }

    /// 小写十六进制文本（复用 BinaryToHexString）。
    std::string Hex() const;
    /// 标准 Base64 文本，带 '=' 填充（复用 Base64Encode）；编码失败返回空串。
    std::string Base64() const;

    /// 清空内容。
    void Clear() { bytes_.clear(); }
    /// 拷贝一段二进制数据。
    void Assign(const void* data, size_t size);
    /// 接管已有字节。
    void Assign(std::string bytes);
    void Swap(CryptoBuffer& other) { bytes_.swap(other.bytes_); }

private:
    std::string bytes_;
};

}  // namespace nbase

#endif  // BASE_ENCRYPT_CRYPTO_BUFFER_H_

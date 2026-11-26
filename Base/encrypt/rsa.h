// RSA 非对称加密（OpenSSL EVP_PKEY）。
//
// 支持从 PEM / DER 载入公钥（SubjectPublicKeyInfo）和私钥（PKCS#8 或传统
// RSA 私钥），支持 PKCS#1 v1.5、OAEP-SHA1、OAEP-SHA256 三种填充。
//
// RSA 单块可加密的明文长度受密钥长度限制（见 MaxPlaintextSize）。加密大块
// 数据请使用混合方案：随机对称密钥加密数据，再用 RSA 加密该密钥；本类不会
// 自动分块，以免产生不明确的协议语义。
//
// 私钥 PEM 支持口令（passphrase）。未提供口令且私钥已加密时直接失败，
// 不会回落到控制台提示。

#ifndef BASE_ENCRYPT_RSA_H_
#define BASE_ENCRYPT_RSA_H_

#include "base/base_export.h"
#include "base/encrypt/crypto_buffer.h"

#include <cstddef>
#include <memory>
#include <string>

namespace nbase {

enum class RsaPadding {
    kPkcs1,       // RSA_PKCS1_PADDING，兼容旧协议
    kOaepSha1,    // RSA_PKCS1_OAEP_PADDING + SHA-1 / MGF1-SHA1
    kOaepSha256,  // RSA_PKCS1_OAEP_PADDING + SHA-256 / MGF1-SHA256（推荐）
};

class BASE_EXPORT RsaKey {
public:
    RsaKey();
    ~RsaKey();

    RsaKey(RsaKey&&) noexcept;
    RsaKey& operator=(RsaKey&&) noexcept;

    RsaKey(const RsaKey&) = delete;
    RsaKey& operator=(const RsaKey&) = delete;

    // ---------------------------- 载入 ----------------------------
    /// 载入 PEM 公钥（"PUBLIC KEY"，SubjectPublicKeyInfo）。
    bool LoadPublicKeyPem(const std::string& pem);
    /// 载入 DER 公钥（SubjectPublicKeyInfo）。
    bool LoadPublicKeyDer(const void* der, size_t size);
    /// 按内容自动识别 PEM / DER 并载入公钥。
    bool LoadPublicKeyFile(const std::string& path);

    /// 载入 PEM 私钥；passphrase 仅用于加密的私钥。
    bool LoadPrivateKeyPem(const std::string& pem,
                           const char* passphrase = nullptr);
    /// 载入 DER 私钥（PKCS#8 或传统格式）；passphrase 仅用于加密的 PKCS#8。
    bool LoadPrivateKeyDer(const void* der, size_t size,
                           const char* passphrase = nullptr);
    /// 按内容自动识别 PEM / DER 并载入私钥。
    bool LoadPrivateKeyFile(const std::string& path,
                            const char* passphrase = nullptr);

    /// 释放当前密钥。
    void Reset();

    /// 是否已载入公钥（载入私钥后同样返回 true）。
    bool HasPublicKey() const;
    /// 是否已载入私钥（可用于解密）。
    bool HasPrivateKey() const;

    /// 模数字节数；未载入密钥返回 0。
    size_t KeySize() const;
    /// 指定填充方式下单块可加密的最大明文字节数；未载入密钥返回 0。
    size_t MaxPlaintextSize(RsaPadding padding) const;

    // ---------------------------- 加解密 ----------------------------
    /// 公钥加密。失败返回 false 且不修改 ciphertext。
    bool Encrypt(const void* plaintext, size_t size, CryptoBuffer& ciphertext,
                 RsaPadding padding = RsaPadding::kOaepSha256) const;
    /// 私钥解密。失败返回 false 且不修改 plaintext。
    bool Decrypt(const void* ciphertext, size_t size, CryptoBuffer& plaintext,
                 RsaPadding padding = RsaPadding::kOaepSha256) const;

    /// 最近一次失败原因（OpenSSL 错误队列文本）。
    std::string LastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nbase

#endif  // BASE_ENCRYPT_RSA_H_

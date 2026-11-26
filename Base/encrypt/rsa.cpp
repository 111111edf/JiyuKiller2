#include "base/encrypt/rsa.h"

#include "base/encrypt/openssl_link.h"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

#include <climits>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace nbase {
namespace {

// 固定长度口令回调。提供它而不是 nullptr，可避免 OpenSSL 在私钥加密时
// 回落到控制台提示。
int PasswordCallback(char* buffer, int size, int /*rwflag*/, void* userdata) {
    const char* passphrase = static_cast<const char*>(userdata);
    if (passphrase == nullptr || buffer == nullptr || size <= 0) {
        return 0;
    }
    const size_t length = std::strlen(passphrase);
    const size_t written =
        length < static_cast<size_t>(size) ? length : static_cast<size_t>(size);
    std::memcpy(buffer, passphrase, written);
    return static_cast<int>(written);
}

std::string CollectErrors(const char* prefix) {
    std::string message = prefix != nullptr ? prefix : "RSA error";
    bool any = false;
    unsigned long code = 0;
    for (int i = 0; i < 8 && (code = ERR_get_error()) != 0; ++i) {
        char buffer[256] = {0};
        ERR_error_string_n(code, buffer, sizeof(buffer));
        message += any ? "; " : ": ";
        message += buffer;
        any = true;
    }
    if (!any) {
        message += ": unknown OpenSSL error";
    }
    return message;
}

bool ReadFile(const std::string& path, std::string& content) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    content.assign(std::istreambuf_iterator<char>(file),
                   std::istreambuf_iterator<char>());
    return true;
}

bool LooksLikePem(const std::string& data) {
    return data.find("-----BEGIN") != std::string::npos;
}

int RsaPaddingMode(RsaPadding padding) {
    switch (padding) {
    case RsaPadding::kPkcs1:
        return RSA_PKCS1_PADDING;
    case RsaPadding::kOaepSha1:
    case RsaPadding::kOaepSha256:
        return RSA_PKCS1_OAEP_PADDING;
    }
    return -1;
}

const EVP_MD* RsaOaepMd(RsaPadding padding) {
    switch (padding) {
    case RsaPadding::kOaepSha1:
        return EVP_sha1();
    case RsaPadding::kOaepSha256:
        return EVP_sha256();
    default:
        return nullptr;
    }
}

// 在 EVP_PKEY_CTX 上应用填充参数；返回 false 表示参数非法。
bool ApplyPadding(EVP_PKEY_CTX* ctx, RsaPadding padding) {
    const int mode = RsaPaddingMode(padding);
    if (ctx == nullptr || mode < 0) {
        return false;
    }
    if (EVP_PKEY_CTX_set_rsa_padding(ctx, mode) <= 0) {
        return false;
    }
    const EVP_MD* md = RsaOaepMd(padding);
    if (md != nullptr) {
        if (EVP_PKEY_CTX_set_rsa_oaep_md(ctx, md) <= 0) {
            return false;
        }
        if (EVP_PKEY_CTX_set_rsa_mgf1_md(ctx, md) <= 0) {
            return false;
        }
    }
    return true;
}

}  // namespace

struct RsaKey::Impl {
    EVP_PKEY* key = nullptr;
    bool has_private = false;
    std::string error;

    ~Impl() { EVP_PKEY_free(key); }

    bool Fail(const char* prefix) {
        error = CollectErrors(prefix);
        return false;
    }

    bool Adopt(EVP_PKEY* new_key, bool private_key) {
        if (new_key == nullptr) {
            return false;
        }
        if (EVP_PKEY_is_a(new_key, "RSA") != 1) {
            EVP_PKEY_free(new_key);
            error = "loaded key is not an RSA key";
            return false;
        }
        EVP_PKEY_free(key);
        key = new_key;
        has_private = private_key;
        error.clear();
        return true;
    }

    void Reset() {
        EVP_PKEY_free(key);
        key = nullptr;
        has_private = false;
        error.clear();
    }
};

RsaKey::RsaKey() : impl_(new Impl()) {}

RsaKey::~RsaKey() = default;

RsaKey::RsaKey(RsaKey&&) noexcept = default;

RsaKey& RsaKey::operator=(RsaKey&&) noexcept = default;

bool RsaKey::LoadPublicKeyPem(const std::string& pem) {
    if (!impl_) {
        return false;
    }
    if (pem.empty() || pem.size() > static_cast<size_t>(INT_MAX)) {
        impl_->error = "RSA public key PEM is empty or too large";
        return false;
    }
    ERR_clear_error();
    BIO* bio = BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size()));
    if (bio == nullptr) {
        return impl_->Fail("allocating RSA public key BIO failed");
    }
    EVP_PKEY* key = PEM_read_bio_PUBKEY(bio, nullptr, nullptr, nullptr);
    BIO_free(bio);
    if (key == nullptr) {
        return impl_->Fail("reading RSA public key PEM failed");
    }
    return impl_->Adopt(key, false);
}

bool RsaKey::LoadPublicKeyDer(const void* der, size_t size) {
    if (!impl_) {
        return false;
    }
    if (der == nullptr || size == 0 || size > static_cast<size_t>(LONG_MAX)) {
        impl_->error = "RSA public key DER is empty or too large";
        return false;
    }
    ERR_clear_error();
    const unsigned char* cursor = static_cast<const unsigned char*>(der);
    EVP_PKEY* key = d2i_PUBKEY(nullptr, &cursor, static_cast<long>(size));
    if (key == nullptr) {
        return impl_->Fail("reading RSA public key DER failed");
    }
    return impl_->Adopt(key, false);
}

bool RsaKey::LoadPublicKeyFile(const std::string& path) {
    if (!impl_) {
        return false;
    }
    std::string content;
    if (!ReadFile(path, content)) {
        impl_->error = "reading RSA public key file failed: " + path;
        return false;
    }
    if (LooksLikePem(content)) {
        return LoadPublicKeyPem(content);
    }
    return LoadPublicKeyDer(content.data(), content.size());
}

bool RsaKey::LoadPrivateKeyPem(const std::string& pem,
                               const char* passphrase) {
    if (!impl_) {
        return false;
    }
    if (pem.empty() || pem.size() > static_cast<size_t>(INT_MAX)) {
        impl_->error = "RSA private key PEM is empty or too large";
        return false;
    }
    ERR_clear_error();
    BIO* bio = BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size()));
    if (bio == nullptr) {
        return impl_->Fail("allocating RSA private key BIO failed");
    }
    EVP_PKEY* key = PEM_read_bio_PrivateKey(
        bio, nullptr, &PasswordCallback, const_cast<char*>(passphrase));
    BIO_free(bio);
    if (key == nullptr) {
        return impl_->Fail("reading RSA private key PEM failed");
    }
    return impl_->Adopt(key, true);
}

bool RsaKey::LoadPrivateKeyDer(const void* der, size_t size,
                               const char* passphrase) {
    if (!impl_) {
        return false;
    }
    if (der == nullptr || size == 0 || size > static_cast<size_t>(LONG_MAX)) {
        impl_->error = "RSA private key DER is empty or too large";
        return false;
    }
    ERR_clear_error();
    const unsigned char* cursor = static_cast<const unsigned char*>(der);
    EVP_PKEY* key =
        d2i_AutoPrivateKey(nullptr, &cursor, static_cast<long>(size));

    // 加密的 PKCS#8 DER 需要单独的解码入口。
    if (key == nullptr && passphrase != nullptr &&
        size <= static_cast<size_t>(INT_MAX)) {
        ERR_clear_error();
        BIO* bio = BIO_new_mem_buf(der, static_cast<int>(size));
        if (bio != nullptr) {
            key = d2i_PKCS8PrivateKey_bio(
                bio, nullptr, &PasswordCallback, const_cast<char*>(passphrase));
            BIO_free(bio);
        }
    }

    if (key == nullptr) {
        return impl_->Fail("reading RSA private key DER failed");
    }
    return impl_->Adopt(key, true);
}

bool RsaKey::LoadPrivateKeyFile(const std::string& path,
                                const char* passphrase) {
    if (!impl_) {
        return false;
    }
    std::string content;
    if (!ReadFile(path, content)) {
        impl_->error = "reading RSA private key file failed: " + path;
        return false;
    }
    if (LooksLikePem(content)) {
        return LoadPrivateKeyPem(content, passphrase);
    }
    return LoadPrivateKeyDer(content.data(), content.size(), passphrase);
}

void RsaKey::Reset() {
    if (impl_) {
        impl_->Reset();
    }
}

bool RsaKey::HasPublicKey() const {
    return impl_ && impl_->key != nullptr;
}

bool RsaKey::HasPrivateKey() const {
    return impl_ && impl_->has_private;
}

size_t RsaKey::KeySize() const {
    if (!impl_ || impl_->key == nullptr) {
        return 0;
    }
    const int size = EVP_PKEY_get_size(impl_->key);
    return size > 0 ? static_cast<size_t>(size) : 0;
}

size_t RsaKey::MaxPlaintextSize(RsaPadding padding) const {
    const size_t key_size = KeySize();
    if (key_size == 0) {
        return 0;
    }
    switch (padding) {
    case RsaPadding::kPkcs1:
        return key_size > 11 ? key_size - 11 : 0;
    case RsaPadding::kOaepSha1:
        return key_size > 42 ? key_size - 42 : 0;  // 2 * 20 + 2
    case RsaPadding::kOaepSha256:
        return key_size > 66 ? key_size - 66 : 0;  // 2 * 32 + 2
    }
    return 0;
}

bool RsaKey::Encrypt(const void* plaintext, size_t size,
                     CryptoBuffer& ciphertext, RsaPadding padding) const {
    if (!impl_ || impl_->key == nullptr) {
        return false;
    }
    if (plaintext == nullptr && size != 0) {
        impl_->error = "RSA plaintext is null";
        return false;
    }
    const size_t max_size = MaxPlaintextSize(padding);
    if (max_size == 0 || size > max_size) {
        impl_->error = "RSA plaintext is too long for the selected padding";
        return false;
    }

    ERR_clear_error();
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new(impl_->key, nullptr);
    if (ctx == nullptr) {
        return impl_->Fail("allocating RSA encryption context failed");
    }

    static const unsigned char kEmptyInput = 0;
    const unsigned char* input =
        plaintext != nullptr ? static_cast<const unsigned char*>(plaintext)
                             : &kEmptyInput;

    bool ok = EVP_PKEY_encrypt_init(ctx) > 0 && ApplyPadding(ctx, padding);
    size_t out_length = 0;
    if (ok) {
        ok = EVP_PKEY_encrypt(ctx, nullptr, &out_length, input, size) > 0 &&
             out_length > 0;
    }

    std::string output;
    if (ok) {
        output.resize(out_length);
        ok = EVP_PKEY_encrypt(
                 ctx, reinterpret_cast<unsigned char*>(&output[0]),
                 &out_length, input, size) > 0;
    }
    EVP_PKEY_CTX_free(ctx);

    if (!ok) {
        return impl_->Fail("RSA encryption failed");
    }
    output.resize(out_length);
    ciphertext.Assign(std::move(output));
    impl_->error.clear();
    return true;
}

bool RsaKey::Decrypt(const void* ciphertext, size_t size,
                     CryptoBuffer& plaintext, RsaPadding padding) const {
    if (!impl_ || !impl_->has_private || impl_->key == nullptr) {
        return false;
    }
    if (ciphertext == nullptr || size == 0) {
        impl_->error = "RSA ciphertext is empty";
        return false;
    }
    if (size != KeySize()) {
        impl_->error = "RSA ciphertext length does not match the key size";
        return false;
    }

    ERR_clear_error();
    EVP_PKEY_CTX* ctx = EVP_PKEY_CTX_new(impl_->key, nullptr);
    if (ctx == nullptr) {
        return impl_->Fail("allocating RSA decryption context failed");
    }

    bool ok = EVP_PKEY_decrypt_init(ctx) > 0 && ApplyPadding(ctx, padding);
    size_t out_length = 0;
    if (ok) {
        ok = EVP_PKEY_decrypt(ctx, nullptr, &out_length,
                              static_cast<const unsigned char*>(ciphertext),
                              size) > 0 &&
             out_length > 0;
    }

    std::string output;
    if (ok) {
        output.resize(out_length);
        ok = EVP_PKEY_decrypt(
                 ctx, reinterpret_cast<unsigned char*>(&output[0]),
                 &out_length,
                 static_cast<const unsigned char*>(ciphertext), size) > 0;
    }
    EVP_PKEY_CTX_free(ctx);

    if (!ok) {
        return impl_->Fail("RSA decryption failed");
    }
    output.resize(out_length);
    plaintext.Assign(std::move(output));
    impl_->error.clear();
    return true;
}

std::string RsaKey::LastError() const {
    return impl_ ? impl_->error : "RSA key is not initialized";
}

}  // namespace nbase

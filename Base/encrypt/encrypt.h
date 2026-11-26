// TLS 客户端/服务端封装（OpenSSL）。
//
// 本文件是 encrypt/ 目录中 TLS 传输层的唯一公开接口：调用方不直接包含
// OpenSSL 头文件；实现使用 OpenSSL 内存 BIO，因此可以接到现有 IOCP 网络层
// 上而不阻塞线程。文件原名 encrypt_openssl.h，现作为目录内 encrypt.* 入口。
//
// 注意：摘要/加解密原语见同目录的 digest.h、sha256.h、aes.h、rsa.h 等。

#ifndef BASE_ENCRYPT_ENCRYPT_H_
#define BASE_ENCRYPT_ENCRYPT_H_

#include "base/base_export.h"

#include <cstddef>
#include <memory>
#include <string>

namespace nbase {

struct TlsClientOptions {
    // Verify the server certificate and host name.  Disabling this is intended
    // for local tests only.
    bool verifyPeer = true;
    // PEM CA bundle / directory.  Empty means OpenSSL's default verify paths.
    std::string caFile;
    std::string caPath;
    // Send SNI for DNS names (not for IP literals).
    bool enableSni = true;
};

// Result of one TLS state-machine step.  `outbound` must be sent to the peer;
// `plaintext` is decrypted application data.
struct TlsIoResult {
    bool ok = true;
    bool handshakeDone = false;
    bool closed = false;
    bool wantsRead = false;
    bool wantsWrite = false;
    size_t consumed = 0;        // plaintext bytes accepted by Write()
    std::string outbound;       // ciphertext to send
    std::string plaintext;      // decrypted application data
    std::string error;
};

class BASE_EXPORT TlsClient {
public:
    explicit TlsClient(const TlsClientOptions& options = TlsClientOptions());
    ~TlsClient();

    TlsClient(const TlsClient&) = delete;
    TlsClient& operator=(const TlsClient&) = delete;

    // Starts the handshake.  Sends ClientHello through result.outbound.
    bool Start(const std::string& serverName, TlsIoResult& result);

    // Feeds ciphertext received from the peer.
    bool Feed(const void* data, size_t size, TlsIoResult& result);

    // Encrypts plaintext.  result.consumed may be less than size when the
    // caller must feed more ciphertext first (WANT_READ).
    bool Write(const void* data, size_t size, TlsIoResult& result);

    // Sends close_notify.
    bool Shutdown(TlsIoResult& result);

    bool IsHandshakeDone() const;
    bool IsClosed() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

struct TlsServerOptions {
    std::string certFile;
    std::string keyFile;
    std::string caFile;
    std::string caPath;
    bool        requireClientCert = false;
};

// Shared server-side SSL_CTX.  Keep it alive for the lifetime of all sessions.
class BASE_EXPORT TlsServerContext {
public:
    explicit TlsServerContext(const TlsServerOptions& options);
    ~TlsServerContext();

    TlsServerContext(const TlsServerContext&) = delete;
    TlsServerContext& operator=(const TlsServerContext&) = delete;

    bool        IsValid() const;
    std::string Error() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    friend class TlsServerSession;
};

class BASE_EXPORT TlsServerSession {
public:
    explicit TlsServerSession(TlsServerContext& context);
    ~TlsServerSession();

    TlsServerSession(const TlsServerSession&) = delete;
    TlsServerSession& operator=(const TlsServerSession&) = delete;

    // Starts the server handshake.  result.outbound must be sent to the peer.
    bool Start(TlsIoResult& result);

    bool Feed(const void* data, size_t size, TlsIoResult& result);
    bool Write(const void* data, size_t size, TlsIoResult& result);
    bool Shutdown(TlsIoResult& result);

    bool IsHandshakeDone() const;
    bool IsClosed() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nbase

#endif  // BASE_ENCRYPT_ENCRYPT_H_

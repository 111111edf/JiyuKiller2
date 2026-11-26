#include "base/encrypt/encrypt.h"

#include "base/encrypt/openssl_link.h"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509_vfy.h>
#include <openssl/x509v3.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#endif

#include <algorithm>
#include <climits>
#include <mutex>
#include <utility>

namespace nbase {
namespace {

bool IsIpv4Literal(const std::string& host) {
    if (host.empty()) return false;
    int parts = 0;
    size_t start = 0;
    for (size_t i = 0; i <= host.size(); ++i) {
        if (i != host.size() && host[i] != '.') continue;
        if (i == start) return false;
        int value = 0;
        for (size_t j = start; j < i; ++j) {
            if (host[j] < '0' || host[j] > '9') return false;
            value = value * 10 + (host[j] - '0');
            if (value > 255) return false;
        }
        ++parts;
        start = i + 1;
    }
    return parts == 4;
}

#ifdef _WIN32
// Load the Windows ROOT store into an OpenSSL trust store.  CertOpenStore is
// used instead of CertOpenSystemStore because the latter can fail with
// ERROR_ACCESS_DENIED in restricted/service contexts.
X509_STORE* GetWindowsRootStore() {
    static X509_STORE* store = nullptr;
    static std::once_flag once;
    std::call_once(once, [] {
        X509_STORE* created = X509_STORE_new();
        if (created == nullptr) return;

        int added = 0;
        const DWORD storeFlags[] = {
            CERT_SYSTEM_STORE_CURRENT_USER | CERT_STORE_READONLY_FLAG,
            CERT_SYSTEM_STORE_LOCAL_MACHINE | CERT_STORE_READONLY_FLAG
        };
        for (DWORD flags : storeFlags) {
            HCERTSTORE handle = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0,
                flags, L"ROOT");
            if (handle == nullptr) continue;

            PCCERT_CONTEXT context = nullptr;
            while ((context = CertEnumCertificatesInStore(handle, context)) != nullptr) {
                const unsigned char* der = context->pbCertEncoded;
                X509* cert = d2i_X509(nullptr, &der,
                    static_cast<long>(context->cbCertEncoded));
                if (cert != nullptr) {
                    if (X509_STORE_add_cert(created, cert) == 1)
                        ++added;
                    else
                        ERR_clear_error();
                    X509_free(cert);
                }
            }
            CertCloseStore(handle, 0);
        }

        if (added == 0) {
            X509_STORE_free(created);
            return;
        }
        store = created;
    });
    return store;
}
#endif

}  // namespace

struct TlsClient::Impl {
    TlsClientOptions options;
    SSL_CTX* ctx = nullptr;
    SSL* ssl = nullptr;
    BIO* rbio = nullptr;
    BIO* wbio = nullptr;
    bool started = false;
    bool handshakeDone = false;
    bool closed = false;

    ~Impl() {
        if (ssl != nullptr) {
            // SSL_free owns rbio/wbio once SSL_set_bio succeeded.
            SSL_free(ssl);
            ssl = nullptr;
            rbio = nullptr;
            wbio = nullptr;
        } else {
            BIO_free(rbio);
            BIO_free(wbio);
        }
        SSL_CTX_free(ctx);
    }

    bool Fail(TlsIoResult& result, std::string message) {
        result.ok = false;
        result.error = std::move(message);
        return false;
    }

    std::string LastError(const char* prefix) const {
        std::string message = prefix != nullptr ? prefix : "TLS error";
        bool any = false;
        unsigned long code = 0;
        int count = 0;
        while ((code = ERR_get_error()) != 0 && count < 8) {
            char buffer[256] = { 0 };
            ERR_error_string_n(code, buffer, sizeof(buffer));
            message += any ? "; " : ": ";
            message += buffer;
            any = true;
            ++count;
        }
        if (!any && ssl != nullptr) {
            const long verify = SSL_get_verify_result(ssl);
            if (verify != X509_V_OK) {
                message += ": certificate verify failed: ";
                message += X509_verify_cert_error_string(verify);
                any = true;
            }
        }
        if (!any) message += ": unknown OpenSSL error";
        return message;
    }

    void Drain(std::string& outbound) {
        if (wbio == nullptr) return;
        char buffer[4096];
        for (;;) {
            const int n = BIO_read(wbio, buffer, static_cast<int>(sizeof(buffer)));
            if (n <= 0) break;
            outbound.append(buffer, static_cast<size_t>(n));
        }
    }

    bool Start(const std::string& serverName, TlsIoResult& result) {
        if (started) return Fail(result, "TLS session already started");
        if (options.verifyPeer && serverName.empty())
            return Fail(result, "TLS server name is required for verification");

        ERR_clear_error();
        ctx = SSL_CTX_new(TLS_client_method());
        if (ctx == nullptr) return Fail(result, LastError("SSL_CTX_new failed"));

        SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
        SSL_CTX_set_options(ctx, SSL_OP_NO_COMPRESSION);
        SSL_CTX_set_mode(ctx, SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER |
                                  SSL_MODE_ENABLE_PARTIAL_WRITE |
                                  SSL_MODE_RELEASE_BUFFERS);

        // HTTPS uses HTTP/1.1 only.
        static const unsigned char kAlpnHttp11[] = {
            8, 'h', 't', 't', 'p', '/', '1', '.', '1'
        };
        SSL_CTX_set_alpn_protos(ctx, kAlpnHttp11, sizeof(kAlpnHttp11));

        if (options.verifyPeer) {
            SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
            if (!options.caFile.empty() || !options.caPath.empty()) {
                const char* caFile = options.caFile.empty() ? nullptr : options.caFile.c_str();
                const char* caPath = options.caPath.empty() ? nullptr : options.caPath.c_str();
                if (SSL_CTX_load_verify_locations(ctx, caFile, caPath) != 1)
                    return Fail(result, LastError("loading CA certificates failed"));
            } else {
#ifdef _WIN32
                X509_STORE* rootStore = GetWindowsRootStore();
                if (rootStore != nullptr) {
                    X509_STORE_up_ref(rootStore);
                    SSL_CTX_set_cert_store(ctx, rootStore);
                } else {
                    SSL_CTX_set_default_verify_paths(ctx);
                }
#else
                SSL_CTX_set_default_verify_paths(ctx);
#endif
            }
        } else {
            SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, nullptr);
        }

        ssl = SSL_new(ctx);
        if (ssl == nullptr) return Fail(result, LastError("SSL_new failed"));
        SSL_set_connect_state(ssl);

        if (options.enableSni && !serverName.empty() && !IsIpv4Literal(serverName))
            SSL_set_tlsext_host_name(ssl, serverName.c_str());

        if (options.verifyPeer) {
            X509_VERIFY_PARAM* param = SSL_get0_param(ssl);
            X509_VERIFY_PARAM_set_hostflags(param, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
            if (IsIpv4Literal(serverName)) {
                if (X509_VERIFY_PARAM_set1_ip_asc(param, serverName.c_str()) != 1)
                    return Fail(result, "setting TLS IP verification failed");
            } else if (SSL_set1_host(ssl, serverName.c_str()) != 1) {
                return Fail(result, "setting TLS host verification failed");
            }
        }

        BIO* readBio = BIO_new(BIO_s_mem());
        BIO* writeBio = BIO_new(BIO_s_mem());
        if (readBio == nullptr || writeBio == nullptr) {
            BIO_free(readBio);
            BIO_free(writeBio);
            return Fail(result, "allocating TLS BIO failed");
        }
        BIO_set_mem_eof_return(readBio, -1);
        BIO_set_mem_eof_return(writeBio, -1);
        SSL_set_bio(ssl, readBio, writeBio);
        rbio = readBio;
        wbio = writeBio;

        started = true;
        return Handshake(result);
    }

    bool Handshake(TlsIoResult& result) {
        if (handshakeDone) {
            result.handshakeDone = true;
            return true;
        }
        for (;;) {
            ERR_clear_error();
            const int ret = SSL_do_handshake(ssl);
            const int sslError = ret == 1 ? 0 : SSL_get_error(ssl, ret);
            Drain(result.outbound);

            if (ret == 1) {
                handshakeDone = true;
                result.handshakeDone = true;
                result.wantsRead = false;
                result.wantsWrite = false;
                return true;
            }
            if (sslError == SSL_ERROR_WANT_READ) {
                result.wantsRead = true;
                result.wantsWrite = false;
                return true;
            }
            if (sslError == SSL_ERROR_WANT_WRITE) {
                result.wantsWrite = true;
                continue;
            }
            if (sslError == SSL_ERROR_ZERO_RETURN) {
                closed = true;
                result.closed = true;
                return Fail(result, "TLS closed during handshake");
            }
            if (sslError == SSL_ERROR_SYSCALL && ret == 0) {
                closed = true;
                result.closed = true;
                return Fail(result, "TLS connection closed during handshake");
            }
            return Fail(result, LastError("TLS handshake failed"));
        }
    }

    bool Read(TlsIoResult& result) {
        for (;;) {
            char buffer[16384];
            ERR_clear_error();
            const int n = SSL_read(ssl, buffer, static_cast<int>(sizeof(buffer)));
            const int sslError = n > 0 ? 0 : SSL_get_error(ssl, n);
            Drain(result.outbound);

            if (n > 0) {
                result.plaintext.append(buffer, static_cast<size_t>(n));
                continue;
            }
            if (sslError == SSL_ERROR_WANT_READ) {
                result.wantsRead = true;
                return true;
            }
            if (sslError == SSL_ERROR_WANT_WRITE) {
                result.wantsWrite = true;
                continue;
            }
            if (sslError == SSL_ERROR_ZERO_RETURN) {
                closed = true;
                result.closed = true;
                return true;
            }
            if (sslError == SSL_ERROR_SYSCALL && n == 0) {
                closed = true;
                result.closed = true;
                return true;
            }
            return Fail(result, LastError("TLS read failed"));
        }
    }

    bool Write(const void* data, size_t size, TlsIoResult& result) {
        if (!handshakeDone) return Fail(result, "TLS handshake is not complete");
        if (closed) {
            result.closed = true;
            return Fail(result, "TLS connection is closed");
        }

        const char* bytes = static_cast<const char*>(data);
        size_t offset = 0;
        while (offset < size) {
            const size_t remaining = size - offset;
            const int chunk = remaining > static_cast<size_t>(INT_MAX)
                                  ? INT_MAX
                                  : static_cast<int>(remaining);
            ERR_clear_error();
            const int n = SSL_write(ssl, bytes + offset, chunk);
            const int sslError = n > 0 ? 0 : SSL_get_error(ssl, n);
            Drain(result.outbound);

            if (n > 0) {
                offset += static_cast<size_t>(n);
                continue;
            }
            if (sslError == SSL_ERROR_WANT_READ) {
                result.wantsRead = true;
                break;
            }
            if (sslError == SSL_ERROR_WANT_WRITE) {
                result.wantsWrite = true;
                continue;
            }
            if (sslError == SSL_ERROR_ZERO_RETURN) {
                closed = true;
                result.closed = true;
                break;
            }
            result.consumed = offset;
            return Fail(result, LastError("TLS write failed"));
        }

        result.consumed = offset;
        return true;
    }

    bool Shutdown(TlsIoResult& result) {
        if (ssl == nullptr || closed) {
            closed = true;
            result.closed = true;
            return true;
        }
        ERR_clear_error();
        const int ret = SSL_shutdown(ssl);
        const int sslError = ret >= 0 ? 0 : SSL_get_error(ssl, ret);
        Drain(result.outbound);
        if (ret == 1) {
            closed = true;
            result.closed = true;
            return true;
        }
        if (ret == 0) {
            result.wantsRead = true;
            return true;
        }
        if (sslError == SSL_ERROR_WANT_READ || sslError == SSL_ERROR_WANT_WRITE) {
            result.wantsRead = sslError == SSL_ERROR_WANT_READ;
            result.wantsWrite = sslError == SSL_ERROR_WANT_WRITE;
            return true;
        }
        if (sslError == SSL_ERROR_ZERO_RETURN) {
            closed = true;
            result.closed = true;
            return true;
        }
        return Fail(result, LastError("TLS shutdown failed"));
    }
};

TlsClient::TlsClient(const TlsClientOptions& options)
    : impl_(new Impl()) {
    impl_->options = options;
}

TlsClient::~TlsClient() = default;

bool TlsClient::Start(const std::string& serverName, TlsIoResult& result) {
    if (!impl_) {
        result.ok = false;
        result.error = "TLS session is not initialized";
        return false;
    }
    return impl_->Start(serverName, result);
}

bool TlsClient::Feed(const void* data, size_t size, TlsIoResult& result) {
    if (!impl_ || !impl_->started) {
        result.ok = false;
        result.error = "TLS session is not started";
        return false;
    }
    if (impl_->closed) {
        result.closed = true;
        return true;
    }

    const char* bytes = static_cast<const char*>(data);
    size_t offset = 0;
    while (offset < size) {
        const size_t remaining = size - offset;
        const int chunk = remaining > static_cast<size_t>(INT_MAX)
                              ? INT_MAX
                              : static_cast<int>(remaining);
        const int n = BIO_write(impl_->rbio, bytes + offset, chunk);
        if (n <= 0) {
            result.ok = false;
            result.error = "writing TLS input BIO failed";
            return false;
        }
        offset += static_cast<size_t>(n);
    }

    if (!impl_->handshakeDone) {
        if (!impl_->Handshake(result)) return false;
        if (!impl_->handshakeDone) return true;
    }
    return impl_->Read(result);
}

bool TlsClient::Write(const void* data, size_t size, TlsIoResult& result) {
    if (!impl_ || !impl_->started) {
        result.ok = false;
        result.error = "TLS session is not started";
        return false;
    }
    return impl_->Write(data, size, result);
}

bool TlsClient::Shutdown(TlsIoResult& result) {
    if (!impl_ || !impl_->started) {
        result.ok = false;
        result.error = "TLS session is not started";
        return false;
    }
    return impl_->Shutdown(result);
}

bool TlsClient::IsHandshakeDone() const {
    return impl_ && impl_->handshakeDone;
}

bool TlsClient::IsClosed() const {
    return !impl_ || impl_->closed;
}

// ---------------------------------------------------------------- TLS server

struct TlsServerContext::Impl {
    SSL_CTX* ctx = nullptr;
    std::string error;

    ~Impl() {
        SSL_CTX_free(ctx);
    }

    std::string LastError(const char* prefix) const {
        std::string message = prefix != nullptr ? prefix : "TLS server error";
        bool any = false;
        unsigned long code = 0;
        int count = 0;
        while ((code = ERR_get_error()) != 0 && count < 8) {
            char buffer[256] = { 0 };
            ERR_error_string_n(code, buffer, sizeof(buffer));
            message += any ? "; " : ": ";
            message += buffer;
            any = true;
            ++count;
        }
        if (!any) message += ": unknown OpenSSL error";
        return message;
    }

    bool Init(const TlsServerOptions& options) {
        ERR_clear_error();
        ctx = SSL_CTX_new(TLS_server_method());
        if (ctx == nullptr) {
            error = LastError("SSL_CTX_new failed");
            return false;
        }
        SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
        SSL_CTX_set_options(ctx, SSL_OP_NO_COMPRESSION);
        static const unsigned char kAlpnHttp11[] = {
            8, 'h', 't', 't', 'p', '/', '1', '.', '1'
        };
        SSL_CTX_set_alpn_protos(ctx, kAlpnHttp11, sizeof(kAlpnHttp11));

        if (options.certFile.empty() || options.keyFile.empty()) {
            error = "TLS server certificate/key file is required";
            return false;
        }
        if (SSL_CTX_use_certificate_chain_file(ctx, options.certFile.c_str()) != 1) {
            error = LastError("loading TLS server certificate failed");
            return false;
        }
        if (SSL_CTX_use_PrivateKey_file(ctx, options.keyFile.c_str(),
                                        SSL_FILETYPE_PEM) != 1) {
            error = LastError("loading TLS server private key failed");
            return false;
        }
        if (SSL_CTX_check_private_key(ctx) != 1) {
            error = LastError("TLS server private key check failed");
            return false;
        }

        if (options.requireClientCert) {
            if (!options.caFile.empty() || !options.caPath.empty()) {
                const char* caFile = options.caFile.empty() ? nullptr : options.caFile.c_str();
                const char* caPath = options.caPath.empty() ? nullptr : options.caPath.c_str();
                if (SSL_CTX_load_verify_locations(ctx, caFile, caPath) != 1) {
                    error = LastError("loading TLS client CA failed");
                    return false;
                }
            } else {
                SSL_CTX_set_default_verify_paths(ctx);
            }
            SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT,
                               nullptr);
        } else {
            SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, nullptr);
        }
        return true;
    }
};

struct TlsServerSession::Impl {
    TlsServerContext::Impl* context = nullptr;
    SSL* ssl = nullptr;
    BIO* rbio = nullptr;
    BIO* wbio = nullptr;
    bool started = false;
    bool handshakeDone = false;
    bool closed = false;

    ~Impl() {
        if (ssl != nullptr) {
            SSL_free(ssl);
            ssl = nullptr;
            rbio = nullptr;
            wbio = nullptr;
        } else {
            BIO_free(rbio);
            BIO_free(wbio);
        }
    }

    bool Fail(TlsIoResult& result, std::string message) {
        result.ok = false;
        result.error = std::move(message);
        return false;
    }

    std::string LastError(const char* prefix) const {
        std::string message = prefix != nullptr ? prefix : "TLS server session error";
        bool any = false;
        unsigned long code = 0;
        int count = 0;
        while ((code = ERR_get_error()) != 0 && count < 8) {
            char buffer[256] = { 0 };
            ERR_error_string_n(code, buffer, sizeof(buffer));
            message += any ? "; " : ": ";
            message += buffer;
            any = true;
            ++count;
        }
        if (!any && ssl != nullptr) {
            const long verify = SSL_get_verify_result(ssl);
            if (verify != X509_V_OK) {
                message += ": certificate verify failed: ";
                message += X509_verify_cert_error_string(verify);
                any = true;
            }
        }
        if (!any) message += ": unknown OpenSSL error";
        return message;
    }

    void Drain(std::string& outbound) {
        if (wbio == nullptr) return;
        char buffer[4096];
        for (;;) {
            const int n = BIO_read(wbio, buffer, static_cast<int>(sizeof(buffer)));
            if (n <= 0) break;
            outbound.append(buffer, static_cast<size_t>(n));
        }
    }

    bool Start(TlsIoResult& result) {
        if (context == nullptr || context->ctx == nullptr) {
            return Fail(result, "TLS server context is not valid");
        }
        ERR_clear_error();
        ssl = SSL_new(context->ctx);
        if (ssl == nullptr) return Fail(result, LastError("SSL_new failed"));
        SSL_set_accept_state(ssl);
        SSL_set_mode(ssl, SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER |
                          SSL_MODE_ENABLE_PARTIAL_WRITE |
                          SSL_MODE_RELEASE_BUFFERS);

        BIO* readBio = BIO_new(BIO_s_mem());
        BIO* writeBio = BIO_new(BIO_s_mem());
        if (readBio == nullptr || writeBio == nullptr) {
            BIO_free(readBio);
            BIO_free(writeBio);
            return Fail(result, "allocating TLS server BIO failed");
        }
        BIO_set_mem_eof_return(readBio, -1);
        BIO_set_mem_eof_return(writeBio, -1);
        SSL_set_bio(ssl, readBio, writeBio);
        rbio = readBio;
        wbio = writeBio;
        started = true;
        return Handshake(result);
    }

    bool Handshake(TlsIoResult& result) {
        if (handshakeDone) {
            result.handshakeDone = true;
            return true;
        }
        for (;;) {
            ERR_clear_error();
            const int ret = SSL_do_handshake(ssl);
            const int sslError = ret == 1 ? 0 : SSL_get_error(ssl, ret);
            Drain(result.outbound);
            if (ret == 1) {
                handshakeDone = true;
                result.handshakeDone = true;
                result.wantsRead = false;
                result.wantsWrite = false;
                return true;
            }
            if (sslError == SSL_ERROR_WANT_READ) {
                result.wantsRead = true;
                result.wantsWrite = false;
                return true;
            }
            if (sslError == SSL_ERROR_WANT_WRITE) {
                result.wantsWrite = true;
                continue;
            }
            if (sslError == SSL_ERROR_ZERO_RETURN) {
                closed = true;
                result.closed = true;
                return Fail(result, "TLS closed during handshake");
            }
            if (sslError == SSL_ERROR_SYSCALL && ret == 0) {
                closed = true;
                result.closed = true;
                return Fail(result, "TLS connection closed during handshake");
            }
            return Fail(result, LastError("TLS server handshake failed"));
        }
    }

    bool Read(TlsIoResult& result) {
        for (;;) {
            char buffer[16384];
            ERR_clear_error();
            const int n = SSL_read(ssl, buffer, static_cast<int>(sizeof(buffer)));
            const int sslError = n > 0 ? 0 : SSL_get_error(ssl, n);
            Drain(result.outbound);
            if (n > 0) {
                result.plaintext.append(buffer, static_cast<size_t>(n));
                continue;
            }
            if (sslError == SSL_ERROR_WANT_READ) {
                result.wantsRead = true;
                return true;
            }
            if (sslError == SSL_ERROR_WANT_WRITE) {
                result.wantsWrite = true;
                continue;
            }
            if (sslError == SSL_ERROR_ZERO_RETURN) {
                closed = true;
                result.closed = true;
                return true;
            }
            if (sslError == SSL_ERROR_SYSCALL && n == 0) {
                closed = true;
                result.closed = true;
                return true;
            }
            return Fail(result, LastError("TLS server read failed"));
        }
    }

    bool Write(const void* data, size_t size, TlsIoResult& result) {
        if (!handshakeDone) return Fail(result, "TLS handshake is not complete");
        if (closed) {
            result.closed = true;
            return Fail(result, "TLS connection is closed");
        }
        const char* bytes = static_cast<const char*>(data);
        size_t offset = 0;
        while (offset < size) {
            const size_t remaining = size - offset;
            const int chunk = remaining > static_cast<size_t>(INT_MAX)
                                  ? INT_MAX
                                  : static_cast<int>(remaining);
            ERR_clear_error();
            const int n = SSL_write(ssl, bytes + offset, chunk);
            const int sslError = n > 0 ? 0 : SSL_get_error(ssl, n);
            Drain(result.outbound);
            if (n > 0) {
                offset += static_cast<size_t>(n);
                continue;
            }
            if (sslError == SSL_ERROR_WANT_READ) {
                result.wantsRead = true;
                break;
            }
            if (sslError == SSL_ERROR_WANT_WRITE) {
                result.wantsWrite = true;
                continue;
            }
            if (sslError == SSL_ERROR_ZERO_RETURN) {
                closed = true;
                result.closed = true;
                break;
            }
            result.consumed = offset;
            return Fail(result, LastError("TLS server write failed"));
        }
        result.consumed = offset;
        return true;
    }

    bool Shutdown(TlsIoResult& result) {
        if (ssl == nullptr || closed) {
            closed = true;
            result.closed = true;
            return true;
        }
        ERR_clear_error();
        const int ret = SSL_shutdown(ssl);
        const int sslError = ret >= 0 ? 0 : SSL_get_error(ssl, ret);
        Drain(result.outbound);
        if (ret == 1 || ret == 0) {
            if (ret == 1) {
                closed = true;
                result.closed = true;
            } else {
                result.wantsRead = true;
            }
            return true;
        }
        if (sslError == SSL_ERROR_WANT_READ || sslError == SSL_ERROR_WANT_WRITE) {
            result.wantsRead = sslError == SSL_ERROR_WANT_READ;
            result.wantsWrite = sslError == SSL_ERROR_WANT_WRITE;
            return true;
        }
        if (sslError == SSL_ERROR_ZERO_RETURN) {
            closed = true;
            result.closed = true;
            return true;
        }
        return Fail(result, LastError("TLS server shutdown failed"));
    }
};

TlsServerContext::TlsServerContext(const TlsServerOptions& options)
    : impl_(new Impl()) {
    impl_->Init(options);
}

TlsServerContext::~TlsServerContext() = default;

bool TlsServerContext::IsValid() const {
    return impl_ && impl_->ctx != nullptr;
}

std::string TlsServerContext::Error() const {
    return impl_ ? impl_->error : "TLS server context is not initialized";
}

TlsServerSession::TlsServerSession(TlsServerContext& context)
    : impl_(new Impl()) {
    impl_->context = context.impl_.get();
}

TlsServerSession::~TlsServerSession() = default;

bool TlsServerSession::Start(TlsIoResult& result) {
    return impl_ && impl_->Start(result);
}

bool TlsServerSession::Feed(const void* data, size_t size, TlsIoResult& result) {
    if (!impl_ || !impl_->started) {
        result.ok = false;
        result.error = "TLS server session is not started";
        return false;
    }
    if (impl_->closed) {
        result.closed = true;
        return true;
    }
    const char* bytes = static_cast<const char*>(data);
    size_t offset = 0;
    while (offset < size) {
        const size_t remaining = size - offset;
        const int chunk = remaining > static_cast<size_t>(INT_MAX)
                              ? INT_MAX
                              : static_cast<int>(remaining);
        const int n = BIO_write(impl_->rbio, bytes + offset, chunk);
        if (n <= 0) {
            result.ok = false;
            result.error = "writing TLS server input BIO failed";
            return false;
        }
        offset += static_cast<size_t>(n);
    }
    if (!impl_->handshakeDone) {
        if (!impl_->Handshake(result)) return false;
        if (!impl_->handshakeDone) return true;
    }
    return impl_->Read(result);
}

bool TlsServerSession::Write(const void* data, size_t size, TlsIoResult& result) {
    if (!impl_ || !impl_->started) {
        result.ok = false;
        result.error = "TLS server session is not started";
        return false;
    }
    return impl_->Write(data, size, result);
}

bool TlsServerSession::Shutdown(TlsIoResult& result) {
    if (!impl_ || !impl_->started) {
        result.ok = false;
        result.error = "TLS server session is not started";
        return false;
    }
    return impl_->Shutdown(result);
}

bool TlsServerSession::IsHandshakeDone() const {
    return impl_ && impl_->handshakeDone;
}

bool TlsServerSession::IsClosed() const {
    return !impl_ || impl_->closed;
}

}  // namespace nbase

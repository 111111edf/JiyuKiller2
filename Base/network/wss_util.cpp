#include "base/network/wss_util.h"

#include "base/encrypt/encrypt.h"
#include "base/network/network_util.h"
#include "base/network/socket.h"
#include "base/util/base64.h"
#include "base/util/string_util.h"

#include "zlib.h"

#include <openssl/rand.h>
#include <openssl/sha.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#pragma comment(lib, "libssl.lib")
#pragma comment(lib, "libcrypto.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "snmpapi.lib")
#pragma comment(lib, "Netapi32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "bcrypt.lib")

namespace nbase {
namespace {

constexpr size_t kMaxHandshakeBytes = 64 * 1024;
constexpr size_t kMaxControlPayload = 125;
constexpr const char* kWebSocketGuid =
    "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

bool HasToken(const std::string& value, const std::string& token) {
    for (const std::string& item : StringTokenize(value, ",")) {
        if (StringEqualsIgnoreCase(StringTrimCopy(item), token)) return true;
    }
    return false;
}

bool RandomBytes(void* data, size_t size) {
    return RAND_bytes(static_cast<unsigned char*>(data),
                      static_cast<int>(size)) == 1;
}

bool ComputeAccept(const std::string& key, std::string& accept) {
    const std::string source = key + kWebSocketGuid;
    unsigned char digest[SHA_DIGEST_LENGTH] = { 0 };
    if (SHA1(reinterpret_cast<const unsigned char*>(source.data()),
             source.size(), digest) == nullptr) {
        return false;
    }
    return Base64Encode(std::string(reinterpret_cast<char*>(digest),
                                    sizeof(digest)), &accept);
}

bool IsValidCloseCode(uint16_t code) {
    if (code >= 1000 && code <= 1014) {
        return code != 1004 && code != 1005 && code != 1006;
    }
    return code >= 3000 && code <= 4999;
}

bool BuildFrame(uint8_t opcode, const std::string& payload,
                bool fin, bool rsv1, std::string& frame, std::string& error) {    unsigned char mask[4] = { 0, 0, 0, 0 };
    if (!RandomBytes(mask, sizeof(mask))) {
        error = "generating websocket mask failed";
        return false;
    }

    frame.clear();
    frame.reserve(payload.size() + 14);
    frame.push_back(static_cast<char>((fin ? 0x80 : 0x00) |
                                      (rsv1 ? 0x40 : 0x00) | (opcode & 0x0F)));

    const size_t length = payload.size();
    if (length <= 125) {
        frame.push_back(static_cast<char>(0x80 | length));
    } else if (length <= 0xFFFF) {
        frame.push_back(static_cast<char>(0x80 | 126));
        frame.push_back(static_cast<char>((length >> 8) & 0xFF));
        frame.push_back(static_cast<char>(length & 0xFF));
    } else {
        frame.push_back(static_cast<char>(0x80 | 127));
        for (int shift = 56; shift >= 0; shift -= 8) {
            frame.push_back(static_cast<char>(
                (static_cast<uint64_t>(length) >> shift) & 0xFF));
        }
    }

    frame.append(reinterpret_cast<const char*>(mask), sizeof(mask));
    const size_t header = frame.size();
    frame.resize(header + length);
    for (size_t i = 0; i < length; ++i) {
        frame[header + i] = static_cast<char>(
            static_cast<unsigned char>(payload[i]) ^ mask[i % 4]);
    }
    return true;
}

bool BuildServerFrame(uint8_t opcode, const std::string& payload,
                      bool fin, bool rsv1, std::string& frame) {
    frame.clear();
    frame.reserve(payload.size() + 10);
    frame.push_back(static_cast<char>((fin ? 0x80 : 0x00) |
                                      (rsv1 ? 0x40 : 0x00) | (opcode & 0x0F)));
    const size_t length = payload.size();
    if (length <= 125) {
        frame.push_back(static_cast<char>(length));
    } else if (length <= 0xFFFF) {
        frame.push_back(static_cast<char>(126));
        frame.push_back(static_cast<char>((length >> 8) & 0xFF));
        frame.push_back(static_cast<char>(length & 0xFF));
    } else {
        frame.push_back(static_cast<char>(127));
        for (int shift = 56; shift >= 0; shift -= 8) {
            frame.push_back(static_cast<char>(
                (static_cast<uint64_t>(length) >> shift) & 0xFF));
        }
    }
    frame += payload;
    return true;
}

bool ParseWsUrl(const std::string& url, bool& secure, std::string& host,
                uint16_t& port, std::string& target, std::string& hostHeader) {
    const size_t schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) return false;
    const std::string scheme = MakeLowerString(url.substr(0, schemeEnd));
    if (scheme != "ws" && scheme != "wss") return false;
    secure = scheme == "wss";

    const std::string mapped =
        (secure ? "https" : "http") + url.substr(schemeEnd);
    HttpUrl parsed;
    if (!ParseHttpUrl(mapped, parsed)) return false;
    host = parsed.host;
    port = parsed.port;
    target = parsed.target;
    hostHeader = parsed.hostHeader;
    return true;
}

bool ResolveWsRedirect(const std::string& baseUrl,
                       const std::string& location, std::string& result) {
    result.clear();
    if (location.empty()) return false;
    const size_t schemeEnd = baseUrl.find("://");
    if (schemeEnd == std::string::npos) return false;
    const std::string baseScheme = MakeLowerString(baseUrl.substr(0, schemeEnd));
    if (baseScheme != "ws" && baseScheme != "wss") return false;

    const std::string lower = MakeLowerString(location);
    if (lower.compare(0, 5, "ws://") == 0 ||
        lower.compare(0, 6, "wss://") == 0) {
        result = location;
        return true;
    }

    std::string mappedBase =
        (baseScheme == "wss" ? "https" : "http") + baseUrl.substr(schemeEnd);
    HttpUrl base;
    if (!ParseHttpUrl(mappedBase, base)) return false;

    if (lower.compare(0, 5, "http:") == 0 ||
        lower.compare(0, 6, "https:") == 0) {
        const size_t at = location.find("://");
        if (at == std::string::npos) return false;
        const std::string scheme = MakeLowerString(location.substr(0, at));
        result = (scheme == "https" ? "wss://" : "ws://") +
                 location.substr(at + 3);
        return true;
    }
    if (location.compare(0, 2, "//") == 0) {
        result = baseScheme + ":" + location;
        return true;
    }
    if (location[0] == '/') {
        result = baseScheme + "://" + base.hostHeader + location;
        return true;
    }

    std::string directory = base.target;
    const size_t slash = directory.rfind('/');
    directory = slash == std::string::npos ? "/" : directory.substr(0, slash + 1);
    result = baseScheme + "://" + base.hostHeader + directory + location;
    return true;
}

// ---------------------------------------------------------------- deflate

class PerMessageDeflate {
public:
    ~PerMessageDeflate() {
        Reset();
    }

    bool enabled() const { return enabled_; }

    bool Configure(const std::string& header, std::string& error) {
        Reset();
        if (header.empty()) return true;

        bool found = false;
        for (const std::string& item : StringTokenize(header, ",")) {
            const std::vector<std::string> parts = StringTokenize(item, ";");
            if (parts.empty()) continue;
            const std::string name = MakeLowerString(StringTrimCopy(parts[0]));
            if (name != "permessage-deflate") {
                error = "unsupported websocket extension: " + name;
                return false;
            }
            if (found) {
                error = "duplicate permessage-deflate extension";
                return false;
            }
            found = true;
            enabled_ = true;

            for (size_t i = 1; i < parts.size(); ++i) {
                const std::string parameter = StringTrimCopy(parts[i]);
                const std::string lower = MakeLowerString(parameter);
                if (lower == "client_no_context_takeover") {
                    clientNoContext_ = true;
                } else if (lower == "server_no_context_takeover") {
                    serverNoContext_ = true;
                } else if (StringStartsWithNoCase(lower, "client_max_window_bits")) {
                    if (!ParseWindowBits(parameter, clientWindowBits_, error))
                        return false;
                } else if (StringStartsWithNoCase(lower, "server_max_window_bits")) {
                    if (!ParseWindowBits(parameter, serverWindowBits_, error))
                        return false;
                } else {
                    error = "unsupported permessage-deflate parameter: " + parameter;
                    return false;
                }
            }
        }
        if (!found) {
            error = "server selected an unsupported websocket extension";
            return false;
        }
        return true;
    }

    bool Compress(const std::string& input, std::string& output,
                  size_t maxOutput, std::string& error) {
        output.clear();
        if (!enabled_) {
            output = input;
            return true;
        }
        if (!EnsureDeflate(error)) return false;

        deflate_.next_in = reinterpret_cast<Bytef*>(
            const_cast<char*>(input.data()));
        deflate_.avail_in = static_cast<uInt>(input.size());
        char buffer[16384];
        for (;;) {
            deflate_.next_out = reinterpret_cast<Bytef*>(buffer);
            deflate_.avail_out = static_cast<uInt>(sizeof(buffer));
            const int result = deflate(&deflate_, Z_SYNC_FLUSH);
            if (result != Z_OK && result != Z_BUF_ERROR) {
                error = "deflate failed";
                return false;
            }
            const size_t produced = sizeof(buffer) - deflate_.avail_out;
            if (produced != 0) {
                if (output.size() > maxOutput ||
                    produced > maxOutput - output.size()) {
                    error = "compressed message too large";
                    return false;
                }
                output.append(buffer, produced);
            }
            if (deflate_.avail_in == 0 && deflate_.avail_out != 0) break;
            if (produced == 0) {
                error = "deflate made no progress";
                return false;
            }
        }

        if (output.size() < 4 ||
            static_cast<unsigned char>(output[output.size() - 4]) != 0x00 ||
            static_cast<unsigned char>(output[output.size() - 3]) != 0x00 ||
            static_cast<unsigned char>(output[output.size() - 2]) != 0xFF ||
            static_cast<unsigned char>(output[output.size() - 1]) != 0xFF) {
            error = "deflate missing sync-flush tail";
            return false;
        }
        output.resize(output.size() - 4);
        if (clientNoContext_ && deflateReset(&deflate_) != Z_OK) {
            error = "deflate reset failed";
            return false;
        }
        return true;
    }

    bool Decompress(const std::string& input, std::string& output,
                    size_t maxOutput, std::string& error) {
        output.clear();
        if (!enabled_) {
            output = input;
            return true;
        }
        if (!EnsureInflate(error)) return false;

        std::string data = input;
        data.append("\x00\x00\xff\xff", 4);
        inflate_.next_in = reinterpret_cast<Bytef*>(
            const_cast<char*>(data.data()));
        inflate_.avail_in = static_cast<uInt>(data.size());

        char buffer[16384];
        int result = Z_OK;
        for (;;) {
            inflate_.next_out = reinterpret_cast<Bytef*>(buffer);
            inflate_.avail_out = static_cast<uInt>(sizeof(buffer));
            result = inflate(&inflate_, Z_SYNC_FLUSH);
            if (result != Z_OK && result != Z_STREAM_END &&
                result != Z_BUF_ERROR) {
                error = "inflate failed";
                return false;
            }
            const size_t produced = sizeof(buffer) - inflate_.avail_out;
            if (produced != 0) {
                if (output.size() > maxOutput ||
                    produced > maxOutput - output.size()) {
                    error = "decompressed message too large";
                    return false;
                }
                output.append(buffer, produced);
            }
            if (inflate_.avail_in == 0 && inflate_.avail_out != 0) break;
            if (produced == 0) {
                error = "inflate made no progress";
                return false;
            }
        }

        if (serverNoContext_ || result == Z_STREAM_END) {
            if (inflateReset(&inflate_) != Z_OK) {
                error = "inflate reset failed";
                return false;
            }
        }
        return true;
    }

    void Reset() {
        if (deflateInitialized_) {
            deflateEnd(&deflate_);
            deflateInitialized_ = false;
        }
        if (inflateInitialized_) {
            inflateEnd(&inflate_);
            inflateInitialized_ = false;
        }
        std::memset(&deflate_, 0, sizeof(deflate_));
        std::memset(&inflate_, 0, sizeof(inflate_));
        enabled_ = false;
        clientNoContext_ = false;
        serverNoContext_ = false;
        clientWindowBits_ = 15;
        serverWindowBits_ = 15;
    }

private:
    static bool ParseWindowBits(const std::string& parameter, int& bits,
                                std::string& error) {
        const size_t equals = parameter.find('=');
        if (equals == std::string::npos) {
            bits = 15;
            return true;
        }
        const std::string value = StringTrimCopy(parameter.substr(equals + 1));
        if (value.empty()) {
            bits = 15;
            return true;
        }
        char* end = nullptr;
        const long parsed = std::strtol(value.c_str(), &end, 10);
        if (end == value.c_str() || *end != '\0' || parsed < 8 || parsed > 15) {
            error = "invalid permessage-deflate window bits";
            return false;
        }
        bits = static_cast<int>(parsed);
        return true;
    }

    bool EnsureDeflate(std::string& error) {
        if (deflateInitialized_) return true;
        std::memset(&deflate_, 0, sizeof(deflate_));
        if (deflateInit2(&deflate_, Z_DEFAULT_COMPRESSION, Z_DEFLATED,
                         -clientWindowBits_, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
            error = "deflateInit2 failed";
            return false;
        }
        deflateInitialized_ = true;
        return true;
    }

    bool EnsureInflate(std::string& error) {
        if (inflateInitialized_) return true;
        std::memset(&inflate_, 0, sizeof(inflate_));
        if (inflateInit2(&inflate_, -serverWindowBits_) != Z_OK) {
            error = "inflateInit2 failed";
            return false;
        }
        inflateInitialized_ = true;
        return true;
    }

    bool enabled_ = false;
    bool clientNoContext_ = false;
    bool serverNoContext_ = false;
    int clientWindowBits_ = 15;
    int serverWindowBits_ = 15;
    z_stream deflate_{};
    z_stream inflate_{};
    bool deflateInitialized_ = false;
    bool inflateInitialized_ = false;
};

// ---------------------------------------------------------------- transport

class WsRawConnection final : public CustomConnection {
public:
    using DataFn = std::function<void(const BYTE*, size_t)>;

    WsRawConnection(SOCKET sock, DataFn onData)
        : CustomConnection(sock, SocketConnectionRole::CLIENT)
        , onData_(std::move(onData)) {}

protected:
    std::unique_ptr<SocketSendContext> EncodeMessage(const BYTE* data,
                                                     size_t size) override {
        return MakeSendContext(data, size);
    }

    bool OnRecvData(SocketRecvContext* ctx, DWORD bytes) override {
        if (onData_ && ctx && ctx->buffer && bytes != 0)
            onData_(ctx->buffer, bytes);
        return true;
    }

private:
    DataFn onData_;
};

}  // namespace

// ---------------------------------------------------------------- client

class WebSocketClient::Impl final : public CustomClient {
public:
    Impl() {
        AttachEvent([this](CustomSocket* object, SocketEventType type) {
            return HandleClientEvent(object, type);
        });
    }

    ~Impl() override {
        Close();
    }

    bool Connect(const std::string& url, const WebSocketOptions& options);
    bool ConnectOnce(const std::string& url, const WebSocketOptions& options);
    std::string TakeRedirect();
    bool IsOpen() const;
    std::string LastError() const;
    std::string SelectedSubprotocol() const;
    bool CompressionEnabled() const;

    bool SendText(const std::string& text);
    bool SendBinary(const std::string& data);
    bool SendPing(const std::string& payload);
    bool SendPong(const std::string& payload);
    bool SendClose(uint16_t code, const std::string& reason);
    bool Receive(WebSocketMessage& message, int timeoutMs);
    void Close();

protected:
    std::unique_ptr<CustomConnection> OnConnected() override;

private:
    bool HandleClientEvent(CustomSocket* object, SocketEventType type);
    bool HandleConnectionEvent(CustomSocket* object, SocketEventType type);
    void OnRaw(const BYTE* data, size_t size);

    bool ResetState(std::string& error);
    void BeginHandshake();
    void StartProxy();
    void ProxyDone();
    void StartHttpProxyConnect();
    void StartSocks5();
    bool SendSocks5Connect();
    void ProcessProxyData(const BYTE* data, size_t size);
    bool SendRaw(const std::string& data);
    bool GenerateKey(std::string& error);
    bool BuildHandshake(std::string& request, std::string& error);
    bool SendHandshakeLocked();
    bool SendPlainBytesLocked(const std::string& data);
    bool SendCiphertextLocked(const std::string& data);
    bool FlushPendingLocked();
    bool SendFrameLocked(const std::string& frame);
    bool SendFrame(uint8_t opcode, const std::string& payload,
                   bool fin, bool rsv1);

    void ParseHandshakeBuffer();
    bool HandleHandshake(const std::string& head, std::string& error);
    void OnFrameData(const std::string& data);
    void HandleFrame(bool fin, uint8_t opcode, bool rsv1,
                     const std::string& payload);
    void HandleCloseFrame(const std::string& payload);
    void PushMessage(WebSocketMessage message);

    void NotifyConnect(bool ok, const std::string& error);
    void FailConnect(const std::string& error);
    void MarkClosed(const std::string& error);
    void ProtocolError(const std::string& error);
    void SetLastError(const std::string& error);
    void StartHeartbeat();
    void StopHeartbeat();
    void HeartbeatLoop();
    void NoteHeartbeatPong();

    std::string        host_;
    std::string        target_;
    std::string        hostHeader_;
    std::string        url_;
    std::string        requestTarget_;
    ProxyOptions       proxy_;
    bool               proxyDone_ = false;
    std::string        proxyBuffer_;
    int                socksState_ = 0;
    uint16_t           port_ = 0;
    bool               secure_ = false;
    WebSocketOptions   options_;
    TlsClientOptions   tlsOptions_;

    std::unique_ptr<TlsClient> tls_;
    std::mutex                 tlsMutex_;
    std::mutex                 sendMutex_;
    std::string                pendingTlsPlain_;

    std::string key_;
    std::string expectedAccept_;
    std::string handshakeRequest_;
    std::string handshakeBuffer_;
    bool        httpSent_ = false;
    bool        httpDone_ = false;

    std::string frameBuffer_;
    bool        assembling_ = false;
    uint8_t     messageOpcode_ = 0;
    bool        messageCompressed_ = false;
    std::string messageBuffer_;

    PerMessageDeflate compression_;
    bool              compressionEnabled_ = false;
    std::string       selectedProtocol_;

    mutable std::mutex      stateMutex_;
    std::condition_variable stateCv_;
    bool                    connectDone_ = false;
    bool                    connectOk_ = false;
    bool                    open_ = false;
    std::string             lastError_;
    std::string             redirectUrl_;

    mutable std::mutex      recvMutex_;
    std::condition_variable recvCv_;
    std::deque<WebSocketMessage> recvQueue_;
    bool                    closed_ = false;
    std::atomic<bool>       closeSent_{ false };
    bool                    closeReceived_ = false;
    std::string             closedError_;
    std::atomic<bool>       finished_{ false };

    std::thread              heartbeatThread_;
    std::mutex               heartbeatMutex_;
    std::condition_variable  heartbeatCv_;
    bool                     heartbeatStop_ = false;
    std::chrono::steady_clock::time_point heartbeatLastPing_{};
    bool                     heartbeatPingOutstanding_ = false;
};

std::unique_ptr<CustomConnection> WebSocketClient::Impl::OnConnected() {
    auto connection = std::make_unique<WsRawConnection>(Socketobject,
        [this](const BYTE* data, size_t size) { OnRaw(data, size); });
    WsRawConnection* raw = connection.get();
    connection->AttachEvent([this, raw](CustomSocket*, SocketEventType type) {
        return HandleConnectionEvent(raw, type);
    });
    return connection;
}

bool WebSocketClient::Impl::HandleClientEvent(CustomSocket* object,
                                              SocketEventType type) {
    if (object != this) return true;
    if (type == SocketEventType::CONNECTED) {
        StartProxy();
    } else if (type == SocketEventType::ERROR_OCCUR) {
        if (!IsOpen())
            FailConnect("websocket connect or I/O error");
        else
            MarkClosed("connection error");
    } else if (type == SocketEventType::SOCKET_CLOSED) {
        if (!IsOpen())
            FailConnect("client closed");
        else
            MarkClosed("connection closed");
    }
    return true;
}

bool WebSocketClient::Impl::HandleConnectionEvent(CustomSocket* object,
                                                   SocketEventType type) {
    (void)object;
    if (type == SocketEventType::DISCONNECTED) {
        if (!IsOpen())
            FailConnect("connection closed");
        else
            MarkClosed("connection closed");
    } else if (type == SocketEventType::ERROR_OCCUR) {
        if (!IsOpen())
            FailConnect("connection error");
        else
            MarkClosed("connection error");
    } else if (type == SocketEventType::SEND_ERROR) {
        if (!IsOpen())
            FailConnect("send error");
        else
            MarkClosed("send error");
    }
    return true;
}

bool WebSocketClient::Impl::ResetState(std::string& error) {
    StopHeartbeat();
    if (GetRunningStatus()) {
        error = "websocket client is already running";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        connectDone_ = false;
        connectOk_ = false;
        open_ = false;
        lastError_.clear();
        selectedProtocol_.clear();
        redirectUrl_.clear();
    }
    {
        std::lock_guard<std::mutex> lock(recvMutex_);
        recvQueue_.clear();
        closed_ = false;
        closeSent_.store(false);
        closeReceived_ = false;
        closedError_.clear();
    }
    finished_.store(false);
    tls_.reset();
    pendingTlsPlain_.clear();
    proxyDone_ = false;
    proxyBuffer_.clear();
    socksState_ = 0;
    requestTarget_.clear();
    key_.clear();
    expectedAccept_.clear();
    handshakeRequest_.clear();
    handshakeBuffer_.clear();
    httpSent_ = false;
    httpDone_ = false;
    frameBuffer_.clear();
    assembling_ = false;
    messageOpcode_ = 0;
    messageCompressed_ = false;
    messageBuffer_.clear();
    compressionEnabled_ = false;
    compression_.Reset();
    return true;
}

bool WebSocketClient::Impl::Connect(const std::string& url,
                                    const WebSocketOptions& options) {
    std::string current = url;
    WebSocketOptions currentOptions = options;
    int redirects = 0;
    for (;;) {
        if (ConnectOnce(current, currentOptions)) return true;
        const std::string next = TakeRedirect();
        if (next.empty() || !currentOptions.followRedirects ||
            redirects >= currentOptions.maxRedirects) {
            return false;
        }
        bool secureOld = false;
        bool secureNew = false;
        std::string hostOld, hostNew, targetOld, targetNew, hostHeaderOld, hostHeaderNew;
        uint16_t portOld = 0, portNew = 0;
        const bool parsedOld = ParseWsUrl(current, secureOld, hostOld, portOld,
                                          targetOld, hostHeaderOld);
        const bool parsedNew = ParseWsUrl(next, secureNew, hostNew, portNew,
                                          targetNew, hostHeaderNew);
        if (parsedOld && parsedNew &&
            (!StringEqualsIgnoreCase(hostOld, hostNew) || portOld != portNew)) {
            currentOptions.headers.Remove("Authorization");
            currentOptions.headers.Remove("Cookie");
        }
        current = next;
        ++redirects;
    }
}

std::string WebSocketClient::Impl::TakeRedirect() {
    std::lock_guard<std::mutex> lock(stateMutex_);
    const std::string result = redirectUrl_;
    redirectUrl_.clear();
    return result;
}

bool WebSocketClient::Impl::ConnectOnce(const std::string& url,
                                        const WebSocketOptions& options) {
    std::string error;
    if (!ResetState(error)) {
        SetLastError(error);
        return false;
    }
    if (!ParseWsUrl(url, secure_, host_, port_, target_, hostHeader_)) {
        SetLastError("invalid websocket URL");
        return false;
    }
    url_ = url;

    options_ = options;
    if (options_.timeoutMs <= 0) options_.timeoutMs = 10000;
    if (options_.maxMessageBytes == 0)
        options_.maxMessageBytes = 32 * 1024 * 1024;
    tlsOptions_.verifyPeer = options_.verifyPeer;
    tlsOptions_.caFile = options_.caFile;
    tlsOptions_.caPath = options_.caPath;
    proxy_ = options_.proxy;
    requestTarget_ = target_;
    if (proxy_.type == kProxyTypeHttp11 && !secure_)
        requestTarget_ = "http://" + hostHeader_ + target_;

    UINT32 ip = 0;
    UINT16 port = 0;
    std::string connectHost = host_;
    uint16_t connectPort = port_;
    if (proxy_.IsSet()) {
        connectHost = proxy_.host;
        connectPort = proxy_.port;
        if (StringStartsWithNoCase(connectHost, "http://"))
            connectHost = connectHost.substr(7);
        else if (StringStartsWithNoCase(connectHost, "https://"))
            connectHost = connectHost.substr(8);
        const size_t slash = connectHost.find('/');
        if (slash != std::string::npos) connectHost.resize(slash);
    }
    std::string resolveError;
    if (!AnalyzeNetDomain(connectHost + ":" + std::to_string(connectPort),
                          ip, port, &resolveError)) {
        SetLastError("websocket host resolve failed: " + resolveError);
        return false;
    }
    if (!SetServer(ip, port)) {
        SetLastError("invalid websocket server address");
        return false;
    }
    if (!CustomClient::Start()) {
        SetLastError("websocket start failed");
        return false;
    }

    std::unique_lock<std::mutex> lock(stateMutex_);
    const bool signaled = stateCv_.wait_for(lock,
        std::chrono::milliseconds(options_.timeoutMs),
        [this] { return connectDone_; });
    if (!signaled) {
        lock.unlock();
        SetLastError("websocket handshake timeout");
        CustomClient::Stop();
        return false;
    }
    if (!connectOk_) {
        error = lastError_.empty() ? "websocket handshake failed" : lastError_;
        lock.unlock();
        SetLastError(error);
        CustomClient::Stop();
        return false;
    }
    lock.unlock();
    StartHeartbeat();
    return true;
}

bool WebSocketClient::Impl::IsOpen() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return open_;
}

std::string WebSocketClient::Impl::LastError() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return lastError_;
}

std::string WebSocketClient::Impl::SelectedSubprotocol() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return selectedProtocol_;
}

bool WebSocketClient::Impl::CompressionEnabled() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return compressionEnabled_;
}

void WebSocketClient::Impl::SetLastError(const std::string& error) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    lastError_ = error;
}

void WebSocketClient::Impl::NotifyConnect(bool ok, const std::string& error) {
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        connectDone_ = true;
        connectOk_ = ok;
        open_ = ok;
        if (!ok) lastError_ = error;
    }
    stateCv_.notify_all();
}

void WebSocketClient::Impl::FailConnect(const std::string& error) {
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (!connectDone_) {
            connectDone_ = true;
            connectOk_ = false;
        }
        open_ = false;
        lastError_ = error;
    }
    stateCv_.notify_all();
    MarkClosed(error);
}

void WebSocketClient::Impl::MarkClosed(const std::string& error) {
    if (finished_.exchange(true)) return;
    {
        std::lock_guard<std::mutex> lock(recvMutex_);
        closed_ = true;
        closedError_ = error;
    }
    recvCv_.notify_all();
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        open_ = false;
        if (lastError_.empty()) lastError_ = error;
    }
}

void WebSocketClient::Impl::ProtocolError(const std::string& error) {
    if (finished_.load()) return;
    SetLastError(error);
    WebSocketMessage message;
    message.type = WebSocketMessage::Type::Close;
    message.closeCode = 1002;
    message.closeReason = error;
    PushMessage(std::move(message));
    if (!closeSent_.load()) {
        std::string truncated = error.size() > 123 ? error.substr(0, 123) : error;
        SendClose(1002, truncated);
    }
    MarkClosed(error);
}

bool WebSocketClient::Impl::GenerateKey(std::string& error) {
    unsigned char random[16] = { 0 };
    if (!RandomBytes(random, sizeof(random))) {
        error = "generating websocket key failed";
        return false;
    }
    if (!Base64Encode(std::string(reinterpret_cast<char*>(random),
                                  sizeof(random)), &key_)) {
        error = "base64 encoding websocket key failed";
        return false;
    }
    if (!ComputeAccept(key_, expectedAccept_)) {
        error = "computing websocket accept failed";
        return false;
    }
    return true;
}

bool WebSocketClient::Impl::BuildHandshake(std::string& request,
                                           std::string& error) {
    HttpHeaders headers = options_.headers;
    headers.Set("Host", hostHeader_);
    headers.Set("Upgrade", "websocket");
    headers.Set("Connection", "Upgrade");
    headers.Set("Sec-WebSocket-Key", key_);
    headers.Set("Sec-WebSocket-Version", "13");
    if (!options_.origin.empty())
        headers.Set("Origin", options_.origin);
    if (!headers.Has("User-Agent"))
        headers.Set("User-Agent", "nbase-ws/1.0");
    if (proxy_.type == kProxyTypeHttp11 && !secure_ &&
        !proxy_.username.empty()) {
        std::string basic;
        if (Base64Encode(proxy_.username + ":" + proxy_.password, &basic))
            headers.Set("Proxy-Authorization", "Basic " + basic);
    }

    if (!options_.subprotocols.empty()) {
        std::string list;
        for (const std::string& protocol : options_.subprotocols) {
            if (protocol.empty()) {
                error = "empty websocket subprotocol";
                return false;
            }
            if (!list.empty()) list += ", ";
            list += protocol;
        }
        headers.Set("Sec-WebSocket-Protocol", list);
    }
    if (options_.enableCompression) {
        headers.Set("Sec-WebSocket-Extensions",
            "permessage-deflate; client_no_context_takeover; server_no_context_takeover");
    }

    request = "GET " + requestTarget_ + " HTTP/1.1\r\n";
    request += headers.ToString();
    request += "\r\n";
    return true;
}

void WebSocketClient::Impl::StartProxy() {
    if (!proxy_.IsSet()) {
        ProxyDone();
        return;
    }
    if (proxy_.type == kProxyTypeSocks5) {
        StartSocks5();
        return;
    }
    if (proxy_.type != kProxyTypeHttp11) {
        FailConnect("unsupported proxy type");
        return;
    }
    if (!secure_) {
        ProxyDone();
        return;
    }
    StartHttpProxyConnect();
}

void WebSocketClient::Impl::ProxyDone() {
    if (proxyDone_) return;
    proxyDone_ = true;
    BeginHandshake();
}

bool WebSocketClient::Impl::SendRaw(const std::string& data) {
    size_t offset = 0;
    while (offset < data.size()) {
        const size_t chunk = (std::min)(kMaxTcpMessage, data.size() - offset);
        if (!CustomClient::Send(
                reinterpret_cast<const BYTE*>(data.data() + offset), chunk)) {
            return false;
        }
        offset += chunk;
    }
    return true;
}

void WebSocketClient::Impl::StartHttpProxyConnect() {
    const std::string authority = host_ + ":" + std::to_string(port_);
    std::string request = "CONNECT " + authority + " HTTP/1.1\r\n"
        "Host: " + authority + "\r\n";
    if (!proxy_.username.empty()) {
        std::string basic;
        if (Base64Encode(proxy_.username + ":" + proxy_.password, &basic))
            request += "Proxy-Authorization: Basic " + basic + "\r\n";
    }
    request += "\r\n";
    if (!SendRaw(request)) {
        FailConnect("proxy CONNECT send failed");
        return;
    }
    proxyBuffer_.clear();
}

void WebSocketClient::Impl::StartSocks5() {
    std::string greeting;
    greeting.push_back(static_cast<char>(0x05));
    if (proxy_.username.empty()) {
        greeting.push_back(static_cast<char>(0x01));
        greeting.push_back(static_cast<char>(0x00));
    } else {
        greeting.push_back(static_cast<char>(0x02));
        greeting.push_back(static_cast<char>(0x00));
        greeting.push_back(static_cast<char>(0x02));
    }
    if (!SendRaw(greeting)) {
        FailConnect("SOCKS5 greeting send failed");
        return;
    }
    socksState_ = 0;
    proxyBuffer_.clear();
}

bool WebSocketClient::Impl::SendSocks5Connect() {
    if (host_.size() > 255) return false;
    std::string request;
    request.push_back(static_cast<char>(0x05));
    request.push_back(static_cast<char>(0x01));
    request.push_back(static_cast<char>(0x00));
    request.push_back(static_cast<char>(0x03));
    request.push_back(static_cast<char>(host_.size()));
    request += host_;
    request.push_back(static_cast<char>((port_ >> 8) & 0xFF));
    request.push_back(static_cast<char>(port_ & 0xFF));
    return SendRaw(request);
}

void WebSocketClient::Impl::ProcessProxyData(const BYTE* data, size_t size) {
    proxyBuffer_.append(reinterpret_cast<const char*>(data), size);
    if (proxy_.type == kProxyTypeHttp11) {
        const size_t end = proxyBuffer_.find("\r\n\r\n");
        if (end == std::string::npos) {
            if (proxyBuffer_.size() > 64 * 1024)
                FailConnect("proxy response too large");
            return;
        }
        const std::string head = proxyBuffer_.substr(0, end);
        const size_t lineEnd = head.find("\r\n");
        const std::string statusLine = lineEnd == std::string::npos
            ? head : head.substr(0, lineEnd);
        const size_t space = statusLine.find(' ');
        if (space == std::string::npos) {
            FailConnect("invalid proxy status");
            return;
        }
        const int status = std::atoi(statusLine.c_str() + space + 1);
        if (status < 200 || status >= 300) {
            FailConnect("proxy CONNECT failed: " + statusLine);
            return;
        }
        proxyBuffer_.erase(0, end + 4);
        ProxyDone();
        return;
    }

    if (proxy_.type != kProxyTypeSocks5) {
        FailConnect("unsupported proxy type");
        return;
    }

    for (;;) {
        if (socksState_ == 0) {
            if (proxyBuffer_.size() < 2) return;
            const unsigned char version = static_cast<unsigned char>(proxyBuffer_[0]);
            const unsigned char method = static_cast<unsigned char>(proxyBuffer_[1]);
            proxyBuffer_.erase(0, 2);
            if (version != 0x05) {
                FailConnect("invalid SOCKS5 version");
                return;
            }
            if (method == 0x00) {
                if (!SendSocks5Connect()) {
                    FailConnect("SOCKS5 connect send failed");
                    return;
                }
                socksState_ = 2;
            } else if (method == 0x02 && !proxy_.username.empty()) {
                if (proxy_.username.size() > 255 || proxy_.password.size() > 255) {
                    FailConnect("SOCKS5 credentials too long");
                    return;
                }
                std::string auth;
                auth.push_back(static_cast<char>(0x01));
                auth.push_back(static_cast<char>(proxy_.username.size()));
                auth += proxy_.username;
                auth.push_back(static_cast<char>(proxy_.password.size()));
                auth += proxy_.password;
                if (!SendRaw(auth)) {
                    FailConnect("SOCKS5 auth send failed");
                    return;
                }
                socksState_ = 1;
            } else {
                FailConnect("SOCKS5 method rejected");
                return;
            }
        } else if (socksState_ == 1) {
            if (proxyBuffer_.size() < 2) return;
            const unsigned char status = static_cast<unsigned char>(proxyBuffer_[1]);
            proxyBuffer_.erase(0, 2);
            if (status != 0x00) {
                FailConnect("SOCKS5 authentication failed");
                return;
            }
            if (!SendSocks5Connect()) {
                FailConnect("SOCKS5 connect send failed");
                return;
            }
            socksState_ = 2;
        } else if (socksState_ == 2) {
            if (proxyBuffer_.size() < 4) return;
            if (static_cast<unsigned char>(proxyBuffer_[0]) != 0x05 ||
                static_cast<unsigned char>(proxyBuffer_[1]) != 0x00) {
                FailConnect("SOCKS5 connect rejected");
                return;
            }
            const unsigned char atyp = static_cast<unsigned char>(proxyBuffer_[3]);
            size_t addressLength = 0;
            if (atyp == 0x01) addressLength = 4;
            else if (atyp == 0x04) addressLength = 16;
            else if (atyp == 0x03) {
                if (proxyBuffer_.size() < 5) return;
                addressLength = static_cast<unsigned char>(proxyBuffer_[4]);
            } else {
                FailConnect("invalid SOCKS5 address type");
                return;
            }
            const size_t header = atyp == 0x03 ? 5 : 4;
            const size_t total = header + addressLength + 2;
            if (proxyBuffer_.size() < total) return;
            proxyBuffer_.erase(0, total);
            ProxyDone();
            return;
        }
    }
}

void WebSocketClient::Impl::BeginHandshake() {
    std::string error;
    if (!GenerateKey(error)) {
        FailConnect(error);
        return;
    }
    if (!BuildHandshake(handshakeRequest_, error)) {
        FailConnect(error);
        return;
    }

    std::lock_guard<std::mutex> sendLock(sendMutex_);
    if (!secure_) {
        if (!SendHandshakeLocked()) return;
        return;
    }

    tls_.reset(new TlsClient(tlsOptions_));
    TlsIoResult result;
    {
        std::lock_guard<std::mutex> tlsLock(tlsMutex_);
        if (!tls_->Start(host_, result)) {
            error = result.error.empty() ? "TLS start failed" : result.error;
        }
    }
    if (!error.empty()) {
        FailConnect(error);
        return;
    }
    if (!result.outbound.empty() && !SendCiphertextLocked(result.outbound)) {
        FailConnect("TLS send failed");
        return;
    }
    if (result.handshakeDone && !SendHandshakeLocked()) return;
}

bool WebSocketClient::Impl::SendHandshakeLocked() {
    httpSent_ = true;
    if (!SendPlainBytesLocked(handshakeRequest_)) {
        FailConnect("websocket handshake send failed");
        return false;
    }
    if (!FlushPendingLocked()) {
        FailConnect("websocket handshake send failed");
        return false;
    }
    return true;
}

bool WebSocketClient::Impl::SendPlainBytesLocked(const std::string& data) {
    if (data.empty()) return true;

    if (!secure_) {
        size_t offset = 0;
        while (offset < data.size()) {
            const size_t chunk = (std::min)(kMaxTcpMessage,
                                            data.size() - offset);
            if (!CustomClient::Send(
                    reinterpret_cast<const BYTE*>(data.data() + offset), chunk)) {
                return false;
            }
            offset += chunk;
        }
        return true;
    }

    if (!pendingTlsPlain_.empty()) {
        pendingTlsPlain_.append(data);
        return true;
    }

    TlsIoResult result;
    {
        std::lock_guard<std::mutex> tlsLock(tlsMutex_);
        if (!tls_ || !tls_->IsHandshakeDone()) return false;
        if (!tls_->Write(data.data(), data.size(), result)) return false;
    }
    if (!result.outbound.empty() && !SendCiphertextLocked(result.outbound))
        return false;
    if (result.consumed < data.size()) {
        pendingTlsPlain_.append(data.data() + result.consumed,
                                data.size() - result.consumed);
    }
    if (result.closed) return false;
    return true;
}

bool WebSocketClient::Impl::SendCiphertextLocked(const std::string& data) {
    size_t offset = 0;
    while (offset < data.size()) {
        const size_t chunk = (std::min)(kMaxTcpMessage, data.size() - offset);
        if (!CustomClient::Send(
                reinterpret_cast<const BYTE*>(data.data() + offset), chunk)) {
            return false;
        }
        offset += chunk;
    }
    return true;
}

bool WebSocketClient::Impl::FlushPendingLocked() {
    while (!pendingTlsPlain_.empty()) {
        TlsIoResult result;
        {
            std::lock_guard<std::mutex> tlsLock(tlsMutex_);
            if (!tls_ || !tls_->IsHandshakeDone()) return false;
            if (!tls_->Write(pendingTlsPlain_.data(),
                             pendingTlsPlain_.size(), result)) {
                return false;
            }
        }
        if (!result.outbound.empty() && !SendCiphertextLocked(result.outbound))
            return false;
        if (result.consumed == 0) break;
        pendingTlsPlain_.erase(0, result.consumed);
        if (result.closed) return false;
    }
    return true;
}

bool WebSocketClient::Impl::SendFrameLocked(const std::string& frame) {
    if (!SendPlainBytesLocked(frame)) return false;
    if (!FlushPendingLocked()) return false;
    return true;
}

bool WebSocketClient::Impl::SendFrame(uint8_t opcode,
                                      const std::string& payload,
                                      bool fin, bool rsv1) {
    if (!IsOpen()) {
        SetLastError("websocket is not open");
        return false;
    }
    std::string frame;
    std::string error;
    if (!BuildFrame(opcode, payload, fin, rsv1, frame, error)) {
        SetLastError(error);
        return false;
    }
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (!SendFrameLocked(frame)) {
        SetLastError("websocket send failed");
        MarkClosed("send failed");
        return false;
    }
    return true;
}

bool WebSocketClient::Impl::SendText(const std::string& text) {
    if (!IsOpen()) {
        SetLastError("websocket is not open");
        return false;
    }
    if (text.size() > options_.maxMessageBytes) {
        SetLastError("websocket message too large");
        return false;
    }
    if (!StringIsValidUtf8(text)) {
        SetLastError("websocket text is not valid UTF-8");
        return false;
    }

    std::string payload;
    bool compressed = false;
    std::string error;
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (compressionEnabled_) {
        if (!compression_.Compress(text, payload,
                                   options_.maxMessageBytes + 1024, error)) {
            SetLastError(error);
            return false;
        }
        compressed = true;
    } else {
        payload = text;
    }

    std::string frame;
    if (!BuildFrame(1, payload, true, compressed, frame, error)) {
        SetLastError(error);
        return false;
    }
    if (!SendFrameLocked(frame)) {
        SetLastError("websocket send failed");
        MarkClosed("send failed");
        return false;
    }
    return true;
}

bool WebSocketClient::Impl::SendBinary(const std::string& data) {
    if (!IsOpen()) {
        SetLastError("websocket is not open");
        return false;
    }
    if (data.size() > options_.maxMessageBytes) {
        SetLastError("websocket message too large");
        return false;
    }

    std::string payload;
    bool compressed = false;
    std::string error;
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (compressionEnabled_) {
        if (!compression_.Compress(data, payload,
                                   options_.maxMessageBytes + 1024, error)) {
            SetLastError(error);
            return false;
        }
        compressed = true;
    } else {
        payload = data;
    }

    std::string frame;
    if (!BuildFrame(2, payload, true, compressed, frame, error)) {
        SetLastError(error);
        return false;
    }
    if (!SendFrameLocked(frame)) {
        SetLastError("websocket send failed");
        MarkClosed("send failed");
        return false;
    }
    return true;
}

bool WebSocketClient::Impl::SendPing(const std::string& payload) {
    if (payload.size() > kMaxControlPayload) {
        SetLastError("websocket ping payload too large");
        return false;
    }
    return SendFrame(9, payload, true, false);
}

bool WebSocketClient::Impl::SendPong(const std::string& payload) {
    if (payload.size() > kMaxControlPayload) {
        SetLastError("websocket pong payload too large");
        return false;
    }
    return SendFrame(10, payload, true, false);
}

bool WebSocketClient::Impl::SendClose(uint16_t code,
                                      const std::string& reason) {
    if (!IsValidCloseCode(code)) {
        SetLastError("invalid websocket close code");
        return false;
    }
    if (reason.size() > 123) {
        SetLastError("websocket close reason too long");
        return false;
    }
    if (!StringIsValidUtf8(reason)) {
        SetLastError("websocket close reason is not valid UTF-8");
        return false;
    }

    std::lock_guard<std::mutex> lock(sendMutex_);
    bool expected = false;
    if (!closeSent_.compare_exchange_strong(expected, true)) return true;

    std::string payload;
    payload.push_back(static_cast<char>((code >> 8) & 0xFF));
    payload.push_back(static_cast<char>(code & 0xFF));
    payload += reason;

    std::string frame;
    std::string error;
    if (!BuildFrame(8, payload, true, false, frame, error)) {
        SetLastError(error);
        return false;
    }
    if (!SendFrameLocked(frame)) {
        SetLastError("websocket close send failed");
        return false;
    }
    return true;
}

bool WebSocketClient::Impl::Receive(WebSocketMessage& message, int timeoutMs) {
    std::unique_lock<std::mutex> lock(recvMutex_);
    const auto ready = [this] { return !recvQueue_.empty() || closed_; };
    if (timeoutMs < 0) {
        recvCv_.wait(lock, ready);
    } else if (!recvCv_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                                 ready)) {
        SetLastError("websocket receive timeout");
        return false;
    }

    if (!recvQueue_.empty()) {
        message = std::move(recvQueue_.front());
        recvQueue_.pop_front();
        return true;
    }
    SetLastError(closedError_.empty() ? "websocket closed" : closedError_);
    return false;
}

void WebSocketClient::Impl::PushMessage(WebSocketMessage message) {
    {
        std::lock_guard<std::mutex> lock(recvMutex_);
        recvQueue_.push_back(std::move(message));
    }
    recvCv_.notify_all();
}

void WebSocketClient::Impl::StartHeartbeat() {
    if (options_.heartbeatIntervalMs <= 0) return;
    StopHeartbeat();
    {
        std::lock_guard<std::mutex> lock(heartbeatMutex_);
        heartbeatStop_ = false;
        heartbeatPingOutstanding_ = false;
        heartbeatLastPing_ = std::chrono::steady_clock::now();
    }
    heartbeatThread_ = std::thread([this] { HeartbeatLoop(); });
}

void WebSocketClient::Impl::StopHeartbeat() {
    {
        std::lock_guard<std::mutex> lock(heartbeatMutex_);
        heartbeatStop_ = true;
    }
    heartbeatCv_.notify_all();
    if (heartbeatThread_.joinable() &&
        heartbeatThread_.get_id() != std::this_thread::get_id()) {
        heartbeatThread_.join();
    }
}

void WebSocketClient::Impl::NoteHeartbeatPong() {
    std::lock_guard<std::mutex> lock(heartbeatMutex_);
    heartbeatPingOutstanding_ = false;
}

void WebSocketClient::Impl::HeartbeatLoop() {
    const int interval = options_.heartbeatIntervalMs;
    if (interval <= 0) return;
    std::unique_lock<std::mutex> lock(heartbeatMutex_);
    while (!heartbeatStop_) {
        heartbeatCv_.wait_for(lock, std::chrono::milliseconds(interval),
            [this] { return heartbeatStop_; });
        if (heartbeatStop_) break;
        if (!IsOpen()) break;

        const auto now = std::chrono::steady_clock::now();
        if (heartbeatPingOutstanding_ &&
            std::chrono::duration_cast<std::chrono::milliseconds>(
                now - heartbeatLastPing_).count() > interval * 2) {
            lock.unlock();
            SendClose(1001, "heartbeat timeout");
            MarkClosed("websocket heartbeat timeout");
            CustomClient::Stop();
            return;
        }

        lock.unlock();
        const bool sent = SendPing(std::string());
        lock.lock();
        if (sent) {
            heartbeatLastPing_ = now;
            heartbeatPingOutstanding_ = true;
        }
    }
}

void WebSocketClient::Impl::Close() {
    StopHeartbeat();
    const bool wasOpen = IsOpen();
    if (wasOpen && !finished_.load()) {
        SendClose(1000, std::string());
    }
    if (wasOpen && !finished_.load()) {
        std::unique_lock<std::mutex> lock(recvMutex_);
        recvCv_.wait_for(lock, std::chrono::milliseconds(1000),
            [this] { return closeReceived_ || finished_.load(); });
    }
    CustomClient::Stop();
    MarkClosed("websocket closed");
}

void WebSocketClient::Impl::OnRaw(const BYTE* data, size_t size) {
    if (finished_.load() || data == nullptr || size == 0) return;
    if (proxy_.IsSet() && !proxyDone_) {
        ProcessProxyData(data, size);
        return;
    }

    std::string plaintext;
    std::string outbound;
    bool tlsDone = false;
    bool tlsClosed = false;
    std::string tlsError;

    if (secure_) {
        {
            std::lock_guard<std::mutex> sendLock(sendMutex_);
            {
                std::lock_guard<std::mutex> tlsLock(tlsMutex_);
                if (!tls_) {
                    tlsError = "TLS not started";
                } else {
                    TlsIoResult result;
                    if (!tls_->Feed(data, size, result)) {
                        tlsError = result.error.empty()
                            ? "TLS read failed" : result.error;
                    } else {
                        plaintext.swap(result.plaintext);
                        outbound.swap(result.outbound);
                        tlsDone = result.handshakeDone;
                        tlsClosed = result.closed;
                    }
                }
            }
            if (tlsError.empty() &&
                (!outbound.empty() || (tlsDone && !httpSent_))) {
                if (!SendCiphertextLocked(outbound) ||
                    !FlushPendingLocked()) {
                    tlsError = "TLS send failed";
                } else if (tlsDone && !httpSent_) {
                    if (!SendHandshakeLocked()) return;
                }
            }
        }
        if (!tlsError.empty()) {
            if (!httpDone_)
                FailConnect(tlsError);
            else
                MarkClosed(tlsError);
            return;
        }
    } else {
        plaintext.assign(reinterpret_cast<const char*>(data), size);
    }

    if (!httpDone_) {
        handshakeBuffer_.append(plaintext);
        ParseHandshakeBuffer();
    } else if (!plaintext.empty()) {
        OnFrameData(plaintext);
    }

    if (tlsClosed && !finished_.load()) {
        if (!httpDone_)
            FailConnect("TLS closed during handshake");
        else
            MarkClosed("TLS connection closed");
    }
}

void WebSocketClient::Impl::ParseHandshakeBuffer() {
    if (finished_.load()) return;
    if (handshakeBuffer_.size() > kMaxHandshakeBytes) {
        FailConnect("websocket handshake response too large");
        return;
    }
    const size_t headerEnd = handshakeBuffer_.find("\r\n\r\n");
    if (headerEnd == std::string::npos) return;

    const std::string head = handshakeBuffer_.substr(0, headerEnd);
    const std::string remainder = handshakeBuffer_.substr(headerEnd + 4);
    handshakeBuffer_.clear();

    std::string error;
    if (!HandleHandshake(head, error)) {
        FailConnect(error);
        return;
    }
    httpDone_ = true;
    NotifyConnect(true, std::string());
    if (!remainder.empty()) OnFrameData(remainder);
}

bool WebSocketClient::Impl::HandleHandshake(const std::string& head,
                                            std::string& error) {
    const size_t lineEnd = head.find("\r\n");
    if (lineEnd == std::string::npos) {
        error = "invalid websocket handshake response";
        return false;
    }
    const std::string statusLine = head.substr(0, lineEnd);
    const size_t firstSpace = statusLine.find(' ');
    const size_t secondSpace = firstSpace == std::string::npos
        ? std::string::npos : statusLine.find(' ', firstSpace + 1);
    if (firstSpace == std::string::npos || secondSpace == std::string::npos) {
        error = "invalid websocket status line";
        return false;
    }
    const std::string version = statusLine.substr(0, firstSpace);
    const int status = std::atoi(
        statusLine.substr(firstSpace + 1, secondSpace - firstSpace - 1).c_str());

    HttpHeaders headers(HttpHeaders::Preset::Empty);
    if (!headers.Load(head.substr(lineEnd + 2))) {
        error = "invalid websocket response headers";
        return false;
    }
    if (status == 301 || status == 302 || status == 303 ||
        status == 307 || status == 308) {
        const std::string location = StringTrimCopy(headers.Get("Location"));
        std::string resolved;
        if (!ResolveWsRedirect(url_, location, resolved)) {
            error = "websocket redirect without a usable Location";
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            redirectUrl_ = resolved;
        }
        error = "websocket redirect";
        return false;
    }
    if (!StringStartsWithNoCase(version, "HTTP/") || status != 101) {
        error = "websocket upgrade rejected: " + statusLine;
        return false;
    }
    if (!HasToken(headers.Get("Upgrade"), "websocket")) {
        error = "websocket response missing Upgrade: websocket";
        return false;
    }
    if (!HasToken(headers.Get("Connection"), "upgrade")) {
        error = "websocket response missing Connection: Upgrade";
        return false;
    }
    if (StringTrimCopy(headers.Get("Sec-WebSocket-Accept")) != expectedAccept_) {
        error = "websocket accept key mismatch";
        return false;
    }

    const std::string protocol = StringTrimCopy(headers.Get("Sec-WebSocket-Protocol"));
    if (!protocol.empty()) {
        bool offered = false;
        for (const std::string& item : options_.subprotocols) {
            if (item == protocol) {
                offered = true;
                break;
            }
        }
        if (!offered) {
            error = "server selected an unrequested websocket subprotocol";
            return false;
        }
    }

    bool compressionEnabled = false;
    const std::string extensions =
        StringTrimCopy(headers.Get("Sec-WebSocket-Extensions"));
    if (!extensions.empty()) {
        if (!options_.enableCompression) {
            error = "server selected an unrequested websocket extension";
            return false;
        }
        if (!compression_.Configure(extensions, error)) return false;
        compressionEnabled = compression_.enabled();
    }

    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        selectedProtocol_ = protocol;
        compressionEnabled_ = compressionEnabled;
    }
    return true;
}

void WebSocketClient::Impl::OnFrameData(const std::string& data) {
    if (finished_.load()) return;
    frameBuffer_.append(data);

    for (;;) {
        if (frameBuffer_.size() < 2) return;

        const unsigned char first =
            static_cast<unsigned char>(frameBuffer_[0]);
        const unsigned char second =
            static_cast<unsigned char>(frameBuffer_[1]);
        const bool fin = (first & 0x80) != 0;
        const bool rsv1 = (first & 0x40) != 0;
        const bool rsv2 = (first & 0x20) != 0;
        const bool rsv3 = (first & 0x10) != 0;
        const uint8_t opcode = first & 0x0F;
        const bool masked = (second & 0x80) != 0;
        uint64_t length = second & 0x7F;
        size_t position = 2;

        if (rsv2 || rsv3) {
            ProtocolError("websocket RSV2/RSV3 must be zero");
            return;
        }
        if (masked) {
            ProtocolError("server websocket frames must not be masked");
            return;
        }
        if (length == 126) {
            if (frameBuffer_.size() < 4) return;
            length = (static_cast<unsigned char>(frameBuffer_[2]) << 8) |
                     static_cast<unsigned char>(frameBuffer_[3]);
            position = 4;
        } else if (length == 127) {
            if (frameBuffer_.size() < 10) return;
            if (static_cast<unsigned char>(frameBuffer_[2]) & 0x80) {
                ProtocolError("invalid websocket frame length");
                return;
            }
            length = 0;
            for (size_t i = 0; i < 8; ++i) {
                length = (length << 8) |
                    static_cast<unsigned char>(frameBuffer_[2 + i]);
            }
            position = 10;
        }

        if (length > options_.maxMessageBytes) {
            ProtocolError("websocket frame too large");
            return;
        }
        if (frameBuffer_.size() < position + static_cast<size_t>(length)) {
            return;
        }

        const std::string payload = frameBuffer_.substr(
            position, static_cast<size_t>(length));
        frameBuffer_.erase(0, position + static_cast<size_t>(length));
        HandleFrame(fin, opcode, rsv1, payload);
        if (finished_.load()) return;
    }
}

void WebSocketClient::Impl::HandleFrame(bool fin, uint8_t opcode,
                                        bool rsv1,
                                        const std::string& payload) {
    if (opcode >= 0x8) {
        if (!fin || rsv1 || payload.size() > kMaxControlPayload) {
            ProtocolError("invalid websocket control frame");
            return;
        }
        if (opcode == 0x8) {
            HandleCloseFrame(payload);
        } else if (opcode == 0x9) {
            WebSocketMessage message;
            message.type = WebSocketMessage::Type::Ping;
            message.data = payload;
            PushMessage(std::move(message));
            SendPong(payload);
        } else if (opcode == 0xA) {
            NoteHeartbeatPong();
            WebSocketMessage message;
            message.type = WebSocketMessage::Type::Pong;
            message.data = payload;
            PushMessage(std::move(message));
        } else {
            ProtocolError("unsupported websocket control opcode");
        }
        return;
    }

    if (opcode == 0x0) {
        if (!assembling_) {
            ProtocolError("unexpected websocket continuation frame");
            return;
        }
        if (rsv1) {
            ProtocolError("RSV1 set on websocket continuation frame");
            return;
        }
    } else if (opcode == 0x1 || opcode == 0x2) {
        if (assembling_) {
            ProtocolError("new websocket message before previous message finished");
            return;
        }
        if (rsv1 && !compressionEnabled_) {
            ProtocolError("compressed websocket frame without extension");
            return;
        }
        assembling_ = true;
        messageOpcode_ = opcode;
        messageCompressed_ = rsv1;
        messageBuffer_.clear();
    } else {
        ProtocolError("unsupported websocket data opcode");
        return;
    }

    if (messageBuffer_.size() > options_.maxMessageBytes - payload.size()) {
        ProtocolError("websocket message too large");
        return;
    }
    messageBuffer_ += payload;
    if (!fin) return;

    std::string data = std::move(messageBuffer_);
    messageBuffer_.clear();
    const uint8_t messageOpcode = messageOpcode_;
    const bool compressed = messageCompressed_;
    assembling_ = false;
    messageOpcode_ = 0;
    messageCompressed_ = false;

    if (compressed) {
        std::string decoded;
        std::string error;
        if (!compression_.Decompress(data, decoded,
                                     options_.maxMessageBytes, error)) {
            ProtocolError(error);
            return;
        }
        data.swap(decoded);
    }
    if (messageOpcode == 0x1 && !StringIsValidUtf8(data)) {
        ProtocolError("invalid UTF-8 in websocket text message");
        return;
    }

    WebSocketMessage message;
    message.type = messageOpcode == 0x1
        ? WebSocketMessage::Type::Text : WebSocketMessage::Type::Binary;
    message.data = std::move(data);
    PushMessage(std::move(message));
}

void WebSocketClient::Impl::HandleCloseFrame(const std::string& payload) {
    if (payload.size() == 1) {
        ProtocolError("invalid websocket close payload");
        return;
    }

    uint16_t code = 1005;
    std::string reason;
    if (payload.size() >= 2) {
        code = (static_cast<unsigned char>(payload[0]) << 8) |
               static_cast<unsigned char>(payload[1]);
        reason = payload.substr(2);
        if (!IsValidCloseCode(code)) {
            ProtocolError("invalid websocket close code");
            return;
        }
        if (!StringIsValidUtf8(reason)) {
            ProtocolError("invalid UTF-8 in websocket close reason");
            return;
        }
    }

    {
        std::lock_guard<std::mutex> lock(recvMutex_);
        closeReceived_ = true;
    }

    WebSocketMessage message;
    message.type = WebSocketMessage::Type::Close;
    message.closeCode = code;
    message.closeReason = reason;
    PushMessage(std::move(message));

    if (!closeSent_.load()) {
        SendClose(code == 1005 ? 1000 : code, reason);
    }
    MarkClosed("websocket closed by peer");
}

// ---------------------------------------------------------------- server

namespace {

class WsServerConnection;

struct WsConnectionState {
    std::mutex mutex;
    WsServerConnection* connection = nullptr;
};

class WsServerConnection final : public CustomConnection {
public:
    using OpenFn = std::function<void(WebSocketServerConnection&)>;
    using MessageFn = std::function<void(WebSocketServerConnection&,
                                         const WebSocketMessage&)>;
    using CloseFn = std::function<void(WebSocketServerConnection&,
                                       uint16_t, const std::string&)>;
    using GoneFn = std::function<void(WsServerConnection*)>;

    WsServerConnection(SOCKET sock, const sockaddr_in& remote,
                       TlsServerContext* tlsContext, bool secure,
                       const WebSocketServerOptions& options, uint64_t id,
                       std::shared_ptr<WsConnectionState> state,
                       OpenFn onOpen, MessageFn onMessage, CloseFn onClose,
                       GoneFn onGone)
        : CustomConnection(sock, SocketConnectionRole::SERVER)
        , tlsContext_(tlsContext)
        , secure_(secure)
        , options_(options)
        , id_(id)
        , state_(std::move(state))
        , onOpen_(std::move(onOpen))
        , onMessage_(std::move(onMessage))
        , onClose_(std::move(onClose))
        , onGone_(std::move(onGone))
        , facade_(this) {
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->connection = this;
        }
        remoteAddress_ = InetNumberToString(ntohl(remote.sin_addr.s_addr));
        remoteAddress_ += ":";
        remoteAddress_ += std::to_string(ntohs(remote.sin_port));
    }

    ~WsServerConnection() override {
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if (state_->connection == this) state_->connection = nullptr;
        }
        NotifyClose(1006, "connection destroyed");
        if (onGone_) onGone_(this);
    }

    uint64_t Id() const { return id_; }
    const std::string& RemoteAddress() const { return remoteAddress_; }
    const std::string& Subprotocol() const { return subprotocol_; }
    const std::string& Target() const { return target_; }
    const HttpHeaders& Headers() const { return handshakeHeaders_; }
    bool IsOpen() const { return open_; }

    void StartProtocol() {
        if (!secure_) {
            ParseHandshake();
            return;
        }
        if (tlsContext_ == nullptr || !tlsContext_->IsValid()) {
            StopConnection("TLS context invalid");
            return;
        }
        tls_.reset(new TlsServerSession(*tlsContext_));
        TlsIoResult result;
        if (!tls_->Start(result)) {
            StopConnection(result.error.empty() ? "TLS handshake failed" : result.error);
            return;
        }
        if (!SendCiphertext(result.outbound)) return;
        if (result.handshakeDone) ParseHandshake();
    }

    bool SendText(const std::string& text) {
        if (!open_) return false;
        if (!StringIsValidUtf8(text)) return false;
        if (text.size() > options_.maxMessageBytes) return false;
        std::string payload;
        bool compressed = false;
        std::string error;
        {
            std::lock_guard<std::mutex> lock(sendMutex_);
            if (compressionEnabled_) {
                if (!compression_.Compress(text, payload,
                                           options_.maxMessageBytes + 1024,
                                           error)) {
                    return false;
                }
                compressed = true;
            } else {
                payload = text;
            }
            std::string frame;
            BuildServerFrame(1, payload, true, compressed, frame);
            return SendFrameLocked(frame);
        }
    }

    bool SendBinary(const std::string& data) {
        if (!open_ || data.size() > options_.maxMessageBytes) return false;
        std::string payload;
        bool compressed = false;
        std::string error;
        {
            std::lock_guard<std::mutex> lock(sendMutex_);
            if (compressionEnabled_) {
                if (!compression_.Compress(data, payload,
                                           options_.maxMessageBytes + 1024,
                                           error)) {
                    return false;
                }
                compressed = true;
            } else {
                payload = data;
            }
            std::string frame;
            BuildServerFrame(2, payload, true, compressed, frame);
            return SendFrameLocked(frame);
        }
    }

    bool SendPing(const std::string& payload) {
        if (!open_ || payload.size() > kMaxControlPayload) return false;
        std::lock_guard<std::mutex> lock(sendMutex_);
        std::string frame;
        BuildServerFrame(9, payload, true, false, frame);
        return SendFrameLocked(frame);
    }

    bool SendPong(const std::string& payload) {
        if (!open_ || payload.size() > kMaxControlPayload) return false;
        std::lock_guard<std::mutex> lock(sendMutex_);
        std::string frame;
        BuildServerFrame(10, payload, true, false, frame);
        return SendFrameLocked(frame);
    }

    bool SendClose(uint16_t code, const std::string& reason) {
        if (reason.size() > 123 || !IsValidCloseCode(code)) return false;
        if (!StringIsValidUtf8(reason)) return false;
        std::lock_guard<std::mutex> lock(sendMutex_);
        bool expected = false;
        if (!closeSent_.compare_exchange_strong(expected, true)) return true;
        std::string payload;
        payload.push_back(static_cast<char>((code >> 8) & 0xFF));
        payload.push_back(static_cast<char>(code & 0xFF));
        payload += reason;
        std::string frame;
        BuildServerFrame(8, payload, true, false, frame);
        return SendFrameLocked(frame);
    }

    void CloseFromApi() {
        if (!open_) {
            stopped_ = true;
            Stop();
            return;
        }
        SendClose(1000, std::string());
        NotifyClose(1000, std::string());
        stopped_ = true;
        open_ = false;
        Stop();
    }

    void Tick(std::chrono::steady_clock::time_point now) {
        if (!open_ || options_.heartbeatIntervalMs <= 0) return;
        const int interval = options_.heartbeatIntervalMs;
        if (pingOutstanding_ &&
            std::chrono::duration_cast<std::chrono::milliseconds>(
                now - lastPing_).count() > interval * 2) {
            CloseFromApi();
            return;
        }
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                now - lastActivity_).count() >= interval) {
            if (SendPing(std::string())) {
                lastPing_ = now;
                pingOutstanding_ = true;
            }
        }
    }

protected:
    std::unique_ptr<SocketSendContext> EncodeMessage(const BYTE* data,
                                                     size_t size) override {
        return MakeSendContext(data, size);
    }

    bool OnRecvData(SocketRecvContext* ctx, DWORD bytes) override {
        if (stopped_ || !ctx || !ctx->buffer || bytes == 0) return true;
        lastActivity_ = std::chrono::steady_clock::now();
        if (secure_) {
            if (!tls_) {
                StopConnection("TLS not started");
                return true;
            }
            std::string plaintext;
            bool closed = false;
            {
                std::lock_guard<std::mutex> lock(sendMutex_);
                TlsIoResult result;
                if (!tls_->Feed(ctx->buffer, bytes, result)) {
                    StopConnection(result.error.empty() ? "TLS read failed" : result.error);
                    return true;
                }
                if (!SendCiphertext(result.outbound)) return true;
                plaintext.swap(result.plaintext);
                closed = result.closed;
            }
            if (!plaintext.empty()) {
                buffer_.append(plaintext);
                if (!open_) ParseHandshake();
                else OnFrameData(plaintext);
            }
            if (closed) StopConnection("TLS closed");
        } else {
            buffer_.append(reinterpret_cast<const char*>(ctx->buffer), bytes);
            if (!open_) ParseHandshake();
            else OnFrameData(std::string(reinterpret_cast<const char*>(ctx->buffer),
                                         bytes));
        }
        return true;
    }

private:
    bool SendCiphertext(const std::string& data) {
        size_t offset = 0;
        while (offset < data.size()) {
            const size_t chunk = (std::min)(kMaxTcpMessage, data.size() - offset);
            if (!Send(reinterpret_cast<const BYTE*>(data.data() + offset), chunk)) {
                StopConnection("send failed");
                return false;
            }
            offset += chunk;
        }
        return true;
    }

    bool SendBytesLocked(const std::string& data) {
        if (data.empty()) return true;
        if (!secure_) {
            size_t offset = 0;
            while (offset < data.size()) {
                const size_t chunk = (std::min)(kMaxTcpMessage, data.size() - offset);
                if (!Send(reinterpret_cast<const BYTE*>(data.data() + offset), chunk)) {
                    StopConnection("send failed");
                    return false;
                }
                offset += chunk;
            }
            return true;
        }
        if (!tls_) return false;
        TlsIoResult result;
        if (!tls_->Write(data.data(), data.size(), result)) {
            StopConnection(result.error.empty() ? "TLS write failed" : result.error);
            return false;
        }
        if (!SendCiphertext(result.outbound)) return false;
        if (result.consumed < data.size()) {
            pendingTls_.append(data.data() + result.consumed,
                               data.size() - result.consumed);
        }
        if (result.closed) {
            StopConnection("TLS closed");
            return false;
        }
        while (!pendingTls_.empty()) {
            TlsIoResult next;
            if (!tls_->Write(pendingTls_.data(), pendingTls_.size(), next)) {
                StopConnection(next.error.empty() ? "TLS write failed" : next.error);
                return false;
            }
            if (!SendCiphertext(next.outbound)) return false;
            if (next.consumed == 0) break;
            pendingTls_.erase(0, next.consumed);
        }
        return true;
    }

    bool SendFrameLocked(const std::string& frame) {
        return SendBytesLocked(frame);
    }

    void ParseHandshake() {
        if (stopped_ || open_) return;
        const size_t headerEnd = buffer_.find("\r\n\r\n");
        if (headerEnd == std::string::npos) {
            if (buffer_.size() > kMaxHandshakeBytes)
                StopConnection("websocket handshake too large");
            return;
        }
        const std::string head = buffer_.substr(0, headerEnd);
        const std::string remainder = buffer_.substr(headerEnd + 4);
        buffer_.clear();
        const size_t lineEnd = head.find("\r\n");
        if (lineEnd == std::string::npos) {
            RejectHandshake("bad request line");
            return;
        }
        const std::string requestLine = head.substr(0, lineEnd);
        const size_t firstSpace = requestLine.find(' ');
        const size_t secondSpace = firstSpace == std::string::npos
            ? std::string::npos : requestLine.find(' ', firstSpace + 1);
        if (firstSpace == std::string::npos || secondSpace == std::string::npos) {
            RejectHandshake("bad request line");
            return;
        }
        const std::string method = requestLine.substr(0, firstSpace);
        const std::string version = requestLine.substr(secondSpace + 1);
        target_ = requestLine.substr(firstSpace + 1,
                                     secondSpace - firstSpace - 1);
        if (!StringEqualsIgnoreCase(method, "GET") || !StringStartsWithNoCase(version, "HTTP/1.1")) {
            RejectHandshake("websocket requires GET HTTP/1.1");
            return;
        }

        HttpHeaders headers(HttpHeaders::Preset::Empty);
        if (!headers.Load(head.substr(lineEnd + 2))) {
            RejectHandshake("bad request headers");
            return;
        }
        handshakeHeaders_ = headers;
        if (!HasToken(headers.Get("Upgrade"), "websocket") ||
            !HasToken(headers.Get("Connection"), "upgrade") ||
            StringTrimCopy(headers.Get("Sec-WebSocket-Version")) != "13") {
            RejectHandshake("invalid websocket upgrade");
            return;
        }
        const std::string key = StringTrimCopy(headers.Get("Sec-WebSocket-Key"));
        std::string accept;
        if (key.empty() || !ComputeAccept(key, accept)) {
            RejectHandshake("invalid websocket key");
            return;
        }

        std::string selectedProtocol;
        if (!options_.subprotocols.empty()) {
            for (const std::string& offered : StringTokenize(
                     headers.Get("Sec-WebSocket-Protocol"), ",")) {
                const std::string candidate = StringTrimCopy(offered);
                if (candidate.empty()) continue;
                for (const std::string& supported : options_.subprotocols) {
                    if (candidate == supported) {
                        selectedProtocol = candidate;
                        break;
                    }
                }
                if (!selectedProtocol.empty()) break;
            }
        }

        std::string responseExtensions;
        const std::string offeredExtensions =
            headers.Get("Sec-WebSocket-Extensions");
        if (options_.enableCompression &&
            MakeLowerString(offeredExtensions).find("permessage-deflate") != std::string::npos) {
            responseExtensions =
                "permessage-deflate; client_no_context_takeover; server_no_context_takeover";
            std::string error;
            if (!compression_.Configure(responseExtensions, error)) {
                responseExtensions.clear();
            } else {
                compressionEnabled_ = true;
            }
        }

        std::string response = "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " + accept + "\r\n";
        if (!selectedProtocol.empty())
            response += "Sec-WebSocket-Protocol: " + selectedProtocol + "\r\n";
        if (!responseExtensions.empty())
            response += "Sec-WebSocket-Extensions: " + responseExtensions + "\r\n";
        response += "\r\n";

        {
            std::lock_guard<std::mutex> lock(sendMutex_);
            if (!SendBytesLocked(response)) return;
        }
        subprotocol_ = selectedProtocol;
        open_ = true;
        lastActivity_ = std::chrono::steady_clock::now();
        if (onOpen_) onOpen_(facade_);
        if (!remainder.empty()) OnFrameData(remainder);
    }

    void RejectHandshake(const std::string& reason) {
        const std::string response = "HTTP/1.1 400 Bad Request\r\n"
            "Content-Length: " + std::to_string(reason.size()) + "\r\n"
            "Connection: close\r\n\r\n" + reason;
        {
            std::lock_guard<std::mutex> lock(sendMutex_);
            SendBytesLocked(response);
        }
        StopConnection(reason);
    }

    void OnFrameData(const std::string& data) {
        if (stopped_) return;
        frameBuffer_.append(data);
        for (;;) {
            if (frameBuffer_.size() < 2) return;
            const unsigned char first = static_cast<unsigned char>(frameBuffer_[0]);
            const unsigned char second = static_cast<unsigned char>(frameBuffer_[1]);
            const bool fin = (first & 0x80) != 0;
            const bool rsv1 = (first & 0x40) != 0;
            const uint8_t opcode = first & 0x0F;
            const bool masked = (second & 0x80) != 0;
            uint64_t length = second & 0x7F;
            size_t position = 2;
            if ((first & 0x30) != 0) {
                ProtocolError("RSV2/RSV3 must be zero");
                return;
            }
            if (!masked) {
                ProtocolError("client websocket frames must be masked");
                return;
            }
            if (length == 126) {
                if (frameBuffer_.size() < 4) return;
                length = (static_cast<unsigned char>(frameBuffer_[2]) << 8) |
                    static_cast<unsigned char>(frameBuffer_[3]);
                position = 4;
            } else if (length == 127) {
                if (frameBuffer_.size() < 10) return;
                if (static_cast<unsigned char>(frameBuffer_[2]) & 0x80) {
                    ProtocolError("invalid frame length");
                    return;
                }
                length = 0;
                for (size_t i = 0; i < 8; ++i)
                    length = (length << 8) | static_cast<unsigned char>(frameBuffer_[2 + i]);
                position = 10;
            }
            if (length > options_.maxMessageBytes) {
                ProtocolError("frame too large");
                return;
            }
            if (frameBuffer_.size() < position + 4 +
                static_cast<size_t>(length)) return;
            unsigned char mask[4];
            std::memcpy(mask, frameBuffer_.data() + position, 4);
            position += 4;
            std::string payload = frameBuffer_.substr(
                position, static_cast<size_t>(length));
            for (size_t i = 0; i < payload.size(); ++i)
                payload[i] = static_cast<char>(
                    static_cast<unsigned char>(payload[i]) ^ mask[i % 4]);
            frameBuffer_.erase(0, position + static_cast<size_t>(length));
            HandleFrame(fin, opcode, rsv1, payload);
            if (stopped_) return;
        }
    }

    void HandleFrame(bool fin, uint8_t opcode, bool rsv1,
                     const std::string& payload) {
        lastActivity_ = std::chrono::steady_clock::now();
        if (opcode >= 0x8) {
            if (!fin || rsv1 || payload.size() > kMaxControlPayload) {
                ProtocolError("invalid control frame");
                return;
            }
            if (opcode == 0x8) {
                HandleCloseFrame(payload);
            } else if (opcode == 0x9) {
                SendPong(payload);
                WebSocketMessage message;
                message.type = WebSocketMessage::Type::Ping;
                message.data = payload;
                if (onMessage_) onMessage_(facade_, message);
            } else if (opcode == 0xA) {
                pingOutstanding_ = false;
                WebSocketMessage message;
                message.type = WebSocketMessage::Type::Pong;
                message.data = payload;
                if (onMessage_) onMessage_(facade_, message);
            } else {
                ProtocolError("unknown control opcode");
            }
            return;
        }

        if (opcode == 0x0) {
            if (!assembling_) {
                ProtocolError("unexpected continuation");
                return;
            }
            if (rsv1) {
                ProtocolError("RSV1 on continuation");
                return;
            }
        } else if (opcode == 0x1 || opcode == 0x2) {
            if (assembling_) {
                ProtocolError("nested data message");
                return;
            }
            if (rsv1 && !compressionEnabled_) {
                ProtocolError("compressed frame without extension");
                return;
            }
            assembling_ = true;
            messageOpcode_ = opcode;
            messageCompressed_ = rsv1;
            messageBuffer_.clear();
        } else {
            ProtocolError("unknown data opcode");
            return;
        }

        if (messageBuffer_.size() > options_.maxMessageBytes - payload.size()) {
            ProtocolError("message too large");
            return;
        }
        messageBuffer_ += payload;
        if (!fin) return;

        std::string data = std::move(messageBuffer_);
        messageBuffer_.clear();
        const uint8_t messageOpcode = messageOpcode_;
        const bool compressed = messageCompressed_;
        assembling_ = false;
        messageOpcode_ = 0;
        messageCompressed_ = false;

        if (compressed) {
            std::string decoded;
            std::string error;
            if (!compression_.Decompress(data, decoded,
                                         options_.maxMessageBytes, error)) {
                ProtocolError(error);
                return;
            }
            data.swap(decoded);
        }
        if (messageOpcode == 0x1 && !StringIsValidUtf8(data)) {
            ProtocolError("invalid UTF-8 text");
            return;
        }
        WebSocketMessage message;
        message.type = messageOpcode == 0x1
            ? WebSocketMessage::Type::Text : WebSocketMessage::Type::Binary;
        message.data = std::move(data);
        if (onMessage_) onMessage_(facade_, message);
    }

    void HandleCloseFrame(const std::string& payload) {
        uint16_t code = 1005;
        std::string reason;
        if (payload.size() == 1) {
            ProtocolError("invalid close payload");
            return;
        }
        if (payload.size() >= 2) {
            code = (static_cast<unsigned char>(payload[0]) << 8) |
                static_cast<unsigned char>(payload[1]);
            reason = payload.substr(2);
            if (!IsValidCloseCode(code) || !StringIsValidUtf8(reason)) {
                ProtocolError("invalid close code/reason");
                return;
            }
        }
        if (!closeSent_.load()) SendClose(code == 1005 ? 1000 : code, reason);
        NotifyClose(code, reason);
        stopped_ = true;
        open_ = false;
        Stop();
    }

    void ProtocolError(const std::string& error) {
        if (stopped_) return;
        if (!closeSent_.load()) {
            const std::string reason = error.size() > 123 ? error.substr(0, 123) : error;
            SendClose(1002, reason);
        }
        NotifyClose(1002, error);
        stopped_ = true;
        open_ = false;
        Stop();
    }

    void NotifyClose(uint16_t code, const std::string& reason) {
        if (closeNotified_) return;
        closeNotified_ = true;
        if (onClose_) onClose_(facade_, code, reason);
    }

    void StopConnection(const std::string& error) {
        if (stopped_) return;
        stopped_ = true;
        (void)error;
        NotifyClose(1006, error);
        Stop();
    }

    TlsServerContext* tlsContext_ = nullptr;
    bool secure_ = false;
    WebSocketServerOptions options_;
    uint64_t id_ = 0;
    std::shared_ptr<WsConnectionState> state_;
    OpenFn onOpen_;
    MessageFn onMessage_;
    CloseFn onClose_;
    GoneFn onGone_;
    WebSocketServerConnection facade_;

    std::string remoteAddress_;
    std::string subprotocol_;
    std::string target_;
    HttpHeaders handshakeHeaders_{ HttpHeaders::Preset::Empty };
    std::unique_ptr<TlsServerSession> tls_;
    std::string buffer_;
    std::string pendingTls_;
    std::string frameBuffer_;
    std::string messageBuffer_;
    uint8_t messageOpcode_ = 0;
    bool messageCompressed_ = false;
    bool assembling_ = false;
    bool open_ = false;
    bool stopped_ = false;
    std::atomic<bool> closeSent_{ false };
    bool closeNotified_ = false;
    bool compressionEnabled_ = false;
    PerMessageDeflate compression_;
    std::mutex sendMutex_;
    std::chrono::steady_clock::time_point lastActivity_{};
    std::chrono::steady_clock::time_point lastPing_{};
    bool pingOutstanding_ = false;
};

}  // namespace

class WebSocketServer::Impl final : public CustomServer {
public:
    Impl() {
        AttachEvent([this](CustomSocket* object, SocketEventType type) {
            if (type == SocketEventType::CONNECTED) {
                auto* connection = static_cast<WsServerConnection*>(object);
                if (connection) connection->StartProtocol();
            }
            return true;
        });
    }

    ~Impl() override {
        Stop();
    }

    void SetOpenHandler(OpenHandler handler) { openHandler_ = std::move(handler); }
    void SetMessageHandler(MessageHandler handler) { messageHandler_ = std::move(handler); }
    void SetCloseHandler(CloseHandler handler) { closeHandler_ = std::move(handler); }

    bool Start(const WebSocketServerOptions& options) {
        if (GetRunningStatus()) {
            lastError_ = "websocket server is already running";
            return false;
        }
        options_ = options;
        if (options_.maxMessageBytes == 0)
            options_.maxMessageBytes = 32 * 1024 * 1024;
        if (options_.tls) {
            TlsServerOptions tlsOptions;
            tlsOptions.certFile = options_.certFile;
            tlsOptions.keyFile = options_.keyFile;
            tlsOptions.caFile = options_.caFile;
            tlsOptions.caPath = options_.caPath;
            tlsOptions.requireClientCert = options_.requireClientCert;
            tlsContext_.reset(new TlsServerContext(tlsOptions));
            if (!tlsContext_->IsValid()) {
                lastError_ = tlsContext_->Error();
                tlsContext_.reset();
                return false;
            }
        } else {
            tlsContext_.reset();
        }
        if (!Bind(options_.bindAddress, options_.port)) {
            lastError_ = "websocket server bind failed";
            return false;
        }
        if (!CustomServer::Start()) {
            lastError_ = "websocket server start failed";
            return false;
        }
        return true;
    }

    void Stop() {
        CustomServer::Stop();
        connections_.clear();
        {
            std::lock_guard<std::mutex> lock(statesMutex_);
            states_.clear();
        }
        tlsContext_.reset();
    }

    bool IsRunning() const { return GetRunningStatus(); }
    uint16_t GetPort() const { return GetLocalPort(); }
    std::string LastError() const { return lastError_; }

    bool SendText(uint64_t id, const std::string& text) {
        auto state = FindState(id);
        if (!state) return false;
        std::lock_guard<std::mutex> lock(state->mutex);
        return state->connection && state->connection->SendText(text);
    }

    bool SendBinary(uint64_t id, const std::string& data) {
        auto state = FindState(id);
        if (!state) return false;
        std::lock_guard<std::mutex> lock(state->mutex);
        return state->connection && state->connection->SendBinary(data);
    }

    bool SendPing(uint64_t id, const std::string& payload) {
        auto state = FindState(id);
        if (!state) return false;
        std::lock_guard<std::mutex> lock(state->mutex);
        return state->connection && state->connection->SendPing(payload);
    }

    bool CloseConnection(uint64_t id, uint16_t code, const std::string& reason) {
        auto state = FindState(id);
        if (!state) return false;
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->connection) return false;
        return state->connection->SendClose(code, reason);
    }

    size_t BroadcastText(const std::string& text) {
        size_t count = 0;
        for (const auto& state : SnapshotStates()) {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (state->connection && state->connection->SendText(text)) ++count;
        }
        return count;
    }

    size_t BroadcastBinary(const std::string& data) {
        size_t count = 0;
        for (const auto& state : SnapshotStates()) {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (state->connection && state->connection->SendBinary(data)) ++count;
        }
        return count;
    }

protected:
    std::unique_ptr<CustomConnection> OnAccept(SOCKET clientSock,
        const sockaddr_in& remoteAddr) override {
        const uint64_t id = nextId_++;
        auto state = std::make_shared<WsConnectionState>();
        auto connection = std::make_unique<WsServerConnection>(
            clientSock, remoteAddr, tlsContext_.get(), options_.tls,
            options_, id, state,
            [this](WebSocketServerConnection& c) {
                if (openHandler_) openHandler_(c);
            },
            [this](WebSocketServerConnection& c, const WebSocketMessage& m) {
                if (messageHandler_) messageHandler_(c, m);
            },
            [this](WebSocketServerConnection& c, uint16_t code,
                   const std::string& reason) {
                if (closeHandler_) closeHandler_(c, code, reason);
            },
            [this, id](WsServerConnection* c) {
                for (auto it = connections_.begin(); it != connections_.end(); ++it) {
                    if (*it == c) {
                        connections_.erase(it);
                        break;
                    }
                }
                std::lock_guard<std::mutex> lock(statesMutex_);
                states_.erase(id);
            });
        WsServerConnection* raw = connection.get();
        connections_.push_back(raw);
        {
            std::lock_guard<std::mutex> lock(statesMutex_);
            states_[id] = state;
        }
        connection->AttachEvent([this, raw](CustomSocket*, SocketEventType type) {
            return NotifyFrom(raw, type);
        });
        return connection;
    }

    void OnLoopTick() override {
        CustomServer::OnLoopTick();
        const auto now = std::chrono::steady_clock::now();
        for (size_t i = 0; i < connections_.size();) {
            WsServerConnection* connection = connections_[i];
            connection->Tick(now);
            if (i < connections_.size() && connections_[i] == connection)
                ++i;
        }
    }

private:
    std::shared_ptr<WsConnectionState> FindState(uint64_t id) {
        std::lock_guard<std::mutex> lock(statesMutex_);
        const auto it = states_.find(id);
        return it == states_.end() ? nullptr : it->second;
    }

    std::vector<std::shared_ptr<WsConnectionState>> SnapshotStates() {
        std::vector<std::shared_ptr<WsConnectionState>> result;
        std::lock_guard<std::mutex> lock(statesMutex_);
        result.reserve(states_.size());
        for (const auto& item : states_) result.push_back(item.second);
        return result;
    }

    OpenHandler openHandler_;
    MessageHandler messageHandler_;
    CloseHandler closeHandler_;
    WebSocketServerOptions options_;
    std::unique_ptr<TlsServerContext> tlsContext_;
    std::vector<WsServerConnection*> connections_;
    std::mutex statesMutex_;
    std::unordered_map<uint64_t, std::shared_ptr<WsConnectionState>> states_;
    std::atomic<uint64_t> nextId_{ 1 };
    std::string lastError_;
};

// ---------------------------------------------------------------- facade

WebSocketOptions::WebSocketOptions()
    : headers(HttpHeaders::Preset::Empty) {
}

WebSocketClient::WebSocketClient()
    : impl_(new Impl()) {
}

WebSocketClient::~WebSocketClient() = default;

bool WebSocketClient::Connect(const std::string& url,
                              const WebSocketOptions& options) {
    return impl_->Connect(url, options);
}

bool WebSocketClient::IsOpen() const {
    return impl_->IsOpen();
}

std::string WebSocketClient::LastError() const {
    return impl_->LastError();
}

std::string WebSocketClient::SelectedSubprotocol() const {
    return impl_->SelectedSubprotocol();
}

bool WebSocketClient::CompressionEnabled() const {
    return impl_->CompressionEnabled();
}

bool WebSocketClient::SendText(const std::string& text) {
    return impl_->SendText(text);
}

bool WebSocketClient::SendBinary(const std::string& data) {
    return impl_->SendBinary(data);
}

bool WebSocketClient::SendPing(const std::string& payload) {
    return impl_->SendPing(payload);
}

bool WebSocketClient::SendPong(const std::string& payload) {
    return impl_->SendPong(payload);
}

bool WebSocketClient::SendClose(uint16_t code, const std::string& reason) {
    return impl_->SendClose(code, reason);
}

bool WebSocketClient::Receive(WebSocketMessage& message, int timeoutMs) {
    return impl_->Receive(message, timeoutMs);
}

void WebSocketClient::Close() {
    impl_->Close();
}

WebSocketServerConnection::WebSocketServerConnection(void* impl)
    : impl_(impl) {
}

uint64_t WebSocketServerConnection::Id() const {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection ? connection->Id() : 0;
}

std::string WebSocketServerConnection::RemoteAddress() const {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection ? connection->RemoteAddress() : std::string();
}

std::string WebSocketServerConnection::Subprotocol() const {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection ? connection->Subprotocol() : std::string();
}

std::string WebSocketServerConnection::Target() const {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection ? connection->Target() : std::string();
}

HttpHeaders WebSocketServerConnection::Headers() const {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection ? connection->Headers() : HttpHeaders(HttpHeaders::Preset::Empty);
}

bool WebSocketServerConnection::IsOpen() const {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection && connection->IsOpen();
}

bool WebSocketServerConnection::SendText(const std::string& text) {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection && connection->SendText(text);
}

bool WebSocketServerConnection::SendBinary(const std::string& data) {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection && connection->SendBinary(data);
}

bool WebSocketServerConnection::SendPing(const std::string& payload) {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection && connection->SendPing(payload);
}

bool WebSocketServerConnection::SendPong(const std::string& payload) {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection && connection->SendPong(payload);
}

bool WebSocketServerConnection::SendClose(uint16_t code,
                                          const std::string& reason) {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    return connection && connection->SendClose(code, reason);
}

void WebSocketServerConnection::Close() {
    auto* connection = static_cast<WsServerConnection*>(impl_);
    if (connection) connection->CloseFromApi();
}

WebSocketServer::WebSocketServer()
    : impl_(new Impl()) {
}

WebSocketServer::~WebSocketServer() = default;

void WebSocketServer::SetOpenHandler(OpenHandler handler) {
    impl_->SetOpenHandler(std::move(handler));
}

void WebSocketServer::SetMessageHandler(MessageHandler handler) {
    impl_->SetMessageHandler(std::move(handler));
}

void WebSocketServer::SetCloseHandler(CloseHandler handler) {
    impl_->SetCloseHandler(std::move(handler));
}

bool WebSocketServer::SendText(uint64_t id, const std::string& text) {
    return impl_->SendText(id, text);
}

bool WebSocketServer::SendBinary(uint64_t id, const std::string& data) {
    return impl_->SendBinary(id, data);
}

bool WebSocketServer::SendPing(uint64_t id, const std::string& payload) {
    return impl_->SendPing(id, payload);
}

bool WebSocketServer::CloseConnection(uint64_t id, uint16_t code,
                                      const std::string& reason) {
    return impl_->CloseConnection(id, code, reason);
}

size_t WebSocketServer::BroadcastText(const std::string& text) {
    return impl_->BroadcastText(text);
}

size_t WebSocketServer::BroadcastBinary(const std::string& data) {
    return impl_->BroadcastBinary(data);
}

bool WebSocketServer::Start(const WebSocketServerOptions& options) {
    return impl_->Start(options);
}

void WebSocketServer::Stop() {
    impl_->Stop();
}

bool WebSocketServer::IsRunning() const {
    return impl_->IsRunning();
}

uint16_t WebSocketServer::GetPort() const {
    return impl_->GetPort();
}

std::string WebSocketServer::LastError() const {
    return impl_->LastError();
}

}  // namespace nbase

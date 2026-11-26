// WebSocket client (RFC 6455) built on the existing socket/TLS layer.
//
// The public API is intentionally small: connect, send text/binary, receive
// messages (including control events), and close.  It supports ws:// and
// wss://, fragmentation, ping/pong, close codes, and permessage-deflate.

#ifndef BASE_NETWORK_WSS_UTIL_H_
#define BASE_NETWORK_WSS_UTIL_H_

#include "base/base_export.h"
#include "base/network/http_util.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nbase {

struct BASE_EXPORT WebSocketMessage {
    enum class Type {
        Text,
        Binary,
        Ping,
        Pong,
        Close
    };

    Type        type = Type::Text;
    std::string data;
    uint16_t    closeCode = 1005;
    std::string closeReason;
};

struct BASE_EXPORT WebSocketOptions {
    WebSocketOptions();

    // Custom handshake headers.  The class is default-constructed with
    // HttpHeaders::Preset::Empty, so no HTTP request defaults are sent.
    HttpHeaders              headers;
    std::vector<std::string> subprotocols;
    std::string              origin;

    bool        verifyPeer = true;
    std::string caFile;
    std::string caPath;

    // HTTP(S)/SOCKS5 代理；wss 使用 CONNECT。
    ProxyOptions proxy;
    // WebSocket Upgrade 3xx 自动跟随。
    bool        followRedirects = true;
    int         maxRedirects = 5;

    int    timeoutMs = 10000;
    size_t maxMessageBytes = 32 * 1024 * 1024;

    // Offer permessage-deflate.  The client supports both context takeover
    // and no-context-takeover responses.
    bool enableCompression = true;
    // 自动心跳：每隔该毫秒数发送 Ping；0 表示关闭。
    int  heartbeatIntervalMs = 0;
};

class BASE_EXPORT WebSocketClient {
public:
    WebSocketClient();
    ~WebSocketClient();

    WebSocketClient(const WebSocketClient&) = delete;
    WebSocketClient& operator=(const WebSocketClient&) = delete;

    // Blocking connect + HTTP Upgrade handshake.
    bool Connect(const std::string& url,
                 const WebSocketOptions& options = WebSocketOptions());

    bool IsOpen() const;
    std::string LastError() const;
    std::string SelectedSubprotocol() const;
    bool CompressionEnabled() const;

    bool SendText(const std::string& text);
    bool SendBinary(const std::string& data);
    bool SendPing(const std::string& payload = std::string());
    bool SendPong(const std::string& payload = std::string());
    bool SendClose(uint16_t code = 1000, const std::string& reason = std::string());

    // timeoutMs < 0 waits indefinitely.  Ping/Pong/Close control frames are
    // also delivered through this queue; Ping is answered automatically.
    bool Receive(WebSocketMessage& message, int timeoutMs = -1);

    // Sends a close frame, waits briefly for the peer's close, then stops.
    void Close();

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

// ============================ WebSocket 服务端 ============================
// 支持 ws/wss、RFC6455、子协议、permessage-deflate、心跳、按连接发送与广播。
// Open/Message/Close 回调在服务器 IOCP 线程执行；回调内可直接 Send，
// 回调返回后连接对象不应被保存，异步发送请使用 WebSocketServer::SendText(id, ...)。
struct BASE_EXPORT WebSocketServerOptions {
    std::string bindAddress = "0.0.0.0";
    uint16_t    port = 0;

    bool        tls = false;
    std::string certFile;
    std::string keyFile;
    std::string caFile;
    std::string caPath;
    bool        requireClientCert = false;

    std::vector<std::string> subprotocols;
    bool   enableCompression = true;
    size_t maxMessageBytes = 32 * 1024 * 1024;
    int    heartbeatIntervalMs = 0;  // 0 = disabled
};

class WebSocketServer;

class BASE_EXPORT WebSocketServerConnection {
public:
    // Internal: server-owned connection facade; not constructed by callers.
    explicit WebSocketServerConnection(void* impl);
    WebSocketServerConnection(const WebSocketServerConnection&) = delete;
    WebSocketServerConnection& operator=(const WebSocketServerConnection&) = delete;

    uint64_t    Id() const;
    std::string RemoteAddress() const;
    std::string Subprotocol() const;
    std::string Target() const;
    HttpHeaders Headers() const;
    bool        IsOpen() const;

    bool SendText(const std::string& text);
    bool SendBinary(const std::string& data);
    bool SendPing(const std::string& payload = std::string());
    bool SendPong(const std::string& payload = std::string());
    bool SendClose(uint16_t code = 1000, const std::string& reason = std::string());
    void Close();

private:
    friend class WebSocketServer;
    void* impl_ = nullptr;
};

class BASE_EXPORT WebSocketServer {
public:
    using OpenHandler = std::function<void(WebSocketServerConnection&)>;
    using MessageHandler = std::function<void(WebSocketServerConnection&,
                                              const WebSocketMessage&)>;
    using CloseHandler = std::function<void(WebSocketServerConnection&,
                                            uint16_t,
                                            const std::string&)>;

    WebSocketServer();
    ~WebSocketServer();

    WebSocketServer(const WebSocketServer&) = delete;
    WebSocketServer& operator=(const WebSocketServer&) = delete;

    void SetOpenHandler(OpenHandler handler);
    void SetMessageHandler(MessageHandler handler);
    void SetCloseHandler(CloseHandler handler);

    bool        SendText(uint64_t id, const std::string& text);
    bool        SendBinary(uint64_t id, const std::string& data);
    bool        SendPing(uint64_t id, const std::string& payload = std::string());
    bool        CloseConnection(uint64_t id, uint16_t code = 1000,
                                const std::string& reason = std::string());
    size_t      BroadcastText(const std::string& text);
    size_t      BroadcastBinary(const std::string& data);

    bool     Start(const WebSocketServerOptions& options);
    void     Stop();
    bool     IsRunning() const;
    uint16_t GetPort() const;
    std::string LastError() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nbase

#endif  // BASE_NETWORK_WSS_UTIL_H_

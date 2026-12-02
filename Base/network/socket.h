#pragma once

// IOCP 网络层：Socket / ConnLike / Connection / Datagram / Server / Client。
// 本文件仅支持 Windows（依赖 IOCP + AcceptEx/ConnectEx）。
// 完成包路由：优先使用 SocketIoContext::self（共享 IOCP 时指向 Connection），
// 其次使用完成键。Server/Client 与各自的 Connection 共用同一个完成端口。

#include "base/network/nio_base.h"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#if !defined(OS_WIN)
#error "network/socket.h 仅支持 Windows（IOCP）"
#endif
#include <mswsock.h>

namespace nbase {

// ============================ 常量 ============================
// 原全局宏改为 constexpr，避免宏污染；长度单位均为字节。
inline constexpr size_t kRecvBufSize       = 64 * 1024;       // 单次接收缓冲
inline constexpr size_t kRecvPoolSize      = 4;               // UDP 并发接收上下文数
inline constexpr size_t kAcceptPoolSize    = 8;               // 服务端并发 AcceptEx 数
inline constexpr size_t kMaxPendingSends   = 256;             // 单连接在途发送上限
inline constexpr size_t kMaxUdpPayload     = 1472;
inline constexpr size_t kMaxTcpMessage     = DATA1M;          // 单条 TCP 消息上限
inline constexpr size_t kMaxSendQueueSize  = 1024;            // 待发送消息条数上限
inline constexpr size_t kMaxRecvStreamSize = 4 * DATA1M;      // 拆包缓冲上限
inline constexpr DWORD  kIocpWaitMs        = 100;             // 监听线程等待粒度

enum class ErrorType { None, Win32, Wsa };

// ============================ IOCP 封装 ============================
class Iocp {
public:
    Iocp() = default;
    ~Iocp();
    Iocp(const Iocp&) = delete;
    Iocp& operator=(const Iocp&) = delete;

    bool Create();                                  // 创建并持有
    bool Attach(HANDLE hiocp);                      // 复用外部端口（不持有）
    bool Associate(HANDLE s, ULONG_PTR key);        // key 约定为 CustomSocket*
    void Destroy();                                 // 仅关闭自己持有的端口

    DWORD     GetError() const     { return lastErr_; }
    ErrorType GetErrorType() const { return lastErrType_; }
    bool      IsOwner() const      { return owns_; }
    HANDLE    Get() const          { return h_; }
    explicit operator HANDLE() const { return h_; }
    explicit operator bool() const   { return h_ != nullptr; }

private:
    void SetError(ErrorType type, DWORD err) { lastErrType_ = type; lastErr_ = err; }
    void ClearError() { lastErrType_ = ErrorType::None; lastErr_ = 0; }

    ErrorType lastErrType_ = ErrorType::None;
    DWORD     lastErr_     = 0;
    bool      owns_        = false;
    HANDLE    h_           = nullptr;
};

class CustomSocket;

enum class SocketType {
    socketNone,    // 未设置
    socketServer,  // TCP 服务端
    socketClient,  // TCP 客户端
    socketDatagram,// UDP
    socketRAW      // 其他协议
};

enum class SocketEventType {
    RECV_DATA,     // 收到数据（UDP：GetCurrentRecvCtx；TCP：GetCurrentMessage）
    SEND_DONE,     // 异步发送完成
    SEND_ERROR,    // 异步发送失败
    CONNECTED,     // TCP 连接建立（客户端连接成功 / 服务端 accept 成功）
    DISCONNECTED,  // TCP 对端关闭或异常断开
    ERROR_OCCUR,   // 通用 I/O 错误（错误码见 GetSocketLastError()）
    SOCKET_CLOSED  // 监听循环已退出
};

enum class Socketop : int { NONE, RECV, SEND, ACCEPT, CONNECT };

enum class SocketConnectionRole { SERVER, CLIENT };

using SocketEvent = std::function<bool(CustomSocket* EventObject, SocketEventType EventType)>;

// ============================ I/O 上下文 ============================
// OVERLAPPED 必须是首成员：完成包通过 &ov 回传，再由 FromOverlapped 还原。
struct SocketIoContext {
    OVERLAPPED ov{};
    Socketop   op          = Socketop::NONE;
    SOCKET     sock        = INVALID_SOCKET;
    WSABUF     wsaBuf{};
    DWORD      bytesTransferred = 0;
    DWORD      errCode          = 0;
    CustomSocket* self          = nullptr;  // 所属对象：共享 IOCP 时按此路由完成包

    SocketIoContext() = default;
    SocketIoContext(const SocketIoContext&) = delete;
    SocketIoContext& operator=(const SocketIoContext&) = delete;

    void SetBuffer(PBYTE data, size_t size) {
        wsaBuf.buf = reinterpret_cast<char*>(data);
        wsaBuf.len = static_cast<ULONG>(size);
    }
    void ResetOverlapped() {
        ZeroMemory(&ov, sizeof(ov));
        bytesTransferred = 0;
        errCode          = 0;
    }
    static SocketIoContext* FromOverlapped(LPOVERLAPPED pov) {
        return reinterpret_cast<SocketIoContext*>(pov);
    }
};
static_assert(offsetof(SocketIoContext, ov) == 0, "OVERLAPPED 必须是 SocketIoContext 的首成员");
static_assert(std::is_standard_layout<SocketIoContext>::value, "SocketIoContext 必须是标准布局");

struct SocketRecvContext : SocketIoContext {
    SocketRecvContext()
        : buffer(static_cast<PBYTE>(malloc(kRecvBufSize)))
        , capacity(buffer ? kRecvBufSize : 0) {
        op = Socketop::RECV;
        SetBuffer(buffer, capacity);
    }
    ~SocketRecvContext() { free(buffer); }
    SocketRecvContext(const SocketRecvContext&) = delete;
    SocketRecvContext& operator=(const SocketRecvContext&) = delete;

    PBYTE       buffer;       // 接收缓冲（本对象拥有）
    size_t      capacity;     // 缓冲容量；数据长度见 bytesTransferred / wsaBuf.len
    sockaddr_in from{};       // 来源地址（仅 UDP）
    int         fromLen = 0;  // 仅 UDP
};

struct SocketSendContext : SocketIoContext {
    SocketSendContext() { op = Socketop::SEND; }
    ~SocketSendContext() { if (owned) free(buffer); }
    SocketSendContext(const SocketSendContext&) = delete;
    SocketSendContext& operator=(const SocketSendContext&) = delete;

    PBYTE       buffer = nullptr; // 发送数据
    size_t      size   = 0;
    size_t      offset = 0;       // 已发送偏移（TCP 部分发送时续发）
    sockaddr_in to{};             // 目标地址（仅 UDP）
    bool        owned  = false;   // buffer 是否由本对象 free
};

struct SocketAcceptContext : SocketIoContext {
    static constexpr size_t kAddrLen = sizeof(sockaddr_in) + 16;
    static constexpr size_t kBufLen  = 2 * kAddrLen;

    SocketAcceptContext()
        : addrBuf(static_cast<PBYTE>(malloc(kBufLen))) {
        op = Socketop::ACCEPT;
        SetBuffer(addrBuf, addrBuf ? kBufLen : 0);
    }
    ~SocketAcceptContext() {
        if (acceptSock != INVALID_SOCKET) closesocket(acceptSock);
        free(addrBuf);
    }
    SocketAcceptContext(const SocketAcceptContext&) = delete;
    SocketAcceptContext& operator=(const SocketAcceptContext&) = delete;

    // 移交 accept 到的套接字所有权（内部置空，析构不再关闭）。
    SOCKET TakeSocket() {
        SOCKET s    = acceptSock;
        acceptSock  = INVALID_SOCKET;
        return s;
    }
    // 复用上下文重新投递前调用：关闭残留套接字并清空完成状态。
    void ResetForReuse() {
        if (acceptSock != INVALID_SOCKET) {
            closesocket(acceptSock);
            acceptSock = INVALID_SOCKET;
        }
        ResetOverlapped();
        SetBuffer(addrBuf, addrBuf ? kBufLen : 0);
    }

    SOCKET acceptSock = INVALID_SOCKET;
    PBYTE  addrBuf;   // AcceptEx 地址缓冲（本对象拥有）
};

struct SocketConnectContext : SocketIoContext {
    SocketConnectContext() { op = Socketop::CONNECT; }
    SocketConnectContext(const SocketConnectContext&) = delete;
    SocketConnectContext& operator=(const SocketConnectContext&) = delete;

    sockaddr_in to{};              // 目标地址（ConnectEx 的 name 参数）
    int         toLen = sizeof(sockaddr_in);
};

// ============================ 小工具 ============================
// 复制一段数据并生成发送上下文；失败返回 nullptr。
inline std::unique_ptr<SocketSendContext> MakeSendContext(const void* data, size_t size) {
    if (!data || size == 0 || size > static_cast<size_t>((std::numeric_limits<ULONG>::max)()))
        return nullptr;
    auto ctx    = std::make_unique<SocketSendContext>();
    ctx->buffer = static_cast<PBYTE>(malloc(size));
    if (!ctx->buffer) return nullptr;
    memcpy(ctx->buffer, data, size);
    ctx->size  = size;
    ctx->owned = true;
    ctx->SetBuffer(ctx->buffer, size);
    return ctx;
}

// ============================ Socket 基类 ============================
class CustomSocket {
public:
    virtual ~CustomSocket();

    static bool WSAGlobalInit();
    static int  WSAGlobalCleanUp();

    DWORD      GetSocketLastError() const { return LastErr; }
    bool       GetRunningStatus() const   { return IsRunning; }
    SocketType GetSocketType() const      { return SockType; }

    /// 设置事件回调。请在 Start() 之前设置；运行中调用返回 false。
    /// EventObject 为发起事件的对象（Server 上的连接事件为对应 Connection）。
    virtual bool AttachEvent(SocketEvent event);

    virtual bool Start() = 0;
    virtual void Stop()  = 0;

protected:
    CustomSocket() = default;

    void StartListenThread();
    void ListenLoop();
    void DrainIocp(DWORD maxWaitMs = 100);  // 排空取消/失败产生的完成包
    void WakeListenLoop();
    /// 停止监听线程。返回 false 表示当前就在监听线程内（不能在回调里 join 自己），
    /// 调用方应立即返回，由外部线程稍后再次 Stop()。
    bool StopListenThread();
    void CloseSocket();
    bool Notify(SocketEventType type);      // 触发回调，内部捕获异常
    /// 以 eventObject 作为 EventObject 触发回调（Server 转发连接事件用）。
    bool NotifyFrom(CustomSocket* eventObject, SocketEventType type);
    bool EnsureSocket(int type, int proto);// 延迟创建 + SO_REUSEADDR
    bool IsBound() const;
    bool GetCurrentSockInfo(sockaddr* out, int length = sizeof(sockaddr)) const;

    /// 监听循环每次迭代的空闲回调（Server 用于回收已断开的连接）。
    virtual void OnLoopTick() {}
    virtual void Dispatch(SocketIoContext* io, DWORD bytes, BOOL ok);
    virtual void HandleRecv(SocketRecvContext*, DWORD, BOOL) {}
    virtual void HandleSend(SocketSendContext*, DWORD, BOOL) {}
    virtual void HandleAccept(SocketAcceptContext*, DWORD, BOOL) {}
    virtual void HandleConnect(SocketConnectContext*, DWORD, BOOL) {}

    SocketType        SockType         = SocketType::socketNone;
    SOCKET            Socketobject     = INVALID_SOCKET;
    std::thread       ThreadListenLoop;
    std::atomic<bool> IsRunning{ false };
    std::atomic<DWORD> LastErr{ 0 };
    SocketEvent       Callback;
    Iocp              Iocp_;
};

// ============================ 面向连接的公共逻辑 ============================
class CustomConnLike : public CustomSocket {
public:
    ~CustomConnLike() override = default;

    /// 取本次回调中的原始接收上下文（UDP / 未拆包场景）。
    /// TCP 完整消息请使用 CustomConnection::GetCurrentMessage()。
    SocketRecvContext* GetCurrentRecvCtx() const { return CurrentRecvCtx; }

    /// 线程停止并排空完成包后，释放所有上下文。
    /// 共享 IOCP 时由端口拥有者（Server/Client）在 DrainIocp() 之后调用。
    void CleanupContexts();

    /// 是否仍有未完成的接收/发送（共享 IOCP 延迟回收时使用）。
    bool HasPendingIo();

protected:
    CustomConnLike() = default;

    bool PostRecv(SocketRecvContext* ctx);
    bool PostSend(SocketSendContext* ctx);
    void HandleRecv(SocketRecvContext* ctx, DWORD bytes, BOOL ok) override final;
    void HandleSend(SocketSendContext* ctx, DWORD bytes, BOOL ok) override final;
    void RePostOrReport(SocketRecvContext* ctx);
    bool InvokeRecvCallback(SocketRecvContext* ctx);
    bool SubmitSendContext(std::unique_ptr<SocketSendContext> sc);

    virtual bool SubmitRecv(SocketRecvContext* ctx) = 0;
    virtual bool SubmitSend(SocketSendContext* ctx) = 0;
    virtual void OnZeroBytes(SocketRecvContext* ctx) = 0;
    virtual bool OnRecvData(SocketRecvContext* ctx, DWORD bytes) = 0;
    virtual void OnSendCompletion(SocketSendContext* ctx, BOOL ok) { (void)ctx; (void)ok; }

    std::vector<std::unique_ptr<SocketRecvContext>> RecvCtxs;     // 接收上下文
    std::vector<std::unique_ptr<SocketSendContext>> PendingSends; // 在途发送
    std::mutex         SendMtx;                                   // 保护 PendingSends
    SocketRecvContext* CurrentRecvCtx = nullptr;
    size_t             BufSize        = 0;                        // 单次接收上限

private:
    bool PrepareIo(SocketIoContext* io, PBYTE buffer, size_t size);
    std::atomic<int> PendingRecv_{ 0 };                           // 已投递未完成的接收数
};

// ============================ TCP 连接 ============================
// 默认线上协议：一条消息 = 4 字节大端负载长度 + 负载（负载上限 kMaxTcpMessage）。
// 发送/拆包分别由 EncodeMessage()/PopMessage() 完成，可重写以适配自定义协议。
// 消息投递：设置了 SocketEvent 时通过 RECV_DATA + GetCurrentMessage()；
//           未设置时调用虚函数 OnMessage()。
class CustomConnection : public CustomConnLike {
public:
    // 接管 sock 的所有权；role 决定由谁创建（服务端 accept / 客户端 connect）。
    CustomConnection(SOCKET sock, SocketConnectionRole role);
    ~CustomConnection() override;
    CustomConnection(const CustomConnection&) = delete;
    CustomConnection& operator=(const CustomConnection&) = delete;

    /// 自建 IOCP + 监听线程（独立连接使用）。
    bool Start() override;
    /// 复用外部 IOCP（Server/Client 使用），不创建监听线程。
    /// 前提：套接字已关联到该端口（Server::HandleAccept / Client 已关联）。
    /// 外部端口需在连接销毁前排空完成包，然后调用 CleanupContexts()。
    bool Start(HANDLE sharedIocp);
    void Stop() override;

    /// 入队并异步发送一条业务消息（默认协议：4 字节大端长度前缀 + 负载）。
    /// 返回 true 仅表示已入队；实际发送结果通过 SEND_DONE / SEND_ERROR 通知。
    bool Send(const BYTE* data, size_t size);
    /// 立即关闭发送方向（shutdown(SD_SEND)），不等待发送队列。
    void Close();

    /// 取当前完整消息；仅在 RECV_DATA 回调内有效，其他时机返回 nullptr。
    const std::vector<char>* GetCurrentMessage() const { return CurrentMessage_; }

    SocketConnectionRole GetRole() const { return role_; }
    bool                 IsSharedIocp() const { return sharedIocp_; }

protected:
    bool SubmitRecv(SocketRecvContext* ctx) override;
    bool SubmitSend(SocketSendContext* ctx) override;
    void OnZeroBytes(SocketRecvContext* ctx) override;
    bool OnRecvData(SocketRecvContext* ctx, DWORD bytes) override;
    void OnSendCompletion(SocketSendContext* ctx, BOOL ok) override;

    // ---- 协议钩子（默认 4 字节大端长度前缀；可重写以适配自定义协议） ----
    /// 组帧：把一条业务消息封装为发送上下文；失败返回 nullptr 并设置 LastErr。
    virtual std::unique_ptr<SocketSendContext> EncodeMessage(const BYTE* data, size_t size);
    /// 拆包：从 RecvStream_ 取出一条完整消息写入 out。
    /// 返回 true 表示取到（允许空消息）；false 表示数据不足。
    /// 协议错误请调用 FailFraming() 并返回 false。
    virtual bool PopMessage(std::vector<char>& out);
    /// 业务消息处理。仅在未设置 SocketEvent 时调用；设置了事件回调时
    /// 消息通过 RECV_DATA + GetCurrentMessage() 投递。
    virtual bool OnMessage(std::vector<char>&& message);
    /// 对端关闭 / 异常断开时回调（监听线程内执行）。
    virtual void OnDisconnected();

    void AppendRecvStream(const BYTE* data, size_t len);
    void TrySendNext();
    /// 标记拆包协议错误，OnRecvData 会停止连接并上报 ERROR_OCCUR。
    void FailFraming(DWORD err);

    std::vector<char> RecvStream_;  // 拆包缓冲（供 PopMessage 读写）

private:
    SocketConnectionRole role_;
    bool                 sharedIocp_ = false;
    std::deque<std::unique_ptr<SocketSendContext>> SendQueue_;     // 待发消息（保持顺序）
    std::mutex           SendQueueMtx_;
    std::atomic<bool>    sending_{ false };                        // 是否有在途发送
    std::atomic<bool>    closing_{ false };                        // Close() 后拒绝新发送
    bool                 FramingError_ = false;                    // 拆包协议错误
    const std::vector<char>* CurrentMessage_ = nullptr;            // RECV_DATA 回调中的消息
};

// ============================ UDP ============================
class CustomDatagram : public CustomConnLike {
public:
    CustomDatagram();
    ~CustomDatagram() override;
    CustomDatagram(const CustomDatagram&) = delete;
    CustomDatagram& operator=(const CustomDatagram&) = delete;

    bool Start() override;
    void Stop() override;

    /// 绑定本地 IP/端口（host order）。失败后可修正参数重新 Start。
    bool Bind(UINT32 localIp = INADDR_ANY, UINT16 port = 0);
    bool Bind(const std::string& ipport);
    bool Bind(const std::string& ipaddr, UINT16 port);

    UINT32 GetLocalIP() const   { return SelfIPAddress; }
    UINT16 GetLocalPort() const { return SelfPort; }

    /// 设置目标地址/端口（host order）。
    void SetDest(UINT32 ipaddr, UINT16 port);
    bool SetDest(const std::string& ipport);
    bool SetDest(const std::string& ipaddr, UINT16 port);
    bool SetDestDomain(const std::string& domain);

    /// 组播出口网卡（localIp 为主机序的本机地址）。多网卡机器不指定时由系统按默认路由
    /// 选路，报文很可能从错误的网卡发出、对端收不到。设置后会回读校验。
    bool SetMulticastInterface(UINT32 localIp);
    /// 组播 TTL（1..255）。默认 1 = 只在本网段；跨网段需要更大值。
    bool SetMulticastTTL(BYTE ttl);

    // 同步发送：返回时数据已交给内核，不保证对端收到。
    bool SendUDPPackage(const BYTE* pData, size_t Datasize);
    bool SendUDPPackage(UINT32 ipaddr, UINT16 port, const BYTE* pData, size_t Datasize);
    bool SendUDPPackage(const std::string& ipport, const BYTE* pData, size_t Datasize);
    bool SendUDPPackage(const std::string& ipaddr, UINT16 port, const BYTE* pData, size_t Datasize);

    // 异步发送：完成时通过 SEND_DONE / SEND_ERROR 通知。
    bool SendUDPPackageAsync(const BYTE* pData, size_t Datasize);
    bool SendUDPPackageAsync(UINT32 ipaddr, UINT16 port, const BYTE* pData, size_t Datasize);
    bool SendUDPPackageAsync(const std::string& ipport, const BYTE* pData, size_t Datasize);
    bool SendUDPPackageAsync(const std::string& ipaddr, UINT16 port, const BYTE* pData, size_t Datasize);

protected:
    bool SubmitRecv(SocketRecvContext* ctx) override;
    bool SubmitSend(SocketSendContext* ctx) override;
    void OnZeroBytes(SocketRecvContext* ctx) override;
    bool OnRecvData(SocketRecvContext* ctx, DWORD bytes) override;

private:
    bool ValidateDatagram(const BYTE* pData, size_t size);

    UINT32 DestIPAddress = 0;           // host order
    WORD   DestPort      = 0;           // host order
    UINT32 SelfIPAddress = INADDR_ANY;  // host order
    WORD   SelfPort      = 0;           // host order
};

// ============================ TCP 服务端 ============================
// accept 到的连接与 Server 共用同一 IOCP；连接事件通过 Server 的 SocketEvent
// 回调转发，EventObject 为该 CustomConnection。断开的连接由监听线程自动回收。
class CustomServer : public CustomSocket {
public:
    using ConnectionFilter = std::function<bool(const sockaddr_in& clientAddr)>;

    CustomServer();
    ~CustomServer() override;
    CustomServer(const CustomServer&) = delete;
    CustomServer& operator=(const CustomServer&) = delete;

    bool Start() override;
    void Stop() override;

    bool Bind(UINT32 localIp = INADDR_ANY, UINT16 port = 0);
    bool Bind(const std::string& ipport);
    bool Bind(const std::string& ipaddr, UINT16 port);

    /// 设置连接过滤；请在 Start() 之前设置。
    void SetConnectionFilter(ConnectionFilter filter);

    /// 当前活动连接数（不含等待完成包排空的连接）。
    size_t GetConnectionCount() const;
    UINT16 GetLocalPort() const { return SelfPort; }
    UINT32 GetLocalIP() const   { return SelfIPAddress; }

protected:
    void HandleAccept(SocketAcceptContext* ctx, DWORD bytes, BOOL ok) override;
    void OnLoopTick() override;  // 回收已断开/已停止的连接

    /// 为已 accept 的套接字创建连接对象。
    /// 默认创建 CustomConnection 并把其事件转发到 Server 的 SocketEvent 回调；
    /// 若希望使用 CustomConnection::OnMessage，可重写本函数并返回未挂事件的连接。
    /// 返回 nullptr 表示不接受（套接字由基类关闭）；返回对象则所有权移交基类，
    /// 基类会调用 Start(共享 IOCP) 并登记到连接表。
    virtual std::unique_ptr<CustomConnection> OnAccept(SOCKET clientSock, const sockaddr_in& remoteAddr);

private:
    bool LoadAcceptExFunctions();
    bool PostAccept(SocketAcceptContext* ctx);
    void RegisterConnection(std::unique_ptr<CustomConnection> connection);
    bool HandleConnectionEvent(CustomConnection* connection, SocketEventType type);
    void ReapConnections();

    UINT32 SelfIPAddress = INADDR_ANY; // host order
    WORD   SelfPort      = 0;          // host order

    std::vector<std::unique_ptr<CustomConnection>>    Connections_;  // 活动连接
    std::vector<std::unique_ptr<CustomConnection>>    Draining_;     // 已停止、等待完成包排空
    mutable std::mutex                                ConnectionsMtx_;
    std::vector<std::unique_ptr<SocketAcceptContext>> AcceptCtxs_;
    ConnectionFilter                                  ConnectionFilter_;
    LPFN_ACCEPTEX                                     lpfnAcceptEx_             = nullptr;
    LPFN_GETACCEPTEXSOCKADDRS                         lpfnGetAcceptExSockaddrs_ = nullptr;
};

// ============================ TCP 客户端 ============================
// 连接成功后默认创建 CustomConnection 与 Client 共用同一 IOCP；
// 连接事件通过 Client 的 SocketEvent 回调转发，EventObject 为该 CustomConnection。
// 断连后连接对象会被回收，但 Client 监听循环仍在运行；重连前需先 Stop() 再 Start()。
class CustomClient : public CustomSocket {
public:
    CustomClient();
    ~CustomClient() override;
    CustomClient(const CustomClient&) = delete;
    CustomClient& operator=(const CustomClient&) = delete;

    bool SetServer(const std::string& ipaddr, UINT16 port);
    bool SetServer(UINT32 ip, UINT16 port);

    /// 设置本地绑定地址（host order）；不调用则绑定 INADDR_ANY:0。
    void SetLocal(UINT32 ip = INADDR_ANY, UINT16 port = 0);

    bool Start() override;
    void Stop() override;

    bool Send(const BYTE* data, size_t size);
    /// 当前连接；断连并被回收后返回 nullptr。返回的指针在 DISCONNECTED/Stop 后失效，
    /// 不要跨事件长期保存。
    CustomConnection* GetConnection() const;

protected:
    void HandleConnect(SocketConnectContext* ctx, DWORD bytes, BOOL ok) override;
    void OnLoopTick() override;

    /// 连接成功后调用，返回新建的连接对象。
    /// 默认创建 CustomConnection 并把其事件转发到 Client 的 SocketEvent 回调；
    /// 若希望使用 CustomConnection::OnMessage，可重写本函数并返回未挂事件的连接。
    /// 返回 nullptr 表示暂不移交（套接字仍由 CustomClient 持有）。
    virtual std::unique_ptr<CustomConnection> OnConnected();

private:
    bool LoadConnectEx();
    bool PostConnect();
    bool HandleConnectionEvent(CustomConnection* connection, SocketEventType type);

    UINT32 ServerIP_   = 0;
    WORD   ServerPort_ = 0;
    UINT32 LocalIP_    = INADDR_ANY;
    WORD   LocalPort_  = 0;

    std::unique_ptr<SocketConnectContext> ConnectCtx_;
    std::shared_ptr<CustomConnection>     Connection_;
    mutable std::mutex                    ConnectionMtx_;  // 保护 Connection_
    LPFN_CONNECTEX                        lpfnConnectEx_ = nullptr;
};

}  // namespace nbase

#include "base/network/socket.h"
#include "base/network/network_util.h"

namespace nbase {

CustomServer::CustomServer() {
	SockType = SocketType::socketServer;
}

CustomServer::~CustomServer() {
	Stop();
}

bool CustomServer::Bind(UINT32 localIp, UINT16 port) {
	if (IsRunning) {
		LastErr = WSAEISCONN;
		return false;
	}
	if (!EnsureSocket(SOCK_STREAM, IPPROTO_TCP)) return false;
	if (IsBound()) {
		LastErr = WSAEINVAL;
		return false;
	}

	sockaddr_in addr = MakeSockAddr(localIp, port);
	if (::bind(Socketobject, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		CloseSocket();
		return false;
	}

	SelfIPAddress = localIp;
	SelfPort      = port;
	if (port != 0) return true;

	if (!GetCurrentSockInfo(reinterpret_cast<sockaddr*>(&addr), sizeof(addr))) {
		LastErr = WSAGetLastError();
		CloseSocket();
		return false;
	}
	SelfIPAddress = ntohl(addr.sin_addr.s_addr);
	SelfPort      = ntohs(addr.sin_port);
	return true;
}

bool CustomServer::Bind(const std::string& ipport) {
	UINT32 ip   = 0;
	UINT16 port = 0;
	if (!AnalyzeNetAddress(ipport, ip, port)) return false;
	return Bind(ip, port);
}

bool CustomServer::Bind(const std::string& ipaddr, UINT16 port) {
	const UINT32 ip = InetStringToNumber(ipaddr);
	if (ip == INADDR_NONE) return false;
	return Bind(ip, port);
}

bool CustomServer::LoadAcceptExFunctions() {
	GUID  acceptExGuid = WSAID_ACCEPTEX;
	GUID  getAddrsGuid = WSAID_GETACCEPTEXSOCKADDRS;
	DWORD bytes        = 0;

	if (WSAIoctl(Socketobject, SIO_GET_EXTENSION_FUNCTION_POINTER, &acceptExGuid, sizeof(acceptExGuid),
		&lpfnAcceptEx_, sizeof(lpfnAcceptEx_), &bytes, nullptr, nullptr) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		return false;
	}
	if (WSAIoctl(Socketobject, SIO_GET_EXTENSION_FUNCTION_POINTER, &getAddrsGuid, sizeof(getAddrsGuid),
		&lpfnGetAcceptExSockaddrs_, sizeof(lpfnGetAcceptExSockaddrs_), &bytes, nullptr, nullptr) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		return false;
	}
	return true;
}

bool CustomServer::PostAccept(SocketAcceptContext* ctx) {
	if (!ctx || !ctx->addrBuf || !lpfnAcceptEx_ || Socketobject == INVALID_SOCKET) {
		LastErr = WSAEINVAL;
		return false;
	}

	if (ctx->acceptSock == INVALID_SOCKET) {
		ctx->acceptSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (ctx->acceptSock == INVALID_SOCKET) {
			LastErr = WSAGetLastError();
			return false;
		}
	}

	ctx->sock    = Socketobject;
	DWORD bytes  = 0;
	if (lpfnAcceptEx_(Socketobject, ctx->acceptSock, ctx->addrBuf, 0,
		static_cast<DWORD>(SocketAcceptContext::kAddrLen),
		static_cast<DWORD>(SocketAcceptContext::kAddrLen), &bytes, &ctx->ov))
		return true;

	const int err = WSAGetLastError();
	if (err == WSA_IO_PENDING) return true;

	LastErr = err;
	closesocket(ctx->acceptSock);
	ctx->acceptSock = INVALID_SOCKET;
	return false;
}

bool CustomServer::Start() {
	if (IsRunning) return true;
	if (!EnsureSocket(SOCK_STREAM, IPPROTO_TCP)) return false;
	if (!IsBound() && !Bind(SelfIPAddress, SelfPort)) return false;

	if (::listen(Socketobject, SOMAXCONN) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		return false;
	}

	auto fail = [this](DWORD err) {
		LastErr = err;
		Stop();
		return false;
	};

	Iocp_.Destroy();
	if (!Iocp_.Create()) return fail(Iocp_.GetError());
	if (!Iocp_.Associate(reinterpret_cast<HANDLE>(Socketobject), reinterpret_cast<ULONG_PTR>(this)))
		return fail(Iocp_.GetError());
	if (!LoadAcceptExFunctions()) return fail(LastErr);

	// 先投递 AcceptEx，再启动线程；IOCP 会缓存启动前完成的包。
	AcceptCtxs_.reserve(kAcceptPoolSize);  // 先分配，避免投递后 push_back 失败
	IsRunning = true;
	for (size_t i = 0; i < kAcceptPoolSize; ++i) {
		auto ctx = std::make_unique<SocketAcceptContext>();
		if (!ctx->addrBuf) return fail(WSAENOBUFS);
		ctx->self = this;
		if (!PostAccept(ctx.get())) return fail(LastErr);
		AcceptCtxs_.push_back(std::move(ctx));
	}
	StartListenThread();
	return true;
}

void CustomServer::Stop() {
	if (!StopListenThread()) return;  // 在回调线程内调用：交由外部线程收尾
	CloseSocket();                    // 关闭监听套接字，取消所有 AcceptEx

	// 先取出活动连接与待回收连接，逐个停止（共享 IOCP 只取消 I/O，不排空端口）。
	std::vector<std::unique_ptr<CustomConnection>> connections;
	{
		std::lock_guard<std::mutex> lk(ConnectionsMtx_);
		connections.swap(Connections_);
	}
	for (auto& conn : Draining_) connections.push_back(std::move(conn));
	Draining_.clear();

	for (auto& conn : connections) {
		if (conn) conn->Stop();
	}

	// 端口由本对象拥有：排空完成包后，连接的上下文/接受上下文才能安全释放。
	if (Iocp_) DrainIocp();
	for (auto& conn : connections) {
		if (conn) conn->CleanupContexts();
	}
	connections.clear();
	AcceptCtxs_.clear();
	Iocp_.Destroy();
}

void CustomServer::HandleAccept(SocketAcceptContext* ctx, DWORD bytes, BOOL ok) {
	(void)bytes;
	if (!ctx || !IsRunning) return;

	if (!ok) {
		LastErr = ctx->errCode;
		ctx->ResetForReuse();
		Notify(SocketEventType::ERROR_OCCUR);
		IsRunning = false;  // 由外部线程 Stop() 收尾
		return;
	}

	SOCKET client = ctx->TakeSocket();
	// 异常安全兜底：未成功移交给连接时确保关闭套接字。
	struct ClientGuard {
		SOCKET s;
		~ClientGuard() { if (s != INVALID_SOCKET) closesocket(s); }
	} guard{ client };

	if (client != INVALID_SOCKET && lpfnGetAcceptExSockaddrs_) {
		sockaddr* localAddr  = nullptr;
		sockaddr* remoteAddr = nullptr;
		int       localLen   = 0;
		int       remoteLen  = 0;
		lpfnGetAcceptExSockaddrs_(ctx->addrBuf, 0,
			static_cast<DWORD>(SocketAcceptContext::kAddrLen),
			static_cast<DWORD>(SocketAcceptContext::kAddrLen),
			&localAddr, &localLen, &remoteAddr, &remoteLen);
		(void)localAddr; (void)localLen;

		if (remoteAddr && remoteLen >= static_cast<int>(sizeof(sockaddr_in))) {
			const sockaddr_in& remote = *reinterpret_cast<const sockaddr_in*>(remoteAddr);
			const bool allowed = !ConnectionFilter_ || ConnectionFilter_(remote);
			if (allowed) {
				// accept 到的套接字尚未关联端口，需在交给连接前完成关联。
				if (Iocp_.Associate(reinterpret_cast<HANDLE>(client), reinterpret_cast<ULONG_PTR>(this))) {
					auto conn = OnAccept(client, remote);
					if (conn) {
						client  = INVALID_SOCKET;  // 所有权已转移到 conn
						guard.s = INVALID_SOCKET;
						CustomConnection* accepted = conn.get();
						if (conn->Start(static_cast<HANDLE>(Iocp_))) {
							RegisterConnection(std::move(conn));
							if (!NotifyFrom(accepted, SocketEventType::CONNECTED))
								IsRunning = false;
						}
						// Start 失败：conn 析构时关闭套接字
					}
				}
				else {
					LastErr = Iocp_.GetError();
				}
			}
		}
	}
	if (guard.s != INVALID_SOCKET) {
		closesocket(guard.s);
		guard.s = INVALID_SOCKET;
	}

	ctx->ResetForReuse();
	if (!IsRunning) return;
	if (!PostAccept(ctx)) {
		Notify(SocketEventType::ERROR_OCCUR);
		IsRunning = false;
	}
}

std::unique_ptr<CustomConnection> CustomServer::OnAccept(SOCKET clientSock, const sockaddr_in& remoteAddr) {
	(void)remoteAddr;
	auto conn = std::make_unique<CustomConnection>(clientSock, SocketConnectionRole::SERVER);
	CustomConnection* raw = conn.get();
	// 把连接事件转发到 Server 的 SocketEvent，EventObject 为该连接。
	conn->AttachEvent([this, raw](CustomSocket*, SocketEventType type) {
		return HandleConnectionEvent(raw, type);
	});
	return conn;
}

bool CustomServer::HandleConnectionEvent(CustomConnection* connection, SocketEventType type) {
	return NotifyFrom(connection, type);
}

void CustomServer::OnLoopTick() {
	// 无连接时跳过加锁与遍历（本函数只在监听线程内执行）。
	if (Connections_.empty() && Draining_.empty()) return;
	ReapConnections();
}

void CustomServer::ReapConnections() {
	// 1. 统计已停止的活动连接，先预留空间，避免移动所有权后分配失败。
	size_t stoppedCount = 0;
	{
		std::lock_guard<std::mutex> lk(ConnectionsMtx_);
		for (const auto& conn : Connections_) {
			if (!conn->GetRunningStatus()) ++stoppedCount;
		}
	}
	if (stoppedCount != 0) {
		Draining_.reserve(Draining_.size() + stoppedCount);
		std::vector<std::unique_ptr<CustomConnection>> stopped;
		stopped.reserve(stoppedCount);
		{
			std::lock_guard<std::mutex> lk(ConnectionsMtx_);
			for (auto it = Connections_.begin(); it != Connections_.end();) {
				if (!(*it)->GetRunningStatus()) {
					stopped.push_back(std::move(*it));
					it = Connections_.erase(it);
				}
				else {
					++it;
				}
			}
		}
		for (auto& conn : stopped) {
			conn->Stop();  // 共享 IOCP：取消/关闭，不排空端口
			Draining_.push_back(std::move(conn));
		}
	}

	// 2. 完成包全部处理完后，才能释放上下文并销毁连接。
	for (auto it = Draining_.begin(); it != Draining_.end();) {
		if ((*it)->HasPendingIo()) {
			++it;
			continue;
		}
		(*it)->CleanupContexts();
		it = Draining_.erase(it);
	}
}

void CustomServer::SetConnectionFilter(ConnectionFilter filter) {
	if (IsRunning) {
		LastErr = WSAEISCONN;  // 过滤回调在监听线程内读取，须在 Start() 前设置
		return;
	}
	ConnectionFilter_ = std::move(filter);
}

void CustomServer::RegisterConnection(std::unique_ptr<CustomConnection> connection) {
	if (!connection) return;
	std::lock_guard<std::mutex> lk(ConnectionsMtx_);
	Connections_.push_back(std::move(connection));
}

size_t CustomServer::GetConnectionCount() const {
	std::lock_guard<std::mutex> lk(ConnectionsMtx_);
	return Connections_.size();
}

}  // namespace nbase

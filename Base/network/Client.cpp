#include "base/network/socket.h"
#include "base/network/network_util.h"

namespace nbase {

CustomClient::CustomClient() {
	SockType = SocketType::socketClient;
}

CustomClient::~CustomClient() {
	Stop();
}

bool CustomClient::SetServer(const std::string& ipaddr, UINT16 port) {
	const UINT32 ip = InetStringToNumber(ipaddr);
	if (ip == INADDR_NONE) return false;
	return SetServer(ip, port);
}

bool CustomClient::SetServer(UINT32 ip, UINT16 port) {
	if (IsRunning) {
		LastErr = WSAEISCONN;
		return false;
	}
	ServerIP_   = ip;
	ServerPort_ = port;
	return true;
}

void CustomClient::SetLocal(UINT32 ip, UINT16 port) {
	if (IsRunning) return;
	LocalIP_   = ip;
	LocalPort_ = port;
}

bool CustomClient::LoadConnectEx() {
	GUID  connectExGuid = WSAID_CONNECTEX;
	DWORD bytes         = 0;
	if (WSAIoctl(Socketobject, SIO_GET_EXTENSION_FUNCTION_POINTER, &connectExGuid, sizeof(connectExGuid),
		&lpfnConnectEx_, sizeof(lpfnConnectEx_), &bytes, nullptr, nullptr) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		return false;
	}
	return true;
}

bool CustomClient::PostConnect() {
	if (!lpfnConnectEx_ || !ConnectCtx_) {
		LastErr = WSAEINVAL;
		return false;
	}
	auto* ctx = ConnectCtx_.get();
	ctx->sock  = Socketobject;
	ctx->self  = this;
	ctx->to    = MakeSockAddr(ServerIP_, ServerPort_);
	ctx->toLen = static_cast<int>(sizeof(ctx->to));

	DWORD bytes = 0;
	if (lpfnConnectEx_(Socketobject, reinterpret_cast<sockaddr*>(&ctx->to), ctx->toLen,
		nullptr, 0, &bytes, &ctx->ov))
		return true;

	const int err = WSAGetLastError();
	if (err == WSA_IO_PENDING) return true;
	LastErr = err;
	return false;
}

bool CustomClient::Start() {
	if (IsRunning) {
		std::lock_guard<std::mutex> lk(ConnectionMtx_);
		if (Connection_ && Connection_->GetRunningStatus()) return true;
		LastErr = WSAEALREADY;  // 已连接断开或仍在连接中；需 Stop() 后重连
		return false;
	}
	if (ThreadListenLoop.joinable()) {  // 上次连接失败后还未 Stop()，需先收尾
		LastErr = WSAEALREADY;
		return false;
	}
	{
		std::lock_guard<std::mutex> lk(ConnectionMtx_);
		if (Connection_) {  // 理论上前一次 Stop() 已清理
			LastErr = WSAEALREADY;
			return false;
		}
	}
	if (ServerPort_ == 0) {
		LastErr = WSAEDESTADDRREQ;
		return false;
	}
	if (!EnsureSocket(SOCK_STREAM, IPPROTO_TCP)) return false;

	// ConnectEx 要求套接字先 bind；未指定本地地址时绑定 INADDR_ANY:0。
	if (!IsBound()) {
		const sockaddr_in local = MakeSockAddr(LocalIP_, LocalPort_);
		if (::bind(Socketobject, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR) {
			LastErr = WSAGetLastError();
			CloseSocket();
			return false;
		}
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
	if (!LoadConnectEx()) return fail(LastErr);

	ConnectCtx_ = std::make_unique<SocketConnectContext>();
	if (!PostConnect()) return fail(LastErr);

	IsRunning = true;
	StartListenThread();
	return true;
}

void CustomClient::HandleConnect(SocketConnectContext* ctx, DWORD bytes, BOOL ok) {
	(void)bytes;
	if (!ctx || !IsRunning) return;

	if (!ok) {
		LastErr = ctx->errCode;
		CloseSocket();  // 连接失败，关闭套接字；由外部 Stop() 收尾
		Notify(SocketEventType::ERROR_OCCUR);
		IsRunning = false;
		return;
	}

	// 让 getsockname/getsockpeername 对 ConnectEx 建立的连接生效。
	setsockopt(Socketobject, SOL_SOCKET, SO_UPDATE_CONNECT_CONTEXT, nullptr, 0);

	auto conn = OnConnected();
	if (conn) {
		Socketobject = INVALID_SOCKET;  // 所有权已转给 conn（无论 Start 成功与否）
		if (!conn->Start(static_cast<HANDLE>(Iocp_))) {
			LastErr = conn->GetSocketLastError();
			conn.reset();               // 失败：析构关闭套接字
			Notify(SocketEventType::ERROR_OCCUR);
			IsRunning = false;
			return;
		}
		std::lock_guard<std::mutex> lk(ConnectionMtx_);
		Connection_ = std::shared_ptr<CustomConnection>(std::move(conn));
	}
	if (!Notify(SocketEventType::CONNECTED)) IsRunning = false;
}

std::unique_ptr<CustomConnection> CustomClient::OnConnected() {
	auto conn = std::make_unique<CustomConnection>(Socketobject, SocketConnectionRole::CLIENT);
	CustomConnection* raw = conn.get();
	// 把连接事件转发到 Client 的 SocketEvent，EventObject 为该连接。
	conn->AttachEvent([this, raw](CustomSocket*, SocketEventType type) {
		return HandleConnectionEvent(raw, type);
	});
	return conn;
}

bool CustomClient::HandleConnectionEvent(CustomConnection* connection, SocketEventType type) {
	return NotifyFrom(connection, type);
}

void CustomClient::OnLoopTick() {
	std::shared_ptr<CustomConnection> conn;
	{
		std::lock_guard<std::mutex> lk(ConnectionMtx_);
		if (!Connection_ || Connection_->GetRunningStatus()) return;
		conn = Connection_;
	}

	// 不持锁调用 Stop/HasPendingIo，避免与 Send/回调互相等待。
	conn->Stop();  // 共享 IOCP：取消/关闭，不排空端口
	if (conn->HasPendingIo()) return;

	conn->CleanupContexts();  // 完成包已处理完，可释放上下文
	std::lock_guard<std::mutex> lk(ConnectionMtx_);
	if (Connection_ == conn) Connection_.reset();
}

CustomConnection* CustomClient::GetConnection() const {
	std::lock_guard<std::mutex> lk(ConnectionMtx_);
	return Connection_.get();
}

void CustomClient::Stop() {
	if (!StopListenThread()) return;  // 在回调线程内调用：交由外部线程收尾

	std::shared_ptr<CustomConnection> connection;
	{
		std::lock_guard<std::mutex> lk(ConnectionMtx_);
		connection = std::move(Connection_);
	}
	if (connection) connection->Stop();
	CloseSocket();
	if (Iocp_) DrainIocp();
	if (connection) connection->CleanupContexts();  // 排空后释放共享端口上的上下文
	connection.reset();

	ConnectCtx_.reset();
	Iocp_.Destroy();
}

bool CustomClient::Send(const BYTE* data, size_t size) {
	std::shared_ptr<CustomConnection> connection;
	{
		std::lock_guard<std::mutex> lk(ConnectionMtx_);
		connection = Connection_;
	}
	if (!connection || !connection->GetRunningStatus()) {
		LastErr = WSAENOTCONN;
		return false;
	}
	return connection->Send(data, size);
}

}  // namespace nbase

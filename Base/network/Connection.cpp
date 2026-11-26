#include "base/network/socket.h"

#include <cstring>

namespace nbase {

namespace {
constexpr size_t kFrameHeaderSize = sizeof(UINT32);  // 默认协议：4 字节大端长度前缀
}  // namespace

CustomConnection::CustomConnection(SOCKET sock, SocketConnectionRole role)
	: role_(role) {
	Socketobject = sock;
	SockType     = (role == SocketConnectionRole::SERVER) ? SocketType::socketServer : SocketType::socketClient;
	BufSize      = kRecvBufSize;
}

CustomConnection::~CustomConnection() {
	Stop();
}

bool CustomConnection::Start() {
	return Start(static_cast<HANDLE>(nullptr));
}

bool CustomConnection::Start(HANDLE sharedIocp) {
	if (IsRunning) return true;
	if (Socketobject == INVALID_SOCKET) {
		LastErr = WSAENOTCONN;
		return false;
	}

	auto fail = [this](DWORD err) {
		LastErr = err;
		Stop();
		return false;
	};

	closing_        = false;
	FramingError_   = false;
	CurrentMessage_ = nullptr;
	sharedIocp_     = (sharedIocp != nullptr);
	Iocp_.Destroy();
	if (sharedIocp_) {
		// 套接字已由启动方（Server::HandleAccept / Client 的 ConnectEx）关联到该端口；
		// 对已关联的套接字再次调用 CreateIoCompletionPort 会返回 ERROR_INVALID_PARAMETER。
		if (!Iocp_.Attach(sharedIocp)) return fail(Iocp_.GetError());
	}
	else {
		if (!Iocp_.Create()) return fail(Iocp_.GetError());
		if (!Iocp_.Associate(reinterpret_cast<HANDLE>(Socketobject), reinterpret_cast<ULONG_PTR>(this)))
			return fail(Iocp_.GetError());
	}

	// 先投递接收，再启动监听线程；共享 IOCP 时由端口拥有者的线程负责分发。
	RecvCtxs.reserve(1);  // 先分配，避免投递后 push_back 失败
	IsRunning = true;
	auto ctx = std::make_unique<SocketRecvContext>();
	if (!ctx->buffer) return fail(WSAENOBUFS);
	ctx->sock = Socketobject;
	ctx->self = this;
	if (!PostRecv(ctx.get())) return fail(LastErr);
	RecvCtxs.push_back(std::move(ctx));

	if (!sharedIocp_) StartListenThread();
	return true;
}

void CustomConnection::Stop() {
	if (!StopListenThread()) return;  // 在回调线程内调用：交由外部线程收尾
	CloseSocket();

	closing_        = true;
	FramingError_   = false;
	CurrentMessage_ = nullptr;
	{
		std::lock_guard<std::mutex> lk(SendQueueMtx_);
		SendQueue_.clear();
	}
	sending_ = false;
	RecvStream_.clear();

	if (sharedIocp_) {
		// 共享 IOCP：完成包可能仍会投递给本对象，上下文必须等拥有者排空后再清理。
		// 唤醒共享端口的监听线程，便于 Server 及时回收。
		if (Iocp_) PostQueuedCompletionStatus(static_cast<HANDLE>(Iocp_), 0, 0, nullptr);
		Iocp_.Destroy();  // 仅解除引用，不关闭共享端口
		return;
	}
	if (Iocp_) DrainIocp();
	CleanupContexts();
	Iocp_.Destroy();
}

bool CustomConnection::Send(const BYTE* data, size_t size) {
	if (!data || size == 0)    { LastErr = WSAEINVAL;   return false; }
	if (size > kMaxTcpMessage) { LastErr = WSAEMSGSIZE; return false; }
	if (!IsRunning || closing_) { LastErr = WSAENOTCONN; return false; }

	auto sc = EncodeMessage(data, size);
	if (!sc) return false;  // 默认/重写的组帧函数负责设置 LastErr

	{
		std::lock_guard<std::mutex> lk(SendQueueMtx_);
		if (!IsRunning || closing_) {  // 与 Stop()/Close() 的队列清理互斥
			LastErr = WSAENOTCONN;
			return false;
		}
		if (SendQueue_.size() >= kMaxSendQueueSize) {
			LastErr = WSAEWOULDBLOCK;
			return false;
		}
		SendQueue_.push_back(std::move(sc));
	}
	TrySendNext();
	return true;
}

void CustomConnection::Close() {
	if (Socketobject == INVALID_SOCKET) return;
	std::lock_guard<std::mutex> lk(SendQueueMtx_);
	closing_ = true;  // 拒绝新的 Send，已入队的数据仍会尝试发送
	shutdown(Socketobject, SD_SEND);
}

void CustomConnection::TrySendNext() {
	std::unique_ptr<SocketSendContext> sc;
	{
		std::lock_guard<std::mutex> lk(SendQueueMtx_);
		if (sending_ || SendQueue_.empty() || !IsRunning) return;
		sc = std::move(SendQueue_.front());
		SendQueue_.pop_front();
		sending_ = true;  // 串行发送，保证顺序
	}
	if (SubmitSendContext(std::move(sc))) return;

	sending_ = false;
	// 投递失败（通常是连接已关闭）：本次数据丢弃，按异步发送失败上报。
	if (!Notify(SocketEventType::SEND_ERROR)) IsRunning = false;
}

bool CustomConnection::SubmitRecv(SocketRecvContext* ctx) {
	DWORD flags = 0, bytes = 0;
	if (WSARecv(ctx->sock, &ctx->wsaBuf, 1, &bytes, &flags, &ctx->ov, nullptr) != SOCKET_ERROR)
		return true;
	const int err = WSAGetLastError();
	if (err == WSA_IO_PENDING) return true;
	LastErr = err;
	return false;
}

bool CustomConnection::SubmitSend(SocketSendContext* ctx) {
	DWORD bytes = 0;
	if (WSASend(ctx->sock, &ctx->wsaBuf, 1, &bytes, 0, &ctx->ov, nullptr) != SOCKET_ERROR)
		return true;
	const int err = WSAGetLastError();
	if (err == WSA_IO_PENDING) return true;
	LastErr = err;
	return false;
}

void CustomConnection::OnZeroBytes(SocketRecvContext* ctx) {
	(void)ctx;
	if (!IsRunning) return;
	IsRunning = false;
	closing_  = true;
	OnDisconnected();
	Notify(SocketEventType::DISCONNECTED);
}

bool CustomConnection::OnRecvData(SocketRecvContext* ctx, DWORD bytes) {
	if (!ctx || !ctx->buffer) return false;
	ctx->wsaBuf.len = bytes;  // 供回调读取本次接收长度
	AppendRecvStream(ctx->buffer, bytes);

	std::vector<char> message;
	while (PopMessage(message)) {
		bool keepRunning = true;
		if (Callback) {
			// 事件模式：回调内通过 GetCurrentMessage() 读取本条完整消息。
			CurrentMessage_ = &message;
			keepRunning     = Notify(SocketEventType::RECV_DATA);
			CurrentMessage_ = nullptr;
		}
		else {
			// 虚函数模式：未设置 SocketEvent 时交给子类。
			keepRunning = OnMessage(std::move(message));
		}
		if (!keepRunning || !IsRunning) return false;  // 回调内部可能已请求停止
		message.clear();
	}

	if (FramingError_) {
		Notify(SocketEventType::ERROR_OCCUR);
		return false;
	}
	if (RecvStream_.size() > kMaxRecvStreamSize) {
		LastErr = WSAEMSGSIZE;  // 子类拆包未消费数据导致缓冲超限
		return false;
	}
	return true;
}

void CustomConnection::OnSendCompletion(SocketSendContext* ctx, BOOL ok) {
	(void)ctx;
	sending_ = false;
	if (ok) TrySendNext();  // 失败时保留队列，等待上层决定重连或关闭
}

void CustomConnection::AppendRecvStream(const BYTE* data, size_t len) {
	if (!data || len == 0) return;
	const char* bytes = reinterpret_cast<const char*>(data);
	RecvStream_.insert(RecvStream_.end(), bytes, bytes + len);
}

void CustomConnection::FailFraming(DWORD err) {
	LastErr      = err;
	FramingError_ = true;
}

// ---- 默认协议：4 字节大端长度前缀 + 负载 ----
std::unique_ptr<SocketSendContext> CustomConnection::EncodeMessage(const BYTE* data, size_t size) {
	if (!data || size == 0) {
		LastErr = WSAEINVAL;
		return nullptr;
	}
	if (size > kMaxTcpMessage) {
		LastErr = WSAEMSGSIZE;
		return nullptr;
	}

	const size_t total = kFrameHeaderSize + size;
	auto sc = std::make_unique<SocketSendContext>();
	sc->buffer = static_cast<PBYTE>(malloc(total));
	if (!sc->buffer) {
		LastErr = WSAENOBUFS;
		return nullptr;
	}

	const UINT32 netLength = static_cast<UINT32>(htonl(static_cast<UINT32>(size)));
	memcpy(sc->buffer, &netLength, kFrameHeaderSize);
	memcpy(sc->buffer + kFrameHeaderSize, data, size);
	sc->size  = total;
	sc->owned = true;
	sc->SetBuffer(sc->buffer, total);
	return sc;
}

bool CustomConnection::PopMessage(std::vector<char>& out) {
	if (RecvStream_.size() < kFrameHeaderSize) return false;

	UINT32 netLength = 0;
	memcpy(&netLength, RecvStream_.data(), kFrameHeaderSize);
	const UINT32 length = static_cast<UINT32>(ntohl(netLength));
	if (length > kMaxTcpMessage) {
		FailFraming(WSAEMSGSIZE);  // 非法长度：立即停止，避免无上限缓存
		return false;
	}

	const size_t frameSize = kFrameHeaderSize + static_cast<size_t>(length);
	if (RecvStream_.size() < frameSize) return false;

	const auto headerEnd = RecvStream_.begin() + static_cast<std::ptrdiff_t>(kFrameHeaderSize);
	const auto frameEnd  = RecvStream_.begin() + static_cast<std::ptrdiff_t>(frameSize);
	out.assign(headerEnd, frameEnd);
	RecvStream_.erase(RecvStream_.begin(), frameEnd);
	return true;
}

bool CustomConnection::OnMessage(std::vector<char>&& message) {
	(void)message;
	// 未设置 SocketEvent 且未重写本函数时，消息在此丢弃。
	return true;
}

void CustomConnection::OnDisconnected() {
	// 可在子类中做断连清理；共享 IOCP 的回收由 Server/Client 负责。
}

}  // namespace nbase

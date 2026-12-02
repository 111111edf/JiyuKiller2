#include "base/network/socket.h"
#include "base/network/network_util.h"

namespace nbase {

// ============================ CustomSocket ============================
void CustomSocket::StartListenThread() {
	if (ThreadListenLoop.joinable()) return;
	ThreadListenLoop = std::thread(&CustomSocket::ListenLoop, this);
}

void CustomSocket::ListenLoop() {
	DWORD       bytes = 0;
	ULONG_PTR   key   = 0;
	OVERLAPPED* pov   = nullptr;

	while (IsRunning) {
		// 每次迭代给子类一次回收时机（Server 用；其他类型为空实现）。
		try {
			OnLoopTick();
		}
		catch (...) {
			LastErr = ERROR_UNHANDLED_EXCEPTION;
			IsRunning = false;
			Notify(SocketEventType::ERROR_OCCUR);
			break;
		}

		// 有完成包就处理；超时返回是为了周期性检查 IsRunning。
		const BOOL ok = GetQueuedCompletionStatus(Iocp_.Get(), &bytes, &key, &pov, kIocpWaitMs);
		if (!pov) {
			if (ok) continue;  // 唤醒包（PostQueuedCompletionStatus）
			const DWORD err = ::GetLastError();
			if (err == WAIT_TIMEOUT) continue;
			LastErr = err;
			Notify(SocketEventType::ERROR_OCCUR);
			break;
		}

		SocketIoContext* io = SocketIoContext::FromOverlapped(pov);
		if (!ok) io->errCode = ::GetLastError();
		// 优先按上下文的所属对象路由（共享 IOCP 时指向 Connection），
		// 其次按完成键（独立 IOCP 时等于 this）。
		CustomSocket* owner = io->self ? io->self
			: (key ? reinterpret_cast<CustomSocket*>(key) : this);
		owner->Dispatch(io, bytes, ok);
	}

	Notify(SocketEventType::SOCKET_CLOSED);
}

void CustomSocket::Dispatch(SocketIoContext* io, DWORD bytes, BOOL ok) {
	if (!io) return;
	try {
		switch (io->op) {
		case Socketop::RECV:    HandleRecv(static_cast<SocketRecvContext*>(io), bytes, ok); break;
		case Socketop::SEND:    HandleSend(static_cast<SocketSendContext*>(io), bytes, ok); break;
		case Socketop::ACCEPT:  HandleAccept(static_cast<SocketAcceptContext*>(io), bytes, ok); break;
		case Socketop::CONNECT: HandleConnect(static_cast<SocketConnectContext*>(io), bytes, ok); break;
		default: break;
		}
	}
	catch (...) {
		LastErr = ERROR_UNHANDLED_EXCEPTION;
		IsRunning = false;
		Notify(SocketEventType::ERROR_OCCUR);
	}
}

void CustomSocket::DrainIocp(DWORD maxWaitMs) {
	if (!Iocp_ || !Iocp_.IsOwner()) return;  // 共享端口由拥有者统一排空
	DWORD       bytes = 0;
	ULONG_PTR   key   = 0;
	OVERLAPPED* pov   = nullptr;
	const ULONGLONG deadline = GetTickCount64() + maxWaitMs;

	// 连续 10 次超时（约 100ms 空闲）或到达时限即认为已排空。
	for (DWORD idle = 0; idle < 10 && GetTickCount64() <= deadline;) {
		const BOOL ok = GetQueuedCompletionStatus(Iocp_.Get(), &bytes, &key, &pov, 10);
		if (ok || pov) {  // 成功完成，或失败的 I/O 完成包
			idle = 0;
			continue;
		}
		if (::GetLastError() == WAIT_TIMEOUT) {
			++idle;
			continue;
		}
		break;  // 端口已关闭等致命错误
	}
}

void CustomSocket::WakeListenLoop() {
	if (Iocp_) PostQueuedCompletionStatus(Iocp_.Get(), 0, 0, nullptr);
}

bool CustomSocket::StopListenThread() {
	IsRunning = false;
	if (Socketobject != INVALID_SOCKET) CancelIoEx(reinterpret_cast<HANDLE>(Socketobject), nullptr);
	if (!ThreadListenLoop.joinable()) return true;
	if (ThreadListenLoop.get_id() == std::this_thread::get_id()) return false;  // 不能 join 自己
	WakeListenLoop();
	ThreadListenLoop.join();
	return true;
}

void CustomSocket::CloseSocket() {
	if (Socketobject == INVALID_SOCKET) return;
	closesocket(Socketobject);
	Socketobject = INVALID_SOCKET;
}

bool CustomSocket::EnsureSocket(int type, int proto) {
	if (Socketobject != INVALID_SOCKET) return true;
	// 未初始化 Winsock 时 socket() 会返回 INVALID_SOCKET(10093)，这里兜底初始化，
	// 避免调用方必须手动调用 WSAGlobalInit()。
	if (!EnsureNetworkInitialized()) {
		LastErr = WSANOTINITIALISED;
		return false;
	}
	Socketobject = socket(AF_INET, type, proto);
	if (Socketobject == INVALID_SOCKET) {
		LastErr = WSAGetLastError();
		return false;
	}
	BOOL yes = TRUE;
	setsockopt(Socketobject, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
	return true;
}

bool CustomSocket::IsBound() const {
	sockaddr_in addr{};
	return GetCurrentSockInfo(reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) && addr.sin_port != 0;
}

bool CustomSocket::GetCurrentSockInfo(sockaddr* out, int length) const {
	if (Socketobject == INVALID_SOCKET || !out) return false;
	int len = length;
	return getsockname(Socketobject, out, &len) == 0;
}

bool CustomSocket::Notify(SocketEventType type) {
	return NotifyFrom(this, type);
}

bool CustomSocket::NotifyFrom(CustomSocket* eventObject, SocketEventType type) {
	try {
		SocketEvent cb = Callback;  // 拷贝一份，允许回调线程内重设回调
		return !cb || cb(eventObject ? eventObject : this, type);
	}
	catch (...) {
		LastErr = ERROR_UNHANDLED_EXCEPTION;
		IsRunning = false;
		return false;
	}
}

CustomSocket::~CustomSocket() {
	// 约定：子类析构前必须已 Stop()；此处只兜底关闭句柄，避免泄漏。
	CloseSocket();
}

bool CustomSocket::AttachEvent(SocketEvent event) {
	if (!event) return false;
	if (IsRunning) return false;  // 运行中重设会与监听线程竞争，须先 Stop()
	Callback = std::move(event);
	return true;
}

// static
bool CustomSocket::WSAGlobalInit() {
	// 交由 network_util 统一做进程内一次性的 WSAStartup（线程安全）。
	return EnsureNetworkInitialized();
}

// static
int CustomSocket::WSAGlobalCleanUp() {
	return WSACleanup();
}

}  // namespace nbase

#include "base/network/socket.h"
#include "base/network/network_util.h"

#if defined(OS_WIN)
#include <ws2tcpip.h>   // IP_MULTICAST_IF / IP_MULTICAST_TTL
#endif

namespace nbase {

bool CustomDatagram::SubmitRecv(SocketRecvContext* ctx) {
	ctx->fromLen = sizeof(ctx->from);
	DWORD flags = 0, bytes = 0;
	if (WSARecvFrom(ctx->sock, &ctx->wsaBuf, 1, &bytes, &flags,
		reinterpret_cast<sockaddr*>(&ctx->from), &ctx->fromLen, &ctx->ov, nullptr) != SOCKET_ERROR)
		return true;
	const int err = WSAGetLastError();
	if (err == WSA_IO_PENDING) return true;
	LastErr = err;
	return false;
}

bool CustomDatagram::SubmitSend(SocketSendContext* ctx) {
	DWORD bytes = 0, flags = 0;
	if (WSASendTo(ctx->sock, &ctx->wsaBuf, 1, &bytes, flags,
		reinterpret_cast<const sockaddr*>(&ctx->to), sizeof(ctx->to), &ctx->ov, nullptr) != SOCKET_ERROR)
		return true;
	const int err = WSAGetLastError();
	if (err == WSA_IO_PENDING) return true;
	LastErr = err;
	return false;
}

void CustomDatagram::OnZeroBytes(SocketRecvContext* ctx) {
	// UDP 无连接语义，0 字节不代表对端关闭，继续收包。
	RePostOrReport(ctx);
}

bool CustomDatagram::OnRecvData(SocketRecvContext* ctx, DWORD bytes) {
	if (!ctx) return false;
	ctx->wsaBuf.len = bytes;  // 供回调读取本次数据长度（capacity 保持不变）
	return InvokeRecvCallback(ctx);
}

CustomDatagram::CustomDatagram() {
	BufSize  = kRecvBufSize;
	SockType = SocketType::socketDatagram;
}

CustomDatagram::~CustomDatagram() {
	Stop();
}

bool CustomDatagram::Start() {
	if (IsRunning) return true;
	if (!EnsureSocket(SOCK_DGRAM, IPPROTO_UDP)) return false;
	if (!IsBound() && !Bind(SelfIPAddress, SelfPort)) return false;

	auto fail = [this](DWORD err) {
		LastErr = err;
		Stop();
		return false;
	};

	Iocp_.Destroy();
	if (!Iocp_.Create()) return fail(Iocp_.GetError());
	if (!Iocp_.Associate(reinterpret_cast<HANDLE>(Socketobject), reinterpret_cast<ULONG_PTR>(this)))
		return fail(Iocp_.GetError());

	// 接收投递必须先于线程启动：IOCP 会缓存完成包，由 ListenLoop 消费。
	RecvCtxs.reserve(kRecvPoolSize);  // 先分配，避免投递后 push_back 失败
	IsRunning = true;
	for (size_t i = 0; i < kRecvPoolSize; ++i) {
		auto ctx = std::make_unique<SocketRecvContext>();
		if (!ctx->buffer) return fail(WSAENOBUFS);
		ctx->sock = Socketobject;
		ctx->self = this;
		if (!PostRecv(ctx.get())) return fail(LastErr);
		RecvCtxs.push_back(std::move(ctx));
	}
	StartListenThread();
	return true;
}

void CustomDatagram::Stop() {
	if (!StopListenThread()) return;  // 在回调线程内调用：交由外部线程收尾
	CloseSocket();
	if (Iocp_) DrainIocp();          // 先排空取消产生的完成包，再释放上下文
	CleanupContexts();
	Iocp_.Destroy();
}

bool CustomDatagram::Bind(UINT32 localIp, UINT16 port) {
	if (IsRunning) {
		LastErr = WSAEISCONN;
		return false;
	}
	if (!EnsureSocket(SOCK_DGRAM, IPPROTO_UDP)) return false;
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

	// 端口为 0 时回读内核分配的地址。
	if (!GetCurrentSockInfo(reinterpret_cast<sockaddr*>(&addr), sizeof(addr))) {
		LastErr = WSAGetLastError();
		CloseSocket();
		return false;
	}
	SelfIPAddress = ntohl(addr.sin_addr.s_addr);
	SelfPort      = ntohs(addr.sin_port);
	return true;
}

bool CustomDatagram::Bind(const std::string& ipport) {
	UINT32 ip   = 0;
	UINT16 port = 0;
	if (!AnalyzeNetAddress(ipport, ip, port)) return false;
	return Bind(ip, port);
}

bool CustomDatagram::Bind(const std::string& ipaddr, UINT16 port) {
	const UINT32 ip = InetStringToNumber(ipaddr);
	if (ip == INADDR_NONE) return false;
	return Bind(ip, port);
}

void CustomDatagram::SetDest(UINT32 ipaddr, UINT16 port) {
	DestIPAddress = ipaddr;
	DestPort      = port;
}

bool CustomDatagram::SetDest(const std::string& ipport) {
	UINT32 ip   = 0;
	UINT16 port = 0;
	if (!AnalyzeNetAddress(ipport, ip, port)) return false;
	SetDest(ip, port);
	return true;
}

bool CustomDatagram::SetDest(const std::string& ipaddr, UINT16 port) {
	const UINT32 ip = InetStringToNumber(ipaddr);
	if (ip == INADDR_NONE) return false;
	SetDest(ip, port);
	return true;
}

bool CustomDatagram::SetDestDomain(const std::string& domain) {
	UINT32 ip   = 0;
	UINT16 port = 0;
	if (!AnalyzeNetDomain(domain, ip, port)) return false;
	SetDest(ip, port);
	return true;
}

bool CustomDatagram::SetMulticastInterface(UINT32 localIp) {
	if (Socketobject == INVALID_SOCKET) {
		LastErr = WSAENOTCONN;
		return false;
	}
	in_addr addr{};
	addr.s_addr = htonl(localIp);
	if (::setsockopt(Socketobject, IPPROTO_IP, IP_MULTICAST_IF,
		reinterpret_cast<const char*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		return false;
	}
	// 回读校验：某些系统会静默忽略非法/不属于本机的地址。
	in_addr actual{};
	int len = sizeof(actual);
	if (::getsockopt(Socketobject, IPPROTO_IP, IP_MULTICAST_IF,
		reinterpret_cast<char*>(&actual), &len) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		return false;
	}
	if (actual.s_addr != addr.s_addr) {
		LastErr = WSAEADDRNOTAVAIL;
		return false;
	}
	return true;
}

bool CustomDatagram::SetMulticastTTL(BYTE ttl) {
	if (Socketobject == INVALID_SOCKET) {
		LastErr = WSAENOTCONN;
		return false;
	}
	if (ttl == 0) {
		LastErr = WSAEINVAL;
		return false;
	}
	const DWORD value = ttl;   // Windows 的 IP_MULTICAST_TTL 期望 DWORD
	if (::setsockopt(Socketobject, IPPROTO_IP, IP_MULTICAST_TTL,
		reinterpret_cast<const char*>(&value), sizeof(value)) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		return false;
	}
	DWORD actual = 0;
	int len = sizeof(actual);
	if (::getsockopt(Socketobject, IPPROTO_IP, IP_MULTICAST_TTL,
		reinterpret_cast<char*>(&actual), &len) == SOCKET_ERROR) {
		LastErr = WSAGetLastError();
		return false;
	}
	if (actual != value) {
		LastErr = WSAEINVAL;
		return false;
	}
	return true;
}

bool CustomDatagram::ValidateDatagram(const BYTE* pData, size_t size) {
	if (Socketobject == INVALID_SOCKET) { LastErr = WSAENOTCONN;       return false; }
	if (DestPort == 0)                  { LastErr = WSAEDESTADDRREQ;   return false; }
	if (!pData || size == 0)            { LastErr = WSAEINVAL;         return false; }
	if (size > kMaxUdpPayload)          { LastErr = WSAEMSGSIZE;       return false; }
	return true;
}

bool CustomDatagram::SendUDPPackage(const BYTE* pData, size_t Datasize) {
	if (!ValidateDatagram(pData, Datasize)) return false;

	const sockaddr_in target = MakeSockAddr(DestIPAddress, DestPort);
	const int sent = sendto(Socketobject, reinterpret_cast<const char*>(pData), static_cast<int>(Datasize),
		0, reinterpret_cast<const sockaddr*>(&target), sizeof(target));
	if (sent != SOCKET_ERROR) return static_cast<size_t>(sent) == Datasize;
	LastErr = WSAGetLastError();
	return false;
}

bool CustomDatagram::SendUDPPackage(UINT32 ipaddr, UINT16 port, const BYTE* pData, size_t Datasize) {
	SetDest(ipaddr, port);
	return SendUDPPackage(pData, Datasize);
}

bool CustomDatagram::SendUDPPackage(const std::string& ipport, const BYTE* pData, size_t Datasize) {
	if (!SetDest(ipport)) return false;
	return SendUDPPackage(pData, Datasize);
}

bool CustomDatagram::SendUDPPackage(const std::string& ipaddr, UINT16 port, const BYTE* pData, size_t Datasize) {
	if (!SetDest(ipaddr, port)) return false;
	return SendUDPPackage(pData, Datasize);
}

bool CustomDatagram::SendUDPPackageAsync(const BYTE* pData, size_t Datasize) {
	if (!ValidateDatagram(pData, Datasize)) return false;

	auto sc = MakeSendContext(pData, Datasize);
	if (!sc) {
		LastErr = WSAENOBUFS;
		return false;
	}
	sc->sock = Socketobject;
	sc->to   = MakeSockAddr(DestIPAddress, DestPort);
	return SubmitSendContext(std::move(sc));
}

bool CustomDatagram::SendUDPPackageAsync(UINT32 ipaddr, UINT16 port, const BYTE* pData, size_t Datasize) {
	SetDest(ipaddr, port);
	return SendUDPPackageAsync(pData, Datasize);
}

bool CustomDatagram::SendUDPPackageAsync(const std::string& ipport, const BYTE* pData, size_t Datasize) {
	if (!SetDest(ipport)) return false;
	return SendUDPPackageAsync(pData, Datasize);
}

bool CustomDatagram::SendUDPPackageAsync(const std::string& ipaddr, UINT16 port, const BYTE* pData, size_t Datasize) {
	if (!SetDest(ipaddr, port)) return false;
	return SendUDPPackageAsync(pData, Datasize);
}

}  // namespace nbase

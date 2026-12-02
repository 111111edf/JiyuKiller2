#include "Core/main/main.h"
#include "Base/network/network_util.h"
#include <cstring>
#include <memory>
#include <objbase.h>
namespace Main {

// ============================ UDP 端点 ============================
// 分层与职责：
//   InitSocket()    创建 → 绑定本地端口 → 启动（建 IOCP / 投递接收上下文），失败不留半成品；
//   UnInitSocket()  停止监听线程并释放对象；
//   BindPort()      只负责本地端口：未初始化时只记录，已初始化时按新端口重建并回滚；
//   SendUDPData()   把一段数据原样交给内核，返回值即真实发送结果；
//   SendCOMDPack()  组装 COMD 命令事务报文（关机 / 重启等），再交给 SendUDPData()；
//   SendRemoteChat() 组装 Mythware 聊天报文，再交给 SendUDPData()。
//
// 目标地址使用 CustomDatagram 的 SetDest 状态（各 Send* 每次发送前设置），
// 因为本文件的所有调用都来自 UI 线程，不做额外加锁。
//
// 关于 Winsock 收尾：进程级初始化由 nbase::EnsureNetworkInitialized()
// （Base/network/network_util.cpp）用 std::call_once 完成，且没有对应的复位接口。
// 一旦在这里调用 CustomSocket::WSAGlobalCleanUp()（= WSACleanup），call_once 不会再次
// 执行 WSAStartup，之后再建套接字会永久返回 WSANOTINITIALISED(10093)，
// 所以 UnInitSocket() 只释放套接字对象，不调用 WSACleanup。

namespace {

// COMD 报文里的发送端地址（COMDPackHeader::src_ip）必须是本机真实 IPv4：
// 抓包里该字段就是教师端自己的地址。这里从系统已配置的地址里挑与目标同网段的一个，
// 没有同网段地址时退回第一个（与 Main::RefushDeviceList 取 ipaddr[0] 的既有做法一致）。
UINT32 LocalIPv4For(UINT32 target) {
	std::vector<IpAddressMask> addrs;
	if (!GetIpAddressListWithMask(addrs) || addrs.empty()) return 0;
	for (const auto& addr : addrs) {
		if ((addr.ip & addr.netmask) == (target & addr.netmask)) return addr.ip;
	}
	return addrs.front().ip;
}

// 频道 -> 会话组播端点。公式取自 Core/temp/test.py 的 get_session_endpoint()：
//   地址 225.2.{频道+1}.1，端口 5000 + 频道 * 512（频道 1..32）。
// 教师端把黑屏 / 解锁这类“会话”MESS 报文发到该端点，学生端在上面加入组播监听。
constexpr BYTE   kChannelMin      = 1;
constexpr BYTE   kChannelMax      = 32;
constexpr UINT32 kSessionMcastNet = 0xE1020001;   // 225.2.0.1，频道部分占第三个字节
constexpr DWORD  kSessionBasePort = 5000;
constexpr DWORD  kSessionPortStep = 0x200;

}  // namespace

bool GetChannelEndpoint(BYTE channel, UINT32* mcastIp, WORD* port) {
	if (channel < kChannelMin || channel > kChannelMax) return false;
	if (mcastIp) *mcastIp = kSessionMcastNet + (static_cast<UINT32>(channel) + 1) * 0x100;
	if (port)    *port    = static_cast<WORD>(kSessionBasePort + channel * kSessionPortStep);
	return true;
}
bool SetChannel(DWORD Val) {
	// 频道 1..32（教师端约定）；越界拒绝，避免把会话报文发到错误的组播端点。
	if (Val < kChannelMin || Val > kChannelMax) return false;
	Mythware::Channel = static_cast<BYTE>(Val);
	return true;
}
bool InitSocket() {
	if (IsInitedSocket) return true;
	if (!CustomSocket::WSAGlobalInit()) return false;

	// 先绑端口再启动：Start() 只在“尚未绑定”时自行绑定，显式绑定才能用上 Port。
	// Port == 0 时由内核分配，Bind() 会回读真实端口，Start() 不会重复绑定。
	std::unique_ptr<CustomDatagram> sock(new CustomDatagram);
	if (!sock->Bind(INADDR_ANY, DestPort)) return false;
	if (!sock->Start()) return false;

	Socket         = sock.release();
	IsInitedSocket = true;
	return true;
}
void UnInitSocket() {
	if (!IsInitedSocket || !Socket) return;
	// 先清状态再销毁：析构会 join 监听线程，期间不应再有别的入口拿到半死的 Socket。
	CustomDatagram* sock = Socket;
	Socket               = nullptr;
	IsInitedSocket       = false;
	delete sock;  // ~CustomDatagram() -> Stop()：停止线程、排空完成包、释放上下文
}
bool BindPort(WORD port) {
	if (!IsInitedSocket || !Socket) {
		// 尚未初始化：只记录，InitSocket() 会按该端口绑定。
		DestPort = port;
		return true;
	}
	if (port == DestPort && Socket->GetRunningStatus()) return true;  // 端口没变，无需重建

	// 运行中换端口只能先停（Bind() 在运行状态下会返回 WSAEISCONN）。
	const WORD oldPort = DestPort;
	Socket->Stop();
	if (Socket->Bind(INADDR_ANY, DestPort) && Socket->Start()) {
		DestPort = port;
		return true;
	}

	// 换端口失败（多为端口被占用）：回滚到原端口，避免端点停在“已停止”状态。
	Socket->Stop();
	DestPort = oldPort;
	if (Socket->Bind(INADDR_ANY, oldPort)) Socket->Start();
	return false;
}
bool SendUDPData(const BYTE* pData, size_t Datasize) {
	if (!IsInitedSocket || !Socket) return false;
	// 同步发送：返回时数据已交给内核（不保证对端收到），失败原因见
	// Socket->GetSocketLastError()。
	return Socket->SendUDPPackageAsync(pData, Datasize);
}

// 组装一条 COMD 事务：40 字节头 + payload + 1 字节尾 0x00，填好长度后同步发出。
// payload 必须已填好 total_size（= payloadSize）与 category；长度按 payloadSize 计算，
// 因此关机 / 聊天 / URL / 程序 / 锁定键鼠共用这一段，不需要每个命令各写一遍。
static bool SendCOMDEnvelope(UINT32 ipaddr, const void* payload, size_t payloadSize) {
	if (!IsInitedSocket || !Socket) return false;
	if (!payload || payloadSize == 0) return false;
	// 头 + payload + 尾必须还能塞进一个 UDP 报文。
	if (payloadSize > kMaxUdpPayload - sizeof(Mythware::COMDPackHeader) - 1) return false;

	using namespace Mythware;
	std::vector<BYTE> buffer(sizeof(COMDPackHeader) + payloadSize + 1, 0);
	auto* header = reinterpret_cast<COMDPackHeader*>(buffer.data());

	// 每次事务一个 GUID：IDA 里 CCommandTransaction 的构造参数就是 _GUID*，
	// test.py 也是每条命令 uuid4().bytes_le。
	if (FAILED(CoCreateGuid(&header->guid))) return false;

	header->magic    = COMD;
	header->version  = 0x00010000;
	// size = guid 之后的字节数：protocol + src_ip + payload_size + payload + 尾字节。
	constexpr DWORD kAfterGuid = 3 * sizeof(DWORD) + 1;
	header->size         = static_cast<DWORD>(kAfterGuid + payloadSize);
	header->protocol     = 20000;
	header->src_ip       = htonl(LocalIPv4For(ipaddr));
	header->payload_size = static_cast<DWORD>(payloadSize);

	std::memcpy(buffer.data() + sizeof(COMDPackHeader), payload, payloadSize);
	buffer.back() = 0;

	Socket->SetDest(ipaddr, DestPort);      // ipaddr 约定为 InetStringToNumber() 的数值形式
	return SendUDPData(buffer.data(), buffer.size());
}
bool SendRemoteShutdown(UINT32 ipaddr, DWORD type, std::wstring Content, DWORD delay) {
	using namespace Mythware;
	COMDPackShutdownPayload payload = {};
	// 文本区是定长 WCHAR[256]，必须留结尾 '\0'；超长内容直接拒绝，不静默截断。
	if (Content.size() >= sizeof(payload.text_utf16) / sizeof(WCHAR)) return false;

	payload.Base.total_size = static_cast<DWORD>(sizeof(payload));
	payload.Base.category   = 0x200;   // 应用命令（学生端 sub_44A490 分支）
	payload.Base.flags      = 0;
	payload.cmdId           = type;
	payload.delay           = delay;       // 默认立即执行；抓包样本是 15 秒倒计时
	// 抓包样本（同时带提示文本）该字段为 1，无文本时取 0（与 test.py 一致）；
	// 字段含义未在抓包/IDB 中确认，仅按“有文本=1”复现该样本。
	payload.field_14        = Content.empty() ? 0 : 1;
	wcscpy_s(payload.text_utf16, Content.c_str());

	return SendCOMDEnvelope(ipaddr, &payload, sizeof(payload));
}
bool SendCOMDChat(UINT32 ipaddr, std::wstring Content) {
	using namespace Mythware;
	COMDPackChatPayload payload = {};
	// 正文区定长 WCHAR[448]，必须留结尾 '\0'；超长内容直接拒绝。
	if (Content.size() >= sizeof(payload.text_utf16) / sizeof(WCHAR)) return false;

	payload.Base.total_size = static_cast<DWORD>(sizeof(payload));
	payload.Base.category   = chat;    // 0x800
	payload.Base.flags      = 0;
	// 抓包里该字段是 UTF-16 字符数（"11111" 对应 5），不是命令号，也不含结尾 '\0'。
	payload.text_len        = static_cast<DWORD>(Content.size());
	wcscpy_s(payload.text_utf16, Content.c_str());

	return SendCOMDEnvelope(ipaddr, &payload, sizeof(payload));
}
bool SendCOMDOpenUrl(UINT32 ipaddr, std::wstring Url) {
	using namespace Mythware;
	COMDPackUrlPayload payload = {};
	if (Url.size() >= sizeof(payload.url_utf16) / sizeof(WCHAR)) return false;

	payload.Base.total_size = static_cast<DWORD>(sizeof(payload));
	payload.Base.category   = 0x200;
	payload.Base.flags      = 0;
	payload.cmdId           = OpenUrl;
	payload.reserved        = 0;
	wcscpy_s(payload.url_utf16, Url.c_str());

	return SendCOMDEnvelope(ipaddr, &payload, sizeof(payload));
}
bool SendCOMDOpenProgram(UINT32 ipaddr, std::wstring Path, std::wstring Args,
	DWORD Show, DWORD Fallback) {
	using namespace Mythware;
	COMDPackProgramPayload payload = {};
	if (Path.size() >= sizeof(payload.path_utf16) / sizeof(WCHAR)) return false;
	if (Args.size() >= sizeof(payload.args_utf16) / sizeof(WCHAR)) return false;

	payload.Base.total_size = static_cast<DWORD>(sizeof(payload));
	payload.Base.category   = 0x200;
	payload.Base.flags      = 0;
	payload.cmdId           = OpenProgram;
	payload.fallback        = Fallback;
	payload.show            = Show;
	wcscpy_s(payload.path_utf16, Path.c_str());
	wcscpy_s(payload.args_utf16, Args.c_str());

	return SendCOMDEnvelope(ipaddr, &payload, sizeof(payload));
}
bool SendCOMDLockInput(UINT32 ipaddr, bool LockInput, bool TimerFlag, DWORD Timeout) {
	using namespace Mythware;
	COMDPackLockInputPayload payload = {};

	payload.Base.total_size = static_cast<DWORD>(sizeof(payload));
	payload.Base.category   = 0x200;
	payload.Base.flags      = 0;
	payload.cmdId           = Mythware::LockInput;   // COMDcmdID::LockInput（参数同名，需限定）
	payload.lock_input      = LockInput ? TRUE : FALSE;
	payload.timer_flag      = TimerFlag ? TRUE : FALSE;
	payload.timeout         = Timeout;
	payload.has_text        = 0;

	return SendCOMDEnvelope(ipaddr, &payload, sizeof(payload));
}
// 组装一条 MESS 报文：16 字节头 + payload。MESS 的 payload 长度随消息不同
// （聊天 848、解锁 13），所以统一在这里拼，各 Send* 只负责填 payload。
// destIp/destPort 是报文的网络目的地；targetIp 写进 MESS 头的 dest_ip（接收者过滤用），
// 两者可以不同：解锁包发到组播端点，但只有 dest_ip 指向的那台学生处理它。
static bool SendMESSEnvelope(UINT32 destIp, WORD destPort, UINT32 targetIp,
	const void* payload, size_t payloadSize) {
	if (!IsInitedSocket || !Socket) return false;
	if (!payload || payloadSize == 0) return false;
	if (payloadSize > kMaxUdpPayload - sizeof(Mythware::MESSPackHeader)) return false;

	using namespace Mythware;
	std::vector<BYTE> buffer(sizeof(MESSPackHeader) + payloadSize, 0);
	auto* header = reinterpret_cast<MESSPackHeader*>(buffer.data());
	header->magic      = MESS;
	header->sender_id  = 1;
	header->rcpt_count = 1;
	header->dest_ip    = htonl(targetIp);   // 报文字段是网络字节序
	std::memcpy(buffer.data() + sizeof(MESSPackHeader), payload, payloadSize);

	Socket->SetDest(destIp, destPort);      // ip 约定为 InetStringToNumber() 的数值形式
	return SendUDPData(buffer.data(), buffer.size());
}

bool SendRemoteChat(UINT32 ipaddr, std::wstring Content) {
	if (!IsInitedSocket || !Socket) return false;

	using namespace Mythware;
	// 正文区是定长 WCHAR[416]，必须留结尾 '\0'；超长内容直接拒绝，
	// 而不是静默截断成一条对端无法完整还原的消息。
	if (Content.size() >= sizeof(MESSPayloadMessage::text_utf16) / sizeof(WCHAR)) return false;

	MESSPayloadMessage payload = {};
	payload.total_size = static_cast<UINT32>(sizeof(MESSPayloadMessage));
	payload.msg_type   = chat;            // 0x800
	payload.category   = 0;
	payload.field_1    = 1;               // 沿用旧构造器的默认值
	wcscpy_s(payload.text_utf16, Content.c_str());  // 长度已校验，模板重载自带容量

	// 聊天属于 MESS，官方教师端发给学生的**会话端点**（ipaddr : 5000+频道*512），
	// 不是 COMD 的主通道 4705（见 Core/temp/README.md 的通道表与 test.py 的 send_chat）。
	UINT32 unusedIp = 0;
	WORD   sessionPort = 0;
	if (!GetChannelEndpoint(Channel, &unusedIp, &sessionPort)) return false;
	return SendMESSEnvelope(ipaddr, sessionPort, ipaddr, &payload, sizeof(payload));
}

// 黑屏 / 解除的 MESS 发送：先单播到学生的会话端口，再发一份频道组播副本。
// 实测结论（本次联调）：
//   - 单播到学生会话端口（5000+频道*512）的 MESS 一定能被处理（聊天探针弹窗验证过）；
//   - 组播副本是教师端抓包里的官方路径，但需要正确的出口网卡 + TTL，且部分网络/学生端
//     收不到，所以单播为主、组播为辅，两条都发。
// 黑屏与解除包都是幂等的（同一组 flags），重复发送没有副作用。
static bool SendMESSBlackscreen(UINT32 ipaddr, const void* payload, size_t payloadSize) {
	using namespace Mythware;
	UINT32 mcastIp = 0;
	WORD   sessionPort = 0;
	if (!GetChannelEndpoint(Channel, &mcastIp, &sessionPort)) return false;

	const bool unicastOk = SendMESSEnvelope(ipaddr, sessionPort, ipaddr, payload, payloadSize);

	// 组播副本：出口网卡取目标学生同网段的本机地址，TTL 用教师端抓包值 64。
	const UINT32 localIp = LocalIPv4For(ipaddr);
	const bool  mcastOk = (localIp == 0 || Socket->SetMulticastInterface(localIp)) &&
		Socket->SetMulticastTTL(64) &&
		SendMESSEnvelope(mcastIp, sessionPort, ipaddr, payload, payloadSize);

	return unicastOk || mcastOk;
}

bool SendRemoteBlackscreen(UINT32 ipaddr, BOOL LockInput, DWORD Timeout) {
	if (!IsInitedSocket || !Socket) return false;

	using namespace Mythware;
	// 教师端真实抓包（→ 225.2.2.1:5512，UDP 载荷 55 字节 = MESS 头 16 + payload 39）：
	//   total_size 39 / msg_type 0x20 / start_flag 0x80000000 / lock_input 1 /
	//   field_1(=timer_flag) 1 / timeout 10 / has_text 0 / text_color 0x00FFFFFF /
	//   field_5 0 / 尾部 01 00 00。
	// 这条 MESS 路径才是学生端“黑屏窗口 + bit 0x20 状态位”的来源（见 Core/temp/README.md
	// 的“黑屏命令的双路径之谜”）；键鼠锁定由 COMD case 6 负责，两条要一起发。
	MESSPayloadBlackscreenNoText payload = {};
	payload.Base.total_size = static_cast<UINT32>(offsetof(MESSPayloadBlackscreenNoText, pad) +
		sizeof(payload.pad));                       // 39：结构体因对齐 sizeof 是 40
	payload.Base.msg_type   = BlackScreen;
	payload.Base.start_flag = 0x80000000;           // 开始黑屏
	payload.Base.lock_input = LockInput ? TRUE : FALSE;
	payload.Base.timer_flag = 1;                    // 禁用学生端本地定时器，由本工具负责解锁
	payload.Base.timeout    = Timeout;
	payload.Base.has_text   = FALSE;
	payload.Base.text_color = 0x00FFFFFF;           // COLORREF 白
	payload.Base.field_5    = 0;
	// 尾部 3 字节：本次教师端抓包是 01 00 00（项目笔记里的旧样本是 A0 05 20），学生端不校验。
	payload.pad[0] = 0x01;
	payload.pad[1] = 0x00;
	payload.pad[2] = 0x00;

	return SendMESSBlackscreen(ipaddr, &payload,
		offsetof(MESSPayloadBlackscreenNoText, pad) + sizeof(payload.pad));
}

bool SendRemoteUnlockBlackscreen(UINT32 ipaddr) {
	if (!IsInitedSocket || !Socket) return false;

	using namespace Mythware;
	// 教师端真实抓包（→ 225.2.2.1:5512，UDP 载荷 29 字节 = MESS 头 16 + payload 13）：
	//   total_size 13 / msg_type 0x20 / start_flag 0x90000000（清除 0x20 位）/ 01。
	// 学生端反编译确认：COMD case 6 的 lock_input=0 不是解锁，解锁只能走这个停止包。
	MESSPayloadBlackscreenStop payload = {};
	payload.total_size = static_cast<UINT32>(sizeof(payload));
	payload.msg_type   = BlackScreen;
	payload.start_flag = 0x90000000;
	payload.tail       = 0x01;

	return SendMESSBlackscreen(ipaddr, &payload, sizeof(payload));
}

bool SendRemoteShutdown(UINT32 ipaddr, DWORD type) {
	if (!IsInitedSocket || !Socket) return false;
	// 抓包里教师端发的是 0x10000014 = Force | ShutDown：强制关机、跳过学生端确认。
	return SendRemoteShutdown(ipaddr, type | Mythware::Force, L"");
}
}

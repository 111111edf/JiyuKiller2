#pragma once
#pragma warning( disable : 4995 )
#include <windows.h>
#include <gdiplus.h>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "Base/win32/winntEx.h"
#include "Base/win32/shared_memory.h"
#include "Core/base_config.h"
#include "Core/Strdef.h"
#include "Core/utils/stringtable.h"
#include "Core/utils/CustomhKey.h"
#include "Core/utils/Tool.h"
#include "Core/utils/ThreadTimer.h"
#include "Core/utils/System.h"
#include "Core/utils/ZipUtils.h"
#include "Media/media/media.h"
#include "Public/ShareMemory.h"
#include "Base/network/socket.h"
using namespace nbase;
using Shm = win32::SharedMemory;
using Shmv = Shm::MappedViewOf<PBYTE>;

namespace Main {

enum class FeatureType {	 // 功能类型
	DisableRemoteControl,	 // 阻止受控端软件控制本机
	DisableBlockInput,		 // 阻止受控端软件锁定键鼠输入
	DisableControlerTopmost, // 阻止受控端软件窗口总在最前
	DisableRemoteShutdown,	 // 阻止受控端软件关机重启
	DisableRemoteRun,		 // 阻止受控端软件远程执行命令
	DisableCloseProgram,	 // 阻止受控端软件关闭自身窗口
};
enum efswinshow {
	None,				// 不执行操作
	Windowed,			// 置为窗口化
	HideWindow,			// 隐藏窗口
	PauseControler,		// 冻结控制软件
	KillControler,		// 关闭控制软件
};
extern DWORD TargetPID;						  // 学生端进程ID
extern bool EnableModifyVideoStream;		  // 启用修改监控画面
extern bool Paused;							  // 暂停学生端进程
extern bool OnlyKillControler;				  // 只关闭受控端软件
extern bool IsModifinghKey;					  // 快捷键修改状态
extern bool DisableRemoteControl;			  // 阻止受控端软件控制本机
extern bool DisableBlockInput;				  // 阻止受控端软件锁定键鼠输入
extern bool DisableControlerTopmost;		  // 阻止受控端软件窗口总在最前
extern bool DisableRemoteShutdown;			  // 阻止受控端软件关机重启
extern bool DisableRemoteRun;				  // 阻止受控端软件远程执行命令
extern bool DisableCloseProgram;			  // 阻止受控端软件关闭自身窗口
extern fcpsmode FilterCheckedProcesses;		  // 进程过滤模式 0：显示所有进程 1：只显示下列进程 2：只隐藏下列进程 3：隐藏所有进程
extern std::string VideoSrc;				  // 视频文件的目录
extern efswinshow OnFullScreenWindowShow;		  // 当检测到全屏窗口时，执行的操作
extern HWND FullScreenWindow;				  // 全屏窗口句柄
extern HWND hWnd;							  // 自身窗口句柄
extern HHOOK hHook;							  // 键盘监视Hook句柄（用于隐藏/显示的快捷键）
extern ThreadTimer AllowtopRunner;			  // 窗口总在最前线程
extern ThreadTimer EscapeCtrlRunner;		  // 脱离控制循环线程
extern CustomhKey HidehKey;					  // 隐藏快捷键
extern CustomhKey ShowhKey;					  // 显示快捷键
extern bool UseDifferenthKey;				  // 使用不同快捷键
extern bool DontCapture;					  // 阻止窗口被捕获
extern bool AllowTop;						  // 窗口总在最前
extern int Lasterr;							  // 错误信息
extern bool bDecoderAllExist;				  // 解码库可用状态
extern std::vector<UINT> SelectedIP;		  // 选择的IP地址
extern WORD DestPort;							  // 端口号
extern std::vector<std::wstring> ServiceList;
extern std::vector<std::wstring> ProcessList;
// =============== 全局功能 ===============

extern bool ResumeSettings();
extern DWORD StopControlerService();
extern void CloseControlWindow();
extern BOOL EnumWindowsProc(HWND hWnd);
extern void WindowOnTop();
extern bool Init();
extern void UnInit();

extern void OnControlerWindowShow(HWND hWnd, HANDLE hProcess);

// =============== 基本设置 ===============

extern bool SetFeatureofControler(FeatureType type, bool val);
extern bool SetFeatureofControler(FeatureType type, DWORD val);

extern bool SetOnFullScreenWindowShow(efswinshow val);
extern bool SetFilterCheckedProcessesMode(fcpsmode val);
extern bool SetPauseControler(bool val);

extern bool SetDontCapture(bool val);
extern bool SetSelfAllowTop(bool val);
extern bool SetTargetPID(DWORD val);

extern bool StartBySystem(const wchar_t* ProcessName = nullptr);

// =============== 修改画面相关 ===============
// 共享内存帧的行距（字节）。
// 修改画面功能用 24bpp DIB 承载共享内存里的画面，DIB 扫描行按 4 字节对齐；
// Hook 侧同样用 CreateDIBSection 映射这块缓冲，GDI 会按同一规则取行，
// 所以“行距 = (宽 * 3 + 3) & ~3”是两端共同的约定，必须只有一处实现。
// ShareMain::Stride 只作记录，读取时一律用本函数重算，避免用到过期值。
inline int ShareFrameStride(int width) {
	return (width * 3 + 3) & ~3;
}
struct Video {
	bool loaded = false;
};
extern Video* VideoInfo;
extern FFPlayer player;
extern FFPlayer::Options opt;
extern std::atomic<uint64_t> frameSeq;
extern bool SetEnableModifyVideoStream(bool val);
extern bool SetModifyVideoStreamVideoTogglePause(bool state);
extern void DestroyModifyVideoStreamVideo();
extern void OnModifyVideoStreamVideoFrame(const FFPlayer::VideoFrame& f, int64_t pts);
extern bool SetModifyVideoStreamVideoFromFile(const std::string& src);
extern bool SetModifyVideoStreamVideoFromFile(const std::wstring& src);
extern const std::string GetFFmpegError();
extern const std::wstring GetFFmpegErrorW();
extern bool SetModifyVideoStreamFromFile(const std::string& src, RECT rc = { 0 }, RECT cutrc = { 0 }, int type = 2);
extern bool SetModifyVideoStreamFromhWnd(HWND hWnd, RECT rc, RECT cutrc, int type);
extern bool SetModifyVideoStreamFromBitmap(HBITMAP hBitmap, RECT rc, RECT cutrc, int type);
extern bool ReLoadModifyVideoStreamTargetSize(DWORD Size = 0);
// 注入类功能

extern bool StartInjectControler();
extern bool EndInjectControler();
extern bool CleanInjectControler();
extern bool InitDC();
extern void UnInitDC();
extern bool InitBitmap();
extern void UnInitBitmap();
extern bool CustomRemoteCallRefush(int type, UINT_PTR arg1 = NULL, UINT_PTR arg2 = NULL, void** ret = nullptr);
extern bool CustomRemoteCallInit(DWORD* ret);
extern bool CustomRemoteCallUnInit(void** ret);
extern DWORD PushFiltedProcess(const std::wstring& name);
extern std::wstring GetFiltedProcess(DWORD index);
extern bool SetFiltedProcess(DWORD index, const std::wstring& name);
extern bool RemoveFiltedProcess(DWORD index);
extern void RemoveAllFiltedProcess();
extern DWORD GetFiltedProcessCount();
extern void* pFuncInit;
extern void* pFuncUnInit;
extern void* pFuncRefush;
extern ::Shm Shm;
extern Shmv ShmView;
extern HDC hVideoFrameDC;
extern HBITMAP hVideoFrame;
extern HGDIOBJ hOldGdiobject;
extern HMODULE hRemoteDll;
extern bool Injected;
extern ShareMain* pShareProps;
extern void* bits;
extern HANDLE hControler;
// 网络功能
// 端点由 Main::InitSocket() 建立，具体职责见 main/NetWork.cpp 顶部的分层说明。
// Port 是发送目标端口，由 BindPort() 写入；本机绑定端口目前固定为 63216
// （与抓包一致，本地端口/目标端口应拆开配置，见 Core/README.md 第 6 条）。

extern CustomDatagram* Socket;
extern bool IsInitedSocket;
namespace Mythware {
extern BYTE Channel; // 频道
enum Magic {
	OONC = 0x434E4F4F,
	NANC = 0x434E414E,
	WACA = 0x41434157,
	KACA = 0x4143414B,
	TRMC = 0x434D5254,
	TRNT = 0x544E5254,
	SRNT = 0x544E5253,
	LPNT = 0x544E504C,
	LANT = 0x544E414C,
	DENT = 0x544E4544,
	ANNO = 0x4F4E4E41,
	LOGI = 0x49474F4C,
	MESS = 0x5353454D,
	COMD = 0x434F4D44,
	SHCO = 0x4F434853,
	TKPC = 0x43504B54,
	HHRF = 0x46524848,
	HJRF = 0x46524A48,
	HMRF = 0x46524D48,
};

enum MESScmdid {
	status = 0x0,
	chat = 0x800,
	BlackScreen = 0x20,
	SendRemoteMessage = 0x1,
};
struct MESSPayloadBlackscreenBase {
	UINT32 total_size;
	MESScmdid msg_type = BlackScreen;
	UINT32 start_flag;
	BOOL   lock_input;
	UINT32 timer_flag;
	UINT32 timeout;
	BOOL   has_text;
	UINT32 text_color;
	UINT32 field_5;
};
struct MESSPayloadBlackscreenText {
	MESSPayloadBlackscreenBase Base;
	WCHAR  text_utf16[832] = { 0 };
};
struct MESSPayloadBlackscreenNoText {
	MESSPayloadBlackscreenBase Base;
	BYTE   pad[3] = { 0xA0,0x05,0x20 };
};
struct MESSPayloadMessage {
	UINT32 total_size;
	MESScmdid msg_type;
	UINT32 category;
	UINT32 field_1;
	WCHAR  text_utf16[416] = { 0 };
};
// MESS 信封头（16 字节）。MESS 的 payload 长度随消息不同（聊天 848、解锁 13），
// 所以头单独定义，由 NetWork.cpp 按“头 + payload”组装。
struct MESSPackHeader {
	Magic magic = MESS;
	DWORD sender_id = 1;
	DWORD rcpt_count = 1;
	DWORD dest_ip;              // 网络字节序的 目标学生 IP（IPv4）
};
// 聊天报文（= MESSPackHeader + MESSPayloadMessage，864 字节）
struct MESSPack {
	MESSPackHeader     header;
	MESSPayloadMessage Payload;     // 正文在 Payload.text_utf16，不要在别处重复定义
};
// 关闭黑屏 / 解锁键鼠（MESS，msg_type 0x20）。字段取自 Core/temp/test.py 的
// _do_unlock()：payload 13 字节 = total_size 13 / msg_type 0x20 /
// start_flag 0x90000000（停止标志，清除 0x20 位）/ 1 字节 0x01。
// 注意：COMD case 6 的 lock_input=0 不是解锁（学生端反编译已确认），只能走这个停止包。
#pragma pack(push, 1)   // 13 字节是奇数，必须按 1 字节对齐才能与线上字节一致
struct MESSPayloadBlackscreenStop {
	UINT32 total_size = 13;
	MESScmdid msg_type = BlackScreen;
	UINT32 start_flag = 0x90000000;
	BYTE   tail = 0x01;         // 含义未确认（可能是被 total_size 截断的 lock_input 首字节）
};
#pragma pack(pop)
static_assert(sizeof(MESSPackHeader) == 16, "MESS 头必须是 16 字节");
static_assert(sizeof(MESSPack) == 864, "MESS 聊天报文必须是 864 字节");
static_assert(offsetof(MESSPack, Payload) == 16, "MESSPack::Payload 偏移必须为 16");
static_assert(sizeof(MESSPayloadBlackscreenStop) == 13, "解锁 payload 必须是 13 字节（抓包）");

enum COMDcmdID {
	CloseWindow  = 0x02,
	LockInput    = 0x06,    // 原 BlockInput：与 Win32 的 BlockInput() 重名，已改名
	OpenProgram  = 0x0F,
	KillProgram  = 0x12,
	Reboot       = 0x13,
	ShutDown     = 0x14,
	ExitStud     = 0x15,
	OpenUrl      = 0x18,
	Force        = 0x10000000,
};
// ============================ COMD 命令事务 ============================
// 信封布局逐字节取自真实抓包（Core/temp/packdata.txt 当前是聊天包）：
//   教师端 192.168.3.2:63216 → 学生端 192.168.3.85:4705，UDP 载荷 954 字节，
//   内容为聊天正文 "11111"（category 0x800）。
//   关机包抓包（教师端 → 192.168.3.133:4705，UDP 载荷 582 字节，强制关机 +
//   15 秒倒计时 + 提示文本）已换成聊天包，原始字节留在
//   Temp/comdparse/captured_shutdown.inc 供回归比对。
// 同一信封也出现在 Core/temp/test.py 的 build_command_transaction() / build_dmoc()
// 里（后者断言 len(packet) == len(payload) + 41），IDA 数据库里对应的类是
// CCommandTransaction（构造参数为 _GUID*，即报文里的会话 GUID）。
//
// 线上字节（所有多字节字段都是小端；两个抓包的偏移完全一致）：
//   +0x000 magic         "DMOC"（0x434F4D44）
//   +0x004 version       0x00010000
//   +0x008 size          guid 之后的字节数 = payload_size + 13    关机 0x22A / 聊天 0x39E
//   +0x00C guid          16 字节会话 GUID，按内存字节序原样发出
//   +0x01C protocol      常量 20000（0x4E20）                      两个抓包都是 0x4E20
//   +0x020 src_ip        发送端 IPv4，网络字节序的原始 4 字节        两个抓包都是 C0 A8 03 02
//   +0x024 payload_size  payload 字节数                            关机 0x21D / 聊天 0x391
//   +0x028 payload       按 category 区分（见下面的 COMDPack*Payload）
//   末尾 1 字节          固定 0x00
#pragma pack(push, 1)
struct COMDPackHeader {
	Magic magic   = COMD;         // +0x000
	DWORD version = 0x00010000;   // +0x004
	DWORD size;                   // +0x008 = guid 之后的字节数
	GUID  guid;                   // +0x00C 会话 GUID
	DWORD protocol = 20000;       // +0x01C 常量：抓包与 test.py 两处构造器一致，含义未确认
	DWORD src_ip;                 // +0x020 网络字节序（原始 4 字节，不是主机序数值）
	DWORD payload_size;           // +0x024
};

// ---- COMD payload 公共前缀（12 字节：total_size / category / flags）----
// 两个真实抓包（关机包、聊天包）都表明 payload 以自身长度开头，随后是类别与 flags；
// 第 4 个字段起由 category 决定：0x200（应用命令）是 cmdId，0x800（聊天）是字符数。
struct COMDPackPayloadPrefix {
	DWORD total_size;             // +0x00 整个 payload 的字节数（含本前缀）
	DWORD category;               // +0x04 0x200 = 应用命令，0x800 = 聊天
	DWORD flags;                  // +0x08 两个抓包都是 0；含义未确认
};

// 关机 / 重启（category 0x200，cmdId 0x13 / 0x14）。抓包 541 字节：
//   前缀 12 + cmdId 4 + delay/field_14/field_18 12 + 文本 512 + 1 字节。
struct COMDPackShutdownPayload {
	COMDPackPayloadPrefix Base;   // +0x000
	DWORD cmdId;                  // +0x00C COMDcmdID，可与 Force 或运算
	DWORD delay;                  // +0x010 倒计时秒数（抓包 15）
	DWORD field_14;               // +0x014 抓包 1（该样本同时带提示文本）；含义未确认
	DWORD field_18;               // +0x018 抓包 0；含义未确认
	WCHAR text_utf16[256];        // +0x01C UTF-16LE 提示文本 + '\0' + 0 填充
	BYTE  pad;                    // +0x21C 抓包恒 0（541 比 12+4+12+512 多出 1 字节）
};

// 聊天（category 0x800）。抓包 913 字节：
//   total_size 913 / category 0x800 / flags 0 / 字符数 5 / "11111" / 0 填充 / 1 字节。
// 注意第 4 个字段是字符数而不是命令号：抓包里 "11111" 对应 5（不含结尾 '\0'）。
struct COMDPackChatPayload {
	COMDPackPayloadPrefix Base;   // +0x000
	DWORD text_len;               // +0x00C UTF-16 字符数，不含结尾 '\0'
	WCHAR text_utf16[448];        // +0x010 UTF-16LE 正文 + '\0' + 0 填充（896 字节）
	BYTE  pad;                    // +0x390 抓包恒 0（913 = 16 + 896 + 1）
};

// 打开网页 / 文件（category 0x200，cmdId 0x18，学生端 ShellExecuteW(0, "open", url)）。
// 字段顺序取自 Core/temp/test.py 的 send_open_url()（sub_44A490 case 0x18）：
//   category, flags, cmdId, 0, URL(UTF-16LE + '\0'), 尾部 4 字节 0。
// 与抓包对齐后补上了 total_size 前缀；文本容量是本实现取值——协议按 total_size
// 读取，不依赖固定容量。
struct COMDPackUrlPayload {
	COMDPackPayloadPrefix Base;   // +0x000
	DWORD cmdId;                  // +0x00C = OpenUrl
	DWORD reserved;               // +0x010 test.py 写 0
	WCHAR url_utf16[512];         // +0x014 网址，或学生机上的文件路径
	BYTE  tail_pad[4];            // +0x414 test.py 固定追加的尾部 4 字节 0
};

// 远程运行程序（category 0x200，cmdId 0x0F，sub_44A490 case 0x0F → sub_432CB0）。
// 字段顺序取自 test.py 的 send_run_program()：fallback, path[256 wchar],
// args[160 wchar], show。
struct COMDPackProgramPayload {
	COMDPackPayloadPrefix Base;   // +0x000
	DWORD cmdId;                  // +0x00C = OpenProgram
	BOOL  fallback;               // +0x010 1 = 启动失败时在系统目录按同名程序重试一次
	WCHAR path_utf16[256];        // +0x014 学生机上的绝对路径（512 字节）
	WCHAR args_utf16[160];        // +0x214 命令行参数（320 字节）
	DWORD show;                   // +0x354 0 正常 / 1 最小化 / 2 最大化
	BYTE  tail_pad[4];            // +0x358 尾部 4 字节 0
};

// 锁定键鼠 / 黑屏（category 0x200，cmdId 0x06，sub_44A490 case 6）。
// 字段顺序取自 test.py 的 _send_comd_blackscreen_lock()：
//   lock_input, timer_flag, timeout, has_text, 8 字节 0。
struct COMDPackLockInputPayload {
	COMDPackPayloadPrefix Base;   // +0x000
	DWORD cmdId;                  // +0x00C = BlockInput
	BOOL  lock_input;             // +0x010 1 = 锁定键鼠
	BOOL  timer_flag;             // +0x014 1 = 禁用学生端本地定时器（由教师端负责超时解锁）
	DWORD timeout;                // +0x018 超时秒数
	DWORD has_text;               // +0x01C test.py 写 0
	BYTE  pad[8];                 // +0x020
};

// 整条 COMD 报文（= 关机抓包的 UDP 载荷，582 字节）。直接按字节发出。
// 其它 payload（聊天 / URL / 程序 / 锁定键鼠）长度不同，由 NetWork.cpp 按
// “头 40 + payload + 1 字节尾”组装。
struct COMDPack {
	COMDPackHeader          header;    // +0x000 40 字节
	COMDPackShutdownPayload payload;   // +0x028 541 字节
	BYTE                    tail = 0;  // +0x245 固定 0x00
};
#pragma pack(pop)

static_assert(sizeof(COMDPackHeader) == 40, "COMD 头必须是 40 字节（抓包 +0x000..+0x027）");
static_assert(offsetof(COMDPackHeader, guid) == 0x0C, "guid 偏移必须为 0x0C");
static_assert(offsetof(COMDPackHeader, protocol) == 0x1C, "protocol 偏移必须为 0x1C");
static_assert(offsetof(COMDPackHeader, src_ip) == 0x20, "src_ip 偏移必须为 0x20");
static_assert(offsetof(COMDPackHeader, payload_size) == 0x24, "payload_size 偏移必须为 0x24");

static_assert(sizeof(COMDPackPayloadPrefix) == 12, "COMD payload 前缀必须是 12 字节");
static_assert(offsetof(COMDPackPayloadPrefix, category) == 0x04, "category 偏移必须为 0x04");
static_assert(offsetof(COMDPackPayloadPrefix, flags) == 0x08, "flags 偏移必须为 0x08");

static_assert(sizeof(COMDPackShutdownPayload) == 541, "关机 payload 必须是 541 字节（抓包 +0x028..+0x244）");
static_assert(offsetof(COMDPackShutdownPayload, delay) == 0x10, "delay 偏移必须为 0x10");
static_assert(offsetof(COMDPackShutdownPayload, text_utf16) == 0x1C, "文本偏移必须为 0x1C");

static_assert(sizeof(COMDPackChatPayload) == 913, "聊天 payload 必须是 913 字节（抓包 +0x028..+0x3B8）");
static_assert(offsetof(COMDPackChatPayload, text_len) == 0x0C, "text_len 偏移必须为 0x0C");
static_assert(offsetof(COMDPackChatPayload, text_utf16) == 0x10, "聊天正文偏移必须为 0x10");

static_assert(sizeof(COMDPackUrlPayload) == 1048, "打开 URL 的 payload 必须是 1048 字节");
static_assert(offsetof(COMDPackUrlPayload, url_utf16) == 0x14, "url 偏移必须为 0x14");

static_assert(sizeof(COMDPackProgramPayload) == 860, "运行程序的 payload 必须是 860 字节");
static_assert(offsetof(COMDPackProgramPayload, path_utf16) == 0x14, "path 偏移必须为 0x14");
static_assert(offsetof(COMDPackProgramPayload, args_utf16) == 0x214, "args 偏移必须为 0x214");
static_assert(offsetof(COMDPackProgramPayload, show) == 0x354, "show 偏移必须为 0x354");

static_assert(sizeof(COMDPackLockInputPayload) == 40, "锁定键鼠的 payload 必须是 40 字节");
static_assert(offsetof(COMDPackLockInputPayload, lock_input) == 0x10, "lock_input 偏移必须为 0x10");

static_assert(sizeof(COMDPack) == 582, "整条 COMD 关机报文必须是 582 字节（= 关机抓包 UDP 载荷）");
// 报文总长 = 40（头）+ payload + 1（尾），每种都必须还能塞进一个 UDP 报文。
static_assert(sizeof(COMDPackHeader) + sizeof(COMDPackChatPayload) + 1 <= 1472,
	"聊天 COMD 报文不能超过 UDP 载荷上限（1472）");
static_assert(sizeof(COMDPackHeader) + sizeof(COMDPackUrlPayload) + 1 <= 1472,
	"URL COMD 报文不能超过 UDP 载荷上限（1472）");
static_assert(sizeof(COMDPackHeader) + sizeof(COMDPackProgramPayload) + 1 <= 1472,
	"程序 COMD 报文不能超过 UDP 载荷上限（1472）");

};
// ---- UDP 端点 ----
// InitSocket: 创建 / 绑定 Port / 启动监听线程；幂等；失败时 Socket 保持 nullptr。
// UnInitSocket: 停止并释放端点（不调用 WSACleanup，理由见 main/NetWork.cpp）。
// BindPort: 设置本地端口；运行中按新端口重建，失败回滚原端口。
// SendUDPData: 同步发送一段数据到最近一次 SetDest 的目标，返回值即真实结果。
// SendCOMDPack: 发送一条 COMD 命令事务（COMDPack，582 字节）到 ipaddr:Port；
//   type 是 COMDcmdID（可自带 Force 位），Content 是可选的提示文本。
// SendCOMDChat: 发送 COMD 聊天报文（category 0x800，payload 913 字节，抓包尺寸）。
// SendCOMDOpenUrl: 打开网页/文件（cmdId 0x18）。SendCOMDOpenProgram: 远程运行程序（cmdId 0x0F）。
// SendCOMDLockInput: 锁定键鼠/黑屏（COMD cmdId 0x06 = COMDcmdID::LockInput，单播到 Port）。
// SendRemoteBlackscreen: 黑屏的 MESS 启动包（msg_type 0x20，start_flag 0x80000000，
//   39 字节 payload），发到频道会话组播端点。学生端的“黑屏窗口 + bit 0x20”只由这条路径设置，
//   键鼠锁定由 COMD case 6 负责，两者要配合使用（见 Core/temp/README.md）。
// SendRemoteUnlockBlackscreen: 关闭黑屏并解除键鼠锁（msg_type 0x20，
//   start_flag 0x90000000 停止包，13 字节 payload），同样发到频道组播端点。
// SendRemoteChat: 发送 Mythware 聊天报文到 ipaddr:Port；
//   ipaddr 与 nbase::InetStringToNumber() 一致（数值形式的 IPv4，不是网络字节序），
//   正文上限为 MESSPayloadMessage::text_utf16 容量 - 1（超长直接返回 false，不截断）。
// SendRemoteShutdown: 关机/重启；在 type 上补 Force 位后转 SendCOMDPack（与抓包一致）。
extern bool InitSocket();
extern void UnInitSocket();
// 频道 1..32；写入 Mythware::Channel。越界返回 false（不改动当前值）。
extern bool SetChannel(DWORD Val);
// 频道对应的会话组播端点（公式取自 Core/temp/test.py 的 get_session_endpoint）：
//   地址 225.2.{channel+1}.1，端口 5000 + channel * 512。
// 黑屏 / 解锁这类 MESS 会话报文发到这里；channel 越界返回 false。
extern bool GetChannelEndpoint(BYTE channel, UINT32* mcastIp, WORD* port);
extern bool BindPort(WORD port);
extern bool SendUDPData(const BYTE* pData, size_t Datasize);
// 关机/重启
extern bool SendRemoteShutdown(UINT32 ipaddr, DWORD type, std::wstring Content, DWORD delay = 0);
// 远程消息（教师端）
extern bool SendCOMDChat(UINT32 ipaddr, std::wstring Content);
// 远程打开URL
extern bool SendCOMDOpenUrl(UINT32 ipaddr, std::wstring Url);
// 远程命令
extern bool SendCOMDOpenProgram(UINT32 ipaddr, std::wstring Path, std::wstring Args,
	DWORD Show = 0, BOOL Fallback = 1);
// 远程黑屏
extern bool SendCOMDLockInput(UINT32 ipaddr, bool LockInput, bool TimerFlag, DWORD Timeout);
// 远程消息
extern bool SendRemoteChat(UINT32 ipaddr, std::wstring Content);
extern bool SendRemoteBlackscreen(UINT32 ipaddr, BOOL LockInput, DWORD Timeout = 10);
extern bool SendRemoteUnlockBlackscreen(UINT32 ipaddr);
extern bool SendRemoteShutdown(UINT32 ipaddr, DWORD type);
}
void CALLBACK TimerEvent_Key(HWND hWnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime);
LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam);
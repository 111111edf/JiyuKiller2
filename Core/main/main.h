#pragma once
#pragma warning( disable : 4995 )
#include <windows.h>
#include <gdiplus.h>
#include <atomic>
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
using namespace nbase;
using SharedMemory = win32::SharedMemory;
using SharedMemoryView = SharedMemory::MappedViewOf<PBYTE>;

namespace Main {
enum class FeatureType {
	DisableRemoteControl,
	DisableBlockInput,
	DisableControlerTopmost,
	DisableRemoteShutdown,
	DisableRemoteRun,
	DisableCloseProgram,
	DisableCheckProcesses,
};
// 进程ID
extern DWORD TargetPID;
// 启用修改监控画面
extern bool EnableModifyVideoStream;
// 启用暂停
extern bool Paused;
// 只关闭受控端软件
extern bool OnlyKillControler;
// 快捷键被修改
extern bool IsModifinghKey;

// 阻止受控端软件控制本机
extern bool DisableRemoteControl;
// 阻止受控端软件锁定键鼠输入
extern bool DisableBlockInput;
// 阻止受控端软件窗口总在最前
extern bool DisableControlerTopmost;
// 阻止受控端软件关机重启
extern bool DisableRemoteShutdown;
// 阻止受控端软件远程执行命令
extern bool DisableRemoteRun;
// 阻止受控端软件关闭自身窗口
extern bool DisableCloseProgram;
// 阻止受控端软件查看进程
extern bool DisableCheckProcesses;
// 视频文件的目录
extern std::string VideoSrc;
// 当检测到全屏窗口时，执行的操作
extern DWORD OnFullScreenWindowShow;
// 全屏窗口句柄
extern HWND FullScreenWindow;
// 自身窗口句柄
extern HWND hWnd;
// 键盘监视Hook句柄
extern HHOOK hHook;
// 窗口总在最前线程
extern ThreadTimer AllowtopRunner;
// 脱离控制循环线程
extern ThreadTimer EscapeCtrlRunner;
// 隐藏快捷键
extern CustomhKey HidehKey;
// 显示快捷键
extern CustomhKey ShowhKey;
// 使用不同快捷键
extern bool UseDifferenthKey;
// 阻止窗口被捕获
extern bool DontCapture;
// 窗口总在最前
extern bool AllowTop;

extern int Lasterr;

extern bool bAllExist;
// 选择的IP地址
extern std::vector<UINT> SelectedIP;
// 端口号
extern WORD Port;
// =============== 服务列表 ===============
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

extern bool SetOnFullScreenWindowShow(DWORD val);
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
extern bool CustomRemoteCallRefush(int type = 0, int32_t arg1 = 0, int32_t arg2 = 0, void** ret = nullptr);
extern bool CustomRemoteCallInit(DWORD* ret);
extern bool CustomRemoteCallUnInit(void** ret);
extern void* pFuncInit;
extern void* pFuncUnInit;
extern void* pFuncRefush;
extern SharedMemory Shm;
extern SharedMemoryView ShmView;
extern HDC hVideoFrameDC;
extern HBITMAP hVideoFrame;
extern HGDIOBJ hOldGdiobject;
extern HMODULE hRemoteDll;
extern bool Injected;
extern ShareMain* pShareProps;
extern void* bits;
extern HANDLE hControler;
// 网络功能
enum EnumMythwaremess {
	BlackScreen = 0x20,
	SendRemoteMessage = 0x1,
};
enum MythwareMagic {
	MESS = 0x5353454D,

};
struct Payload_Mythware {
	UINT32 total_size;
	UINT32 payload_type;
	UINT32 reserved;
	UINT32 wchar_count;
	WCHAR  text_utf16[448];
};
struct SendChat_Mythware {
	MythwareMagic magic = MESS; // MESS
	DWORD version;
	DWORD count;
	DWORD dest_ip;              // 网络字节序的 目标学生 IP（IPv4）
	Payload_Mythware Payload;
};
}
void CALLBACK TimerEvent_Key(HWND hWnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime);
LRESULT CALLBACK KeyboardProc(int nCode, WPARAM wParam, LPARAM lParam);
#pragma once
#include <mutex>
#include <Windows.h>
#define iconst inline const
inline PCWCH SHMNAME    = L"Global\\ShareData";
inline PCWCH CRASHEVENT = L"Global\\ControlerCrashEvent";
iconst int   SHMSIZE    = 0x4000000;

#define 特征码_广播窗口化 "83 C4 24 C2 0C 00 39 3B 8B 11 8B 42 18 74 ?? 6A ?? FF D0"

#define libTDDesk2_sub_100157C0_call1 "74 ?? C7 44 24 18 ?? ?? ?? ?? FF D5 8B D8 68 ?? ?? ?? ?? 8D 4C 24 ?? 6A 00 51 C7 44 24 58 00 00 00 00 E8 ?? ?? ?? ?? 8D 54 24 ?? 52 E8 ?? ?? ?? ??"
#define libTDDesk2_sub_100157C0_call2 "BF 01 00 00 00 89 7C 24 ?? FF D5 01 7C 24 ?? EB ?? 83 7C 24 ?? 00 75 ?? FF D5 2B C3 3B 86 ?? ?? ?? ?? 76 ?? 8B CE E8 ?? ?? ?? ?? 8D 54 24 ?? 52 8B F8 E8 ?? ?? ?? ??"
/***********************DLL注入**************************/
#define MAGIC 0x12345678

#define REFLUSHALLOWWINDOW     0
#define UPDATEMODIFYVIDEORECT  1

#define PUSHFILTERPROCESS      2
#define GETFILTERPROCESS       3
#define SETFILTERPROCESS       4
#define REMOVEFILTERPROCESS    5
#define GETFILTERPROCESSCOUNT  6

// FilterCheckedProcesses 的枚举值
#define FC_SHOWALL			  0
#define FC_SHOWLIST			  1
#define FC_HIDELIST			  2
#define FC_HIDEALL			  3
enum ControlerType : char { // 控制端类型
	Unkonwn,
	Mythware,
	Red_Spider,
	other
};
enum class VideoStreamType : char { // 修改的画面为视频时，视频的类型
	Color,
	Local,
	Internet,
	Window
};
enum class ImageFormat : char { // 修改的画面为视频时，输出图像类型
	UNKNOWN = -1,
	JPEG,
	PNG,
	BMP,
	YUV420,
	RGB24,
	RGBA32,
	H264_NAL
};
enum fcpsmode : char {
	ShowAll,	 // 显示所有的进程
	ShowList,	 // 显示部分的进程
	HideList,	 // 隐藏部分的进程
	HideAll,	 // 隐藏所有的进程
};
struct RemoteArg {
	int type;
	UINT_PTR arg1;
	UINT_PTR arg2;
};
struct ShareMain {
	ShareMain();
	DWORD           magic = MAGIC;
	DWORD           pid;                           // 控制端进程ID
	volatile LONG   generation;
	volatile LONG   Stride;
	ControlerType   type;                          // 控制端类型
	bool            EnableModifyVideoStream;       // 启用修改视频流
	VideoStreamType VideoStreamType;               //   修改后的视频流数据类型
	ImageFormat     format;                        //   数据格式
	WORD            Width;                         //   修改后的视频流数据宽度
	WORD            Height;                        //   修改后的视频流数据高度
	UINT_PTR        dataSize;                      //   图像数据字节数（不含头部）
	bool            DisableControlerWindowTopmost; // 启用阻止置顶
	bool            AllowWindowed;                 // 启用全屏窗口取消全屏
	bool            DisableBlockInput;             // 阻止被锁定
	bool            DisableRemoteControl;          // 阻止被控制
	bool            DisableRemoteRun;              // 阻止执行命令
	bool            DisableRemoteShutdown;         // 阻止远程关机
	bool            DisableCloseProgram;           // 阻止关闭控制端
	fcpsmode        FilterCheckedProcesses;        // 进程过滤模式
};

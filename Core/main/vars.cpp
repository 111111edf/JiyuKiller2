#include "Core/main/main.h"
#include "Base/win32/win_util.h"
using namespace nbase;
namespace Main {
DWORD					TargetPID				  =	0;
bool					EnableModifyVideoStream	  =	false;
bool					Paused					  =	false;
bool					OnlyKillControler		  =	false;
bool					IsModifinghKey			  =	false;
bool					DisableRemoteControl	  =	false;
bool					DisableBlockInput		  =	false;
bool					DisableControlerTopmost	  =	false;
bool					DisableRemoteShutdown	  =	false;
bool					DisableRemoteRun		  =	false;
bool					DisableCloseProgram		  =	false;
fcpsmode				FilterCheckedProcesses	  = fcpsmode::ShowAll;
std::string				VideoSrc;
efswinshow				OnFullScreenWindowShow	  = efswinshow::None;
HWND					FullScreenWindow		  =	NULL;
HWND					hWnd					  =	NULL;
HHOOK					hHook					  =	NULL;
ThreadTimer				AllowtopRunner			  = ThreadTimer(WindowOnTop);
ThreadTimer				EscapeCtrlRunner		  = ThreadTimer(CloseControlWindow);
CustomhKey				HidehKey;
CustomhKey				ShowhKey;
bool					UseDifferenthKey		  =	false;
bool					DontCapture				  =	false;
bool					AllowTop				  =	false;
int						Lasterr					  =	CORE_SUCCESS;
bool					bDecoderAllExist		  =	false;
std::vector<UINT>		SelectedIP;
WORD					DestPort				  =	0;
FFPlayer				player;
FFPlayer::Options		opt;
std::atomic<uint64_t>	frameSeq{ 0 };
void*					pFuncInit				  =	nullptr;
void*					pFuncUnInit				  =	nullptr;
void*					pFuncRefush				  =	nullptr;
::Shm					Shm;
Shmv					ShmView;
HDC						hVideoFrameDC			  =	NULL;
HBITMAP					hVideoFrame				  =	NULL;
HGDIOBJ					hOldGdiobject			  =	NULL;
HMODULE					hRemoteDll				  =	NULL;
bool					Injected				  =	false;
ShareMain*				pShareProps				  =	nullptr;
void*					bits					  =	nullptr;
HANDLE					hControler				  =	NULL;
Video*					VideoInfo				  =	nullptr;
CustomDatagram*			Socket					  = nullptr;
bool					IsInitedSocket			  = false;
namespace Mythware {
BYTE Channel = 1;   // 默认频道 1（与界面里频道输入框的默认值一致）





}
std::vector<std::wstring> ServiceList = {
	L"TDFileFilter",
	L"TDNetFilter"
};
std::vector<std::wstring> ProcessList = {
	L"MasterHelper.exe",
	L"ProcHelper64.exe",
	L"GATESRV.exe"
};

}

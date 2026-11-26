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
bool					DisableCheckProcesses	  =	false;
std::string				VideoSrc;
DWORD					OnFullScreenWindowShow	  =	0;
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
bool					bAllExist				  =	false;
std::vector<UINT>		SelectedIP;
WORD					Port					  =	0;
FFPlayer				player;
FFPlayer::Options		opt;
std::atomic<uint64_t>	frameSeq{ 0 };
void*					pFuncInit				  =	nullptr;
void*					pFuncUnInit				  =	nullptr;
void*					pFuncRefush				  =	nullptr;
SharedMemory			Shm;
SharedMemoryView		ShmView;
HDC						hVideoFrameDC			  =	NULL;
HBITMAP					hVideoFrame				  =	NULL;
HGDIOBJ					hOldGdiobject			  =	NULL;
HMODULE					hRemoteDll				  =	NULL;
bool					Injected				  =	false;
ShareMain*				pShareProps				  =	nullptr;
void*					bits					  =	nullptr;
HANDLE					hControler				  =	NULL;
Video*					VideoInfo				  =	nullptr;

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

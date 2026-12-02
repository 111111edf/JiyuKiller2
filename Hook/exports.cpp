#include "pch.h"
#include "Hooks.h"
#include "Public/ShareMemory.h"
#include "libInjecter/libInjecter.h"
using namespace RemoteMemory;
extern "C" {
ULONG_PTR __stdcall Refush(RemoteArg* Arg) {
	switch (Arg->type) {
		case REFLUSHALLOWWINDOW: {
			if (!pSharememoryData) return FALSE;
			return LocalWriteMemory(Mythware_only::Pattern_wFulScrWindowed_Address, &pSharememoryData->AllowWindowed, 1);
		}
		case UPDATEMODIFYVIDEORECT: {
			Mythware_only::SetUpdateRectsToFull();
			return InithBitmapVideoFrame();
		}
		case PUSHFILTERPROCESS: {
			if (!Arg->arg1) return FALSE;
			return PushFilterProcessName((LPCWSTR)Arg->arg1);
		}
		case GETFILTERPROCESS: {
			return (ULONG_PTR)GetFilterProcessName(Arg->arg1);
		}
		case REMOVEFILTERPROCESS: {
			return (ULONG_PTR)GetFilterProcessName(Arg->arg1);
		}
	}
	return FALSE;
}
DWORD __stdcall Init() {
	bool ret = Load();
	if (!ret && Lasterror == 0)
		Lasterror == -1;
	return ret ? 0 : Lasterror;
}
BOOL __stdcall UnInit() {
	UnLoad();
	return TRUE;
}
} // extern "C"
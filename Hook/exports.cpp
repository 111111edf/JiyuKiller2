#include "pch.h"
#include "Hooks.h"
#include "Public/ShareMemory.h"
#include "libInjecter/libInjecter.h"
#define EXPORT __declspec(dllexport)
using namespace RemoteMemory;
EXPORT BOOL __stdcall Refush(RemoteArg* Arg) {
	switch (Arg->type) {
		case 0: {
			if (!pSharememoryData) return FALSE;
			return LocalWriteMemory(Mythware_only::Pattern_wFulScrWindowed_Address, &pSharememoryData->AllowWindowed, 1);
		}
		case 1: {
			switch (Arg->arg1) {
				case 0: {
					Mythware_only::SetUpdateRectsToFull();
					return InithBitmapVideoFrame();
				}
			}
		}
	}
	return FALSE;
}
EXPORT DWORD __stdcall Init() {
	return Load() ? 0 : Lasterror;
}
EXPORT BOOL __stdcall UnInit() {
	UnLoad();
	return TRUE;
}
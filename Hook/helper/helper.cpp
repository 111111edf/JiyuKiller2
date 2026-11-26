#include "pch.h"
#include "Hooks.h"
#include <DbgHelp.h>
#include <Psapi.h>
#include <helper.h>
#include <strsafe.h>
#include <intrin.h>
#include "Public/ShareMemory.h"
#include "libInjecter/RemoteMem/remotememoryIO.h"
#include "Base/win32/display_util.h"
using namespace nbase;
namespace Mythware_only {
bool GetDispDXGIOutSize(DWORD* w, DWORD* h) {
    if (!w || !h) return false;
    if (win32::GetScreenSizeByDC(w, h)) return true;
    if (win32::GetScreenSizeByEnum(w, h)) return true;
    if (win32::GetScreenSizeByEnum2(w, h)) return true;
    return *w > 0 && *h > 0;
}
DWORD FillDispDXGIFullRefresh(UpdateRects* update, DWORD w, DWORD h) {
    if (!update || w == 0 || h == 0) return 0;
    SetRect(&update->rects[0], 0, 0, w, h);
    update->count = 1;
    return 1;
}
bool SetUpdateRectsToFull() {
    if (!UpdateRect) return false;
    DWORD w = 0, h = 0;
    if (!Mythware_only::GetDispDXGIOutSize(&w, &h)) return false;
    FillDispDXGIFullRefresh(UpdateRect, w, h);
    return true;
}
}
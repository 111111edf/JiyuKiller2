#pragma once
#include "apidefines.h"
namespace Mythware_only {
bool GetDispDXGIOutSize(DWORD* w, DWORD* h);
DWORD FillDispDXGIFullRefresh(UpdateRects* update, DWORD w, DWORD h);
bool SetUpdateRectsToFull();
}
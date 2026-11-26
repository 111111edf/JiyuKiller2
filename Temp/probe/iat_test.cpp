// Verify the FindIAT / SetIATValue contract used by Hook.dll:
//   FindIAT  -> returns the address of the IAT slot (not the resolved function)
//   patching that slot makes the hook effective, and the previous value restores it
#include <windows.h>
#include <stdio.h>

static int __stdcall FakeGetSystemMetrics(int idx) { return 4242 + idx; }
static int __stdcall FakeGetDeviceCaps(HDC dc, int idx) { return 5555 + idx; }

// same iteration logic as Hook/helper/helper.cpp FindIAT
static void** FindIatSlot(HMODULE mod, const char* dll, const char* fn) {
    BYTE* base = (BYTE*)mod;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
    IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.Size) return nullptr;
    IMAGE_IMPORT_DESCRIPTOR* imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress);
    for (; imp->Name; ++imp) {
        if (_stricmp((char*)(base + imp->Name), dll) != 0) continue;
        if (!imp->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA* oft = (IMAGE_THUNK_DATA*)(base + imp->OriginalFirstThunk);
        IMAGE_THUNK_DATA* ft = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
        for (; oft->u1.Ordinal || ft->u1.Ordinal; ++oft, ++ft) {
            if (oft->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            IMAGE_IMPORT_BY_NAME* ibn = (IMAGE_IMPORT_BY_NAME*)(base + oft->u1.AddressOfData);
            if (!ibn || _stricmp((char*)ibn->Name, fn) != 0) continue;
            return (void**)&ft->u1.Function;
        }
    }
    return nullptr;
}

static bool WritePtr(void** slot, void* value) {
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    *slot = value;
    DWORD tmp = 0;
    VirtualProtect(slot, sizeof(void*), old, &tmp);
    return true;
}

int main() {
    HMODULE self = GetModuleHandleW(NULL);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    HMODULE gdi32 = GetModuleHandleW(L"gdi32.dll");
    void* apiSm = (void*)GetProcAddress(user32, "GetSystemMetrics");
    void* apiDc = (void*)GetProcAddress(gdi32, "GetDeviceCaps");

    void** slotSm = FindIatSlot(self, "USER32.dll", "GetSystemMetrics");
    void** slotDc = FindIatSlot(self, "GDI32.dll", "GetDeviceCaps");
    printf("slotSm=%p apiSm=%p slotLooksRight=%d\n", (void*)slotSm, apiSm, slotSm && *slotSm == apiSm);
    printf("slotDc=%p apiDc=%p slotLooksRight=%d\n", (void*)slotDc, apiDc, slotDc && *slotDc == apiDc);
    if (!slotSm || !slotDc) return 1;

    int before = GetSystemMetrics(0);
    void* prevSm = *slotSm;
    WritePtr(slotSm, (void*)&FakeGetSystemMetrics);
    int hooked = GetSystemMetrics(0);
    WritePtr(slotSm, prevSm);
    int restored = GetSystemMetrics(0);
    printf("SM: before=%d hooked=%d restored=%d\n", before, hooked, restored);

    HDC dc = GetDC(NULL);
    int capsBefore = GetDeviceCaps(dc, 8);
    void* prevDc = *slotDc;
    WritePtr(slotDc, (void*)&FakeGetDeviceCaps);
    int capsHooked = GetDeviceCaps(dc, 8);
    WritePtr(slotDc, prevDc);
    int capsRestored = GetDeviceCaps(dc, 8);
    ReleaseDC(NULL, dc);
    printf("DC: before=%d hooked=%d restored=%d\n", capsBefore, capsHooked, capsRestored);

    bool ok = (slotSm && *slotSm == apiSm) && (slotDc && *slotDc == apiDc) && hooked == 4242 &&
        restored == before && capsHooked == 5563 && capsRestored == capsBefore;
    printf("RESULT: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 2;
}

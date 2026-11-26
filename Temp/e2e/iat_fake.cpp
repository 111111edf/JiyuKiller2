// Isolated check: patch the fake libTDDesk2.dll IAT directly from the test process.
#include <windows.h>
#include <stdio.h>

typedef void(__stdcall* QueryFn)(int*);
static int __stdcall ShimGetSystemMetrics(int idx) { return 777 + idx; }

static void** FindIatSlot(HMODULE mod, const char* dll, const char* fn, void** outSlotValue) {
    BYTE* base = (BYTE*)mod;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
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
            *outSlotValue = (void*)ft->u1.Function;
            return (void**)&ft->u1.Function;
        }
    }
    return nullptr;
}

int wmain() {
    HMODULE fake = LoadLibraryW(L"F:\\proj\\JK2\\Temp\\e2e\\libTDDesk2.dll");
    if (!fake) { printf("load fake failed %lu\n", GetLastError()); return 1; }
    QueryFn q = (QueryFn)GetProcAddress(fake, "QueryScreen");
    void* slotValue = nullptr;
    void** slot = FindIatSlot(fake, "USER32.dll", "GetSystemMetrics", &slotValue);
    printf("fake=%p slot=%p slotValue=%p (user32=%p)\n", (void*)fake, (void*)slot, slotValue,
        (void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetSystemMetrics"));
    int a[4] = { 0 };
    q(a);
    printf("before: SM=(%d,%d)\n", a[0], a[1]);
    DWORD old = 0;
    VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    *(void**)slot = (void*)&ShimGetSystemMetrics;
    DWORD tmp = 0;
    VirtualProtect(slot, 4, old, &tmp);
    printf("slot now=%p shim=%p\n", *slot, (void*)&ShimGetSystemMetrics);
    q(a);
    printf("after : SM=(%d,%d)  expect (777,778)\n", a[0], a[1]);
    return 0;
}

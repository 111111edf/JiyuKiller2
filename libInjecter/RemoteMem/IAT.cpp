#include "IAT.h"

#include "RemoteMem/remotememoryIO.h"
using namespace RemoteMemory;
IAT FindIAT(HMODULE hMod, LPCSTR pszImportDll, LPCSTR pszFunc) {
    if (!IsImageValid(hMod)) return nullptr;
    auto base = (ULONG_PTR)hMod;
    auto nt = GetNTHeader(hMod);
    if (!IsImageNTValid(nt)) return nullptr;
    auto& impDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!impDir.Size) return nullptr;
    auto imp = (PIMAGE_IMPORT_DESCRIPTOR)(base + impDir.VirtualAddress);
    for (; imp->Name; ++imp) {
        LPCSTR dllName = (LPCSTR)(base + imp->Name);
        if (_stricmp(dllName, pszImportDll) != 0) continue;
        // 只有存在 OriginalFirstThunk 时才能按名字匹配（FirstThunk 在加载后已是解析后的地址）
        if (!imp->OriginalFirstThunk) continue;
        auto oft = (PIMAGE_THUNK_DATA)(base + imp->OriginalFirstThunk);
        auto ft = (PIMAGE_THUNK_DATA)(base + imp->FirstThunk);
        for (; oft->u1.Ordinal || ft->u1.Ordinal; ++oft, ++ft) {
            if (oft->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            auto ibn = (PIMAGE_IMPORT_BY_NAME)(base + oft->u1.AddressOfData);
            if (!ibn || _stricmp((LPCSTR)ibn->Name, pszFunc) != 0) continue;
            // 返回 IAT 槽位地址（供 SetIATValue/GetIATValue 读写），而不是槽位里已解析的函数地址
            return (IAT)ft;
        }
    }
    return nullptr;
}
void* SetIATValue(IAT Dest, void* pNew) {
    void* pOrig = GetIATValue(Dest);
    // pNew 是"要写入槽位的指针值"，必须传它的地址作为缓冲区，否则会把目标函数开头的机器码写进 IAT
    if (!pOrig || !LocalWriteMemory(Dest, &pNew, sizeof(pNew))) return nullptr;
    return pOrig;
}
void* GetIATValue(IAT Dest) {
    void* p = nullptr;
    if (!LocalReadMemory(Dest, &p, sizeof(p))) return nullptr;
    return p;
}

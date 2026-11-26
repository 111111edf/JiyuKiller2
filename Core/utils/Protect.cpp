#include "Core/utils/Protect.h"
std::string GetSMBIOSstring(const BYTE* stringArea, int index) {
    if (index == 0) return "";
    const char* p = (const char*)stringArea;
    int curIdx = 1;
    while (*p) {
        if (curIdx == index) {
            return std::string(p);
        }
        // 跳过一个字符串
        while (*p) p++;
        p++;
        curIdx++;
    }
    return "";
}

bool GetHypervisorVendor(char vendor[13]) {
    int cpuInfo[4] = { 0 };
    // 先检查 CPUID 最大基本叶
    __cpuid(cpuInfo, 0);
    int maxLeaf = cpuInfo[0];
    if (maxLeaf < 0x40000000)
        return false;               // 不支持 Hypervisor 信息叶

    __cpuid(cpuInfo, 0x40000000);
    // 签名位于 ebx, ecx, edx
    memcpy(vendor, &cpuInfo[1], 4);   // ebx
    memcpy(vendor + 4, &cpuInfo[2], 4);   // ecx
    memcpy(vendor + 8, &cpuInfo[3], 4);   // edx
    vendor[12] = '\0';
    return true;
}

bool IsVMware() {
    char vendor[13];
    if (!GetHypervisorVendor(vendor))
        return false;
    return strcmp(vendor, "VMwareVMware") == 0;
}

bool IsVirtualBox() {
    char vendor[13];
    if (!GetHypervisorVendor(vendor))
        return false;
    return strcmp(vendor, "VBoxVBoxVBox") == 0;
}

bool IsVMwareByPCIDevice() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Enum\\PCI",
        0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return false;

    DWORD index = 0;
    wchar_t subKeyName[256];
    DWORD size = 256;
    bool found = false;

    while (RegEnumKeyExW(hKey, index++, subKeyName, &size, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
        // VMware 设备的 Vendor ID 通常是 0x15AD
        if (wcsstr(subKeyName, L"VEN_15AD")) {
            found = true;
            break;
        }
        // VirtualBox 设备的 Vendor ID 通常是 0x80EE
        if (wcsstr(subKeyName, L"VEN_80EE")) {
            found = true;
            break;
        }
        size = 256;
    }
    RegCloseKey(hKey);
    return found;
}

bool IsVMwareByProcess() {
    HANDLE hSnapsHover = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapsHover == INVALID_HANDLE_VALUE) return false;

    PROCESSENTRY32W pe = { sizeof(pe) };
    bool found = false;
    if (Process32FirstW(hSnapsHover, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"vmtoolsd.exe") == 0 ||
                _wcsicmp(pe.szExeFile, L"vmwaretray.exe") == 0) {
                found = true;
                break;
            }
            if (_wcsicmp(pe.szExeFile, L"vboxtray.exe") == 0 ||
                _wcsicmp(pe.szExeFile, L"VBoxService.exe") == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(hSnapsHover, &pe));
    }
    CloseHandle(hSnapsHover);
    return found;
}

bool IsVMBySMBIOSDirect() {
    // 获取 SMBIOS 表
    DWORD size = GetSystemFirmwareTable('RSMB', 0, NULL, 0);
    if (size == 0) return false;

    std::vector<BYTE> buffer(size);
    if (GetSystemFirmwareTable('RSMB', 0, buffer.data(), size) != size)
        return false;

    BYTE* p = buffer.data();
    BYTE* end = p + size;

    while (p + 4 <= end) {
        BYTE type = p[0];
        BYTE length = p[1];
        if (length < 4 || p + length > end) break;

        // 我们只关心类型 1 (System Information)
        if (type == 1) {
            // SMBIOS 类型 1 的结构：
            // Offset 0x04: Manufacturer (BYTE, std::string index)
            // Offset 0x05: Product Name (BYTE, std::string index)
            // ...其他字段
            BYTE manufacturerIdx = p[0x04];
            BYTE productIdx = p[0x05];

            // 字符串区域从 struct 末尾开始
            const BYTE* stringArea = p + length;
            std::string manufacturer = GetSMBIOSstring(stringArea, manufacturerIdx);
            std::string product = GetSMBIOSstring(stringArea, productIdx);

            // 检查虚拟机特征
            if (manufacturer.find("VMware") != std::string::npos ||
                manufacturer.find("VirtualBox") != std::string::npos ||
                manufacturer.find("innotek") != std::string::npos ||
                product.find("VMware") != std::string::npos ||
                product.find("VirtualBox") != std::string::npos) {
                return true;
            }
            break;  // 类型1只有一个，找到即可退出
        }
        // 跳到下一个结构体：当前长度 + 字符串区域（以双空结尾）
        p += length;
        // 跳过字符串区域
        while (p < end && (*p != 0 || *(p + 1) != 0)) p++;
        p += 2;  // 越过双空
    }
    return false;
}

bool IsVM(int type) {
    int ret = -10;
    ret += IsVMware();
    ret += IsVirtualBox();
    ret += IsVMwareByPCIDevice();
    ret += IsVMwareByProcess();
    ret += IsVMBySMBIOSDirect();
    bool ret1 = type == 114514;
    ret += true;
    ret += ret1;
    return !(abs(ret) == 8 && !(abs(ret) == ret)) && type == 114514;
}
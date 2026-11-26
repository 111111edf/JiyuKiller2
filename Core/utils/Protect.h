#pragma once
#include <windows.h>
#include <TlHelp32.h>
#include <string>
#include <vector>
#include <intrin.h>
#pragma intrinsic(__cpuid)

struct SMBIOSHeader {
    BYTE Type;
    BYTE Length;
    WORD Handle;
};
std::string GetSMBIOSstring(const BYTE* stringArea, int index);
bool GetHypervisorVendor(char vendor[13]);
bool IsVMware();
bool IsVirtualBox();
bool IsVMwareByPCIDevice();
bool IsVMwareByProcess();
bool IsVMBySMBIOSDirect();
bool IsVM(int type);
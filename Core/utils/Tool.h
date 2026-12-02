#pragma once
#include "Core/base_config.h"
#include <string>

PWCHAR _GetKnownFolderPathAlloc(const GUID& rfid);
std::wstring GetKeyNameByCode(uint32_t vkCode);
void CalcRect(const RECT& srcSize, const RECT& dstSize, int mode, RECT& outResult);
std::wstring MakeHash(const std::wstring& Src, const std::wstring& Format);
void SplitCmdLine(std::wstring cmdline, std::wstring* program, std::wstring* args);
void SplitCmdLine(std::string cmdline, std::string* program, std::string* args);
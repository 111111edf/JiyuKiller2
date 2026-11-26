#pragma once
#include "Core/base_config.h"
#include <string>

PWCHAR _GetKnownFolderPathAlloc(const GUID& rfid);

// 字符串替换已下沉到 Base 层：需要 C 字符串形态的替换时用
// nbase::C_StringReplaceAll（见 Base/util/string_util.h），本文件不再提供。
std::wstring GetKeyNameByCode(uint32_t vkCode);
ULONG64 GetCurrentTimeUs();
void CalcRect(const RECT& srcSize, const RECT& dstSize, int mode, RECT& outResult);
std::wstring MakeHash(const std::wstring& Src, const std::wstring& Format);
std::wstring NormalizePath(const std::wstring& path);

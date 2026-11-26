#pragma once
#include "Windows.h"
#define GetNTHeader(i) ((PIMAGE_NT_HEADERS)((BYTE*)(i) + ((PIMAGE_DOS_HEADER)(i))->e_lfanew))
#define IsImageValid(i) ((i) != NULL && ((PIMAGE_DOS_HEADER)(i))->e_magic == IMAGE_DOS_SIGNATURE)
#define IsImageNTValid(nt) ((nt) != NULL && (nt)->Signature == IMAGE_NT_SIGNATURE)
#define DECLARE_IAT(n) typedef struct _##n##_{char 占位;} *n

DECLARE_IAT(IAT);
IAT FindIAT(HMODULE hMod, LPCSTR pszImportDll, LPCSTR pszFunc);
void* SetIATValue(IAT Dest, void* pNew);
void* GetIATValue(IAT Dest);

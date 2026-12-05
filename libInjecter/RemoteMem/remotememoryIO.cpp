#include "build/stdafx.h"
#include "RemoteMemoryIO.h"
#if defined(OS_WIN)
#include <Psapi.h>
#include "Base/file/file_util.h"
#include "Base/win32/platform_string_util.h"
using namespace nbase;
namespace RemoteMemory {
template <typename T>
void emit_value(std::vector<BYTE>& code, T v) {
	using U = std::make_unsigned_t<T>;
	U u = static_cast<U>(v);
	for (size_t i = 0; i < sizeof(T); ++i) {
		code.push_back(static_cast<BYTE>((u >> (i * 8)) & 0xFF));
	}
}
void emit_dword(std::vector<BYTE>& code, DWORD v) {
	emit_value(code, v);
}
#ifdef _WIN64
std::vector<BYTE> MakeStub64(
	const PBYTE argfmt, DWORD argc,
	size_t funcOff, size_t argsOff, size_t fpargsOff, size_t retvalOff) {
	std::vector<BYTE> code;
	auto emit = [&](std::initializer_list<BYTE> bytes) {
		code.insert(code.end(), bytes.begin(), bytes.end());
	};

	// 保存非易失寄存器 RBX，用它跨 call 保存 ctx 指针。
	// 原实现用 R10（易失）——call 之后 R10 可能被目标函数破坏，
	// 导致写 retval 写到错误地址（与 32 位版本使用 ESI 的行为不一致）。
	emit({ 0x53 });              // push rbx
	emit({ 0x48, 0x89, 0xCB });  // mov rbx, rcx

	size_t nstack = argc > 4 ? argc - 4 : 0;
	size_t alloc = 0x20 + nstack * 8;
	// push rbx 后 RSP % 16 == 0，需要 alloc % 16 == 0 才能保证 call 时 16 字节对齐
	if ((alloc & 0xF) != 0) alloc += 8;

	if (alloc <= 0x7F) {
		emit({ 0x48, 0x83, 0xEC, (BYTE)alloc });
	}
	else {
		emit({ 0x48, 0x81, 0xEC });
		emit_dword(code, (DWORD)alloc);
	}

	// 前 4 个参数：float 用 XMM，int/ptr 用 GP，位置决定寄存器编号
	for (DWORD i = 0; i < argc && i < 4; ++i) {
		if (argfmt[i] == 'd') {
			size_t off = fpargsOff + i * 8;
			// F2 0F 10 /r  → movsd xmmN, [rbx+disp32]
			// modrm: mod=10, reg=xmmN, rm=011 (rbx)  →  0x83 | (i<<3)
			BYTE modrm = (BYTE)(0x83 | (i << 3));
			emit({ 0xF2, 0x0F, 0x10, modrm });
			emit_dword(code, (DWORD)off);
		}
		else {
			size_t off = argsOff + i * 8;
			switch (i) {
				case 0: emit({ 0x48, 0x8B, 0x8B }); break;  // mov rcx, [rbx+disp32]
				case 1: emit({ 0x48, 0x8B, 0x93 }); break;  // mov rdx, [rbx+disp32]
				case 2: emit({ 0x4C, 0x8B, 0x83 }); break;  // mov r8,  [rbx+disp32]
				case 3: emit({ 0x4C, 0x8B, 0x8B }); break;  // mov r9,  [rbx+disp32]
			}
			emit_dword(code, (DWORD)off);
		}
	}

	// 第 5 个及以后：拷贝到 shadow space (0x20) 之后
	for (DWORD i = 4; i < argc; ++i) {
		size_t stackDisp = 32 + (i - 4) * 8;
		size_t srcOff = (argfmt[i] == 'd')
			? fpargsOff + i * 8
			: argsOff + i * 8;

		emit({ 0x48, 0x8B, 0x83 });        // mov rax, [rbx+srcOff]
		emit_dword(code, (DWORD)srcOff);
		emit({ 0x48, 0x89, 0x84, 0x24 });  // mov [rsp+stackDisp], rax
		emit_dword(code, (DWORD)stackDisp);
	}

	emit({ 0x48, 0x8B, 0x83 });  // mov rax, [rbx+funcOff]
	emit_dword(code, (DWORD)funcOff);
	emit({ 0xFF, 0xD0 });        // call rax

	emit({ 0x48, 0x89, 0x83 });  // mov [rbx+retvalOff], rax  ← 现在是安全的
	emit_dword(code, (DWORD)retvalOff);

	if (alloc <= 0x7F) {
		emit({ 0x48, 0x83, 0xC4, (BYTE)alloc });
	}
	else {
		emit({ 0x48, 0x81, 0xC4 });
		emit_dword(code, (DWORD)alloc);
	}

	emit({ 0x5B });  // pop rbx
	emit({ 0xC3 });  // ret
	return code;
}
#else
std::vector<BYTE> MakeStub32(
	const PBYTE argfmt,
	DWORD argc,
	size_t funcOff,
	size_t argsOff,
	size_t fpargsOff,
	size_t retvalOff) {
	std::vector<BYTE> code;
	auto emit = [&](std::initializer_list<BYTE> bytes) {
		code.insert(code.end(), bytes.begin(), bytes.end());
	};

	// push ebp; mov ebp, esp; push ebx; push esi; push edi
	emit({ 0x55, 0x89, 0xE5, 0x53, 0x56, 0x57 });
	// mov ebx, esp
	emit({ 0x89, 0xE3 });
	// mov esi, [ebp+8]
	emit({ 0x8B, 0x75, 0x08 });

	// 从右到左压栈
	for (int i = (int)argc - 1; i >= 0; --i) {
		if (argfmt[i] == 'd') {
			// double: 高 4 字节，低 4 字节
			size_t off = fpargsOff + i * 8;
			// mov eax, [esi+off]
			emit({ 0x8B, 0x86 });
			emit_dword(code, off);
			// mov edx, [esi+off+4]
			emit({ 0x8B, 0x96 });
			emit_dword(code, off + 4);
			// push edx; push eax
			emit({ 0x52, 0x50 });
		}
		else {
			// int/pointer
			size_t off = argsOff + i * 4;
			// mov eax, [esi+off]
			emit({ 0x8B, 0x86 });
			emit_dword(code, off);
			// push eax
			emit({ 0x50 });
		}
	}

	// mov eax, [esi+funcOff]
	emit({ 0x8B, 0x86 });
	emit_dword(code, funcOff);
	// RemoteCall eax
	emit({ 0xFF, 0xD0 });

	// mov esp, ebx
	emit({ 0x89, 0xDC });

	// mov [esi+retvalOff], eax
	emit({ 0x89, 0x86 });
	emit_dword(code, retvalOff);

	// pop edi; pop esi; pop ebx; pop ebp; ret 4
	emit({ 0x5F, 0x5E, 0x5B, 0x5D, 0xC2, 0x04, 0x00 });
	return code;
}
#endif // _WIN64
BASE_EXPORT bool LocalWriteMemory(void* lpAddress, const void* lpBuffer, SIZE_T dwSize, DWORD type) {
	if (!lpAddress || !lpBuffer || dwSize == 0) return false;
	DWORD dwOldProtect = 0;
	if (!VirtualProtect(lpAddress, dwSize, type, &dwOldProtect)) return false;
	memcpy(lpAddress, lpBuffer, dwSize);
	DWORD dwTemp = 0;
	VirtualProtect(lpAddress, dwSize, dwOldProtect, &dwTemp);
	return true;
}
BASE_EXPORT bool LocalReadMemory(void* lpAddress, void* lpBuffer, SIZE_T dwSize) {
	if (lpAddress == NULL || lpBuffer == NULL || dwSize == 0) return false;
	DWORD dwOldProtect = 0;
	if (!VirtualProtect(lpAddress, dwSize, PAGE_READWRITE, &dwOldProtect)) return false;
	memcpy(lpBuffer, lpAddress, dwSize);
	DWORD dwTemp = 0;
	VirtualProtect(lpAddress, dwSize, dwOldProtect, &dwTemp);
	return true;
}
BASE_EXPORT REMOTE HMODULE IsDllLoadedAtRemote(HANDLE hProcess, const std::wstring& dllName) {
	if (!hProcess || dllName.empty()) return NULL;

	std::wstring target = dllName;
	const std::wstring suffix = L".dll";
	if (target.length() < suffix.length() ||
		_wcsicmp(target.c_str() + target.length() - suffix.length(), suffix.c_str()) != 0)
		target += suffix;

	DWORD cbNeeded = 0;
	EnumProcessModulesEx(hProcess, NULL, 0, &cbNeeded, LIST_MODULES_ALL);
	if (cbNeeded == 0) return NULL;

	std::vector<HMODULE> modules(cbNeeded / sizeof(HMODULE));
	if (!EnumProcessModulesEx(hProcess, modules.data(), cbNeeded, &cbNeeded, LIST_MODULES_ALL)) return NULL;

	DWORD count = cbNeeded / sizeof(HMODULE);
	for (DWORD i = 0; i < count; ++i) {
		WCHAR szModName[MAX_PATH] = { 0 };
		if (!GetModuleBaseNameW(hProcess, modules[i], szModName, MAX_PATH)) continue;
		if (_wcsicmp(szModName, target.c_str()) == 0) return modules[i];
	}
	return NULL;
}
BASE_EXPORT bool RemoteLoadLibrary(HANDLE hProcess, bool wait, const std::wstring& szdllpath, void** ret) {
	if (!IS_HANDLE_VALID(hProcess)) return NULL;
	std::wstring szDLLname = L"";
	FilePathApartFileName(szdllpath, szDLLname);
	HMODULE hRemoteDLL = IsDllLoadedAtRemote(hProcess, szDLLname);
	if (!hRemoteDLL) 
		if (!RemoteCall(hProcess, wait, LoadLibraryW, (void**)&hRemoteDLL, (PBYTE)"w", 1, szdllpath.c_str()))
			return false;
	if (ret) *ret = hRemoteDLL;
	return true;
}
BASE_EXPORT bool RemoteLoadLibrary(HANDLE hProcess, bool wait, const std::string& szdllpath, void** ret) {
	std::wstring szdllpathw;
	if (!win32::MBCSToUnicode(szdllpath, szdllpathw)) return false;
	return RemoteLoadLibrary(hProcess, wait, szdllpathw, ret);
}
BASE_EXPORT bool RemoteFreeLibrary(HANDLE hProcess, bool wait, HMODULE REMOTE hRemoteDLL) {
	if (!IS_HANDLE_VALID(hProcess)) return false;
	BOOL bRet = NULL;
	if (!RemoteCall(hProcess, wait, FreeLibrary, (void**)&bRet, (PBYTE)"p", 1, hRemoteDLL)) return false;
	return bRet == TRUE;
}
BASE_EXPORT bool RemoteGetModuleAddress(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, void** ret) {
	if (!IS_HANDLE_VALID(hProcess)) return false;
	void* result = nullptr;
	if (Modulename.empty() ||
		!RemoteCall(hProcess, wait, GetModuleHandleW, &result, (const PBYTE)"w", 1, Modulename.c_str()) ||
		!result) return false;
	if (ret) *ret = ret;
	return true;
}
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::string& REMOTE Funcname, void** ret) {
	if (!IS_HANDLE_VALID(hProcess) || !lpModule || Funcname.empty()) return false;
	void* result = nullptr;
#ifdef _WIN64
	if (!RemoteCall(hProcess, true, GetProcAddress, &result, (const PBYTE)"ls", 2, lpModule, Funcname.c_str()) ||
		!result) return false;
#else
	if (!RemoteCall(hProcess, true, GetProcAddress, &result, (const PBYTE)"is", 2, lpModule, Funcname.c_str()) ||
		!result) return false;
#endif // _WIN64
	if (ret) *ret = result;
	return true;
}
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret) {
	if (!IS_HANDLE_VALID(hProcess)) return false;
	void* DestModule = nullptr;
	if (!RemoteGetModuleAddress(hProcess, wait, Modulename, &DestModule) || !DestModule) return false;
	return RemoteGetProcAddress(hProcess, wait, DestModule, Funcname, ret);
}
BASE_EXPORT bool RemoteGetModuleAddress(HANDLE hProcess, bool wait, const std::string& REMOTE Modulename, void** ret) {
	std::wstring szModulename;
	if (!win32::MBCSToUnicode(Modulename, szModulename)) return false;
	return RemoteGetModuleAddress(hProcess, wait, szModulename, ret);
}
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::wstring& REMOTE Funcname, void** ret) {
	std::string szFuncname;
	if (!win32::UnicodeToMBCS(Funcname, szFuncname)) return false;
	return RemoteGetProcAddress(hProcess, wait, lpModule, szFuncname, ret);
}
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::wstring& REMOTE Funcname, void** ret) {
	std::string szFuncname;
	if (!win32::UnicodeToMBCS(Funcname, szFuncname)) return false;
	return RemoteGetProcAddress(hProcess, wait, Modulename, szFuncname, ret);
}
BASE_EXPORT bool RemoteGetProcAddress(HANDLE hProcess, bool wait, const std::string& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret) {
	std::wstring szModulename;
	if (!win32::MBCSToUnicode(Modulename, szModulename)) return false;
	return RemoteGetProcAddress(hProcess, wait, szModulename, Funcname, ret);
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, void* REMOTE lpFunction, void* arg, DWORD* ret, bool wait) {
	HANDLE hThread = CreateRemoteThread(hProcess, NULL, 0, (LPTHREAD_START_ROUTINE)lpFunction, arg, 0, NULL);
	if (!hThread) return false;
	if (wait)
		if (WaitForSingleObject(hThread, INFINITE); ret)
			GetExitCodeThread(hThread, ret);
	else if (ret) *ret = NULL;
	CloseHandle(hThread);
	return true;
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpFunction, void** ret, const PBYTE argfmt, DWORD argc, va_list args) {
	if (!IS_HANDLE_VALID(hProcess)) return false;
	if (!lpFunction) return false;
	if (argc && (!argfmt || argfmt[argc] != '\0')) return false;
	std::vector<void*> remoteBlocks;
	auto _free = [&](bool ret) {
		for (void* const& p : remoteBlocks) FreeRemoteMemory(hProcess, p);
		return ret;
	};
	RemoteCallCtx ctx{ 0 };
	ctx.argc = argc;
	ctx.func = lpFunction;
	for (size_t i = 0; i < argc; ++i) {
		switch (argfmt[i]) {
			case 'i': {
				ctx.args[i] = (void*)va_arg(args, int);
				break;
			}
			case 'u': {
				ctx.args[i] = (void*)va_arg(args, unsigned);
				break;
			}
			case 'l': {
				ctx.args[i] = (void*)va_arg(args, long long);
				break;
			}
			case 'p': {
				ctx.args[i] = (void*)va_arg(args, void*);
				break;
			}
			case 'd': {
				ctx.fpargs[i] = va_arg(args, double);
				ctx.fpMask |= ((ULONG_PTR)(1u) << i);
				break;
			}
			case 's': {
				const char* s = va_arg(args, const char*);
				if (!s) {
					ctx.args[i] = 0;
					break;
				}
				void* rs = AllocRemoteMemory(hProcess, s, strlen(s) + 1);
				ctx.args[i] = rs;
				remoteBlocks.push_back(rs);
				break;
			}
			case 'w': {
				PCWCH ws = va_arg(args, const PWCH);
				if (!ws) {
					ctx.args[i] = 0;
					break;
				}
				void* rs = AllocRemoteMemory(hProcess, ws, (wcslen(ws) + 1) * sizeof(wchar_t));
				ctx.args[i] = rs;
				remoteBlocks.push_back(rs);
				break;
			}
			default: {
				return _free(false);
			}
		}
	}
	size_t funcOff = offsetof(RemoteCallCtx, func);
	size_t argsOff = offsetof(RemoteCallCtx, args);
	size_t fpargsOff = offsetof(RemoteCallCtx, fpargs);
	size_t retvalOff = offsetof(RemoteCallCtx, retval);

	std::vector<BYTE> stub;
#ifdef _WIN64
	// 本进程 64 位 -> 目标进程也必须是 64 位
	stub = MakeStub64(argfmt, argc, funcOff, argsOff, fpargsOff, retvalOff);
#else
	// 本进程 32 位 -> 目标进程也必须是 32 位
	stub = MakeStub32(argfmt, argc, funcOff, argsOff, fpargsOff, retvalOff);
#endif
	void* pCtx = AllocRemoteMemory(hProcess, &ctx, sizeof(ctx));
	if (!pCtx) return _free(false);
	remoteBlocks.push_back(pCtx);
	void* pStub = AllocRemoteMemory(hProcess, stub.data(), stub.size());
	remoteBlocks.push_back(pStub);
	WriteProcessMemory(hProcess, pStub, stub.data(), stub.size(), nullptr);
	DWORD old = NULL;
	VirtualProtectEx(hProcess, pStub, stub.size(), PAGE_EXECUTE_READ, &old);
	RemoteCall(hProcess, pStub, pCtx, nullptr, wait);

	void* remoteRet = nullptr;
	ReadProcessMemory(hProcess, (LPCVOID)((ULONG_PTR)pCtx + offsetof(RemoteCallCtx, retval)), &remoteRet, sizeof(remoteRet), nullptr);
	if (ret) *ret = remoteRet;
	return _free(true);
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, va_list args) {
	if (!IS_HANDLE_VALID(hProcess)) return false;
	void* pFunction = nullptr;
	if (!RemoteGetProcAddress(hProcess, wait, lpModule, Funcname, &pFunction) || !pFunction) return false;
	return RemoteCall(hProcess, wait, pFunction, ret, argfmt, argc, args);
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, va_list args) {
	if (!IS_HANDLE_VALID(hProcess)) return false;
	void* pFunction = nullptr;
	if (!RemoteGetProcAddress(hProcess, wait, Modulename, Funcname, &pFunction) || !pFunction) return false;
	return RemoteCall(hProcess, wait, pFunction, ret, argfmt, argc, args);
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpFunction, void** ret, const PBYTE argfmt, DWORD argc, ...) {
	va_create_and_start(args, argc);
	bool result = RemoteCall(hProcess, wait, lpFunction, ret, argfmt, argc, args);
	va_end(args);
	return result;
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...) {
	va_create_and_start(args, argc);
	bool result = RemoteCall(hProcess, wait, lpModule, Funcname, ret, argfmt, argc, args);
	va_end(args);
	return result;
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...) {
	va_create_and_start(args, argc);
	bool result = RemoteCall(hProcess, wait, Modulename, Funcname, ret, argfmt, argc, args);
	va_end(args);
	return result;
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, void* REMOTE lpModule, const std::wstring& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...) {
	std::string szFuncname;
	if (!win32::UnicodeToMBCS(Funcname, szFuncname)) return false;
	va_create_and_start(args, argc);
	bool result = RemoteCall(hProcess, wait, lpModule, szFuncname, ret, argfmt, argc, args);
	va_end(args);
	return result;
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, const std::wstring& REMOTE Modulename, const std::wstring& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...) {
	std::string szFuncname;
	if (!win32::UnicodeToMBCS(Funcname, szFuncname)) return false;
	va_create_and_start(args, argc);
	bool result = RemoteCall(hProcess, wait, Modulename, szFuncname, ret, argfmt, argc, args);
	va_end(args);
	return result;
}
BASE_EXPORT bool RemoteCall(HANDLE hProcess, bool wait, const std::string& REMOTE Modulename, const std::string& REMOTE Funcname, void** ret, const PBYTE argfmt, DWORD argc, ...) {
	std::wstring szModulename;
	if (!win32::MBCSToUnicode(Modulename, szModulename)) return false;
	va_create_and_start(args, argc);
	bool result = RemoteCall(hProcess, wait, szModulename, Funcname, ret, argfmt, argc, args);
	va_end(args);
	return result;
}
BASE_EXPORT void* AllocRemoteMemory(HANDLE hProcess, const void* LOCAL pData, SIZE_T LOCAL size) {
	if (!IS_HANDLE_VALID(hProcess) || !pData) return nullptr;
	void* pRemote = VirtualAllocEx(hProcess, NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!pRemote) return nullptr;
	if (!WriteProcessMemory(hProcess, pRemote, pData, size, NULL)) {
		FreeRemoteMemory(hProcess, pRemote);
		return nullptr;
	}
	return pRemote;
}
BASE_EXPORT void* AllocRemoteMemory(HANDLE hProcess, const ULONG_PTR LOCAL ulData) {
	return AllocRemoteMemory(hProcess, &ulData, sizeof(ulData));
}
BASE_EXPORT void* AllocRemoteMemory(HANDLE hProcess, const std::wstring& LOCAL szData) {
	return AllocRemoteMemory(hProcess, szData.c_str(), (szData.length() + 1) * sizeof(wchar_t));
}
BASE_EXPORT void* AllocRemoteMemory(HANDLE hProcess, const std::string& LOCAL szData) {
	return AllocRemoteMemory(hProcess, szData.c_str(), szData.length() + 1);
}
template <typename chartype>
ULONG_PTR ReadRemoteChunkImpl(HANDLE hProcess, const chartype* pRemote, chartype* pBuffer, SIZE_T nCharCount, ULONG_PTR* pdwLength, bool* pbHitNull) {
	SIZE_T nBytesRead = 0;
	if (!ReadProcessMemory(hProcess, pRemote, pBuffer,
						   nCharCount * sizeof(chartype), &nBytesRead)
		&& nBytesRead == 0)
		return 0;
	SIZE_T nChars = nBytesRead / sizeof(chartype);
	*pbHitNull = false;
	for (SIZE_T i = 0; i < nChars; ++i) {
		if (pBuffer[i] == (chartype)0) { *pbHitNull = true; break; }
		++(*pdwLength);
	}
	return nChars;
}
template <typename chartype>
ULONG_PTR RemoteScanImpl(HANDLE hProcess, const void* REMOTE lpRemote, chartype* LOCAL pWrite, SIZE_T nWriteCap, REMOTE_COPY_RESULT* pdwResult) {
	REMOTE_COPY_RESULT result = RCR_OK;
	auto setResult = [&](REMOTE_COPY_RESULT r) {
		if (pdwResult) *pdwResult = r;
		return r;
	};
	if (!IS_HANDLE_VALID(hProcess)) { setResult(RCR_BAD_HANDLE);  return 0; }
	if (!lpRemote) { setResult(RCR_NULL_REMOTE); return 0; }
	if (pWrite && nWriteCap == 0) { setResult(RCR_NULL_LOCAL);  return 0; }
	ULONG_PTR dwLength = 0; // 已确认字符数（不含终止符）
	const chartype* pRemote = (const chartype*)lpRemote;
	chartype szBuffer[REMOTE_READ_CHUNK / sizeof(chartype)];
	// 本地写指针与剩余容量
	chartype* pW = pWrite;
	SIZE_T nRemain = pWrite ? nWriteCap : 0;   // 含 '\0' 位
	auto writeOne = [&](chartype c) -> bool {
		if (!pW) return true;
		if (nRemain <= 1) return false;        // 必须留出 '\0'
		*pW++ = c;
		--nRemain;
		return true;
	};
	for (;;) {
		bool bHitNull = false;
		SIZE_T nChars = ReadRemoteChunkImpl(hProcess, pRemote, szBuffer,
										REMOTE_READ_CHUNK / sizeof(chartype),
										&dwLength, &bHitNull);
		if (nChars == 0) {
			// 回退逐字符
			chartype ch;
			SIZE_T nOne = 0;
			while (ReadProcessMemory(hProcess, pRemote, &ch,
									 sizeof(chartype), &nOne)
				   && nOne == sizeof(chartype)) {
				if (ch == (chartype)0) {
					if (pW) *pW = (chartype)0;
					setResult(RCR_OK);
					return dwLength;
				}
				if (!writeOne(ch)) {
					if (pW) *pW = (chartype)0;
					setResult(RCR_TRUNCATED);
					return dwLength;
				}
				++dwLength;
				++pRemote;
			}
			if (pW) *pW = (chartype)0;
			setResult(RCR_READ_FAIL);
			return dwLength;
		}

		// 处理本块：逐字符写入 / 检查终止符
		for (SIZE_T i = 0; i < nChars; ++i) {
			chartype c = szBuffer[i];
			if (c == (chartype)0) {
				if (pW) *pW = (chartype)0;
				setResult(RCR_OK);
				return dwLength;
			}
			if (!writeOne(c)) {
				if (pW) *pW = (chartype)0;
				setResult(RCR_TRUNCATED);
				return dwLength;
			}
		}
		pRemote += nChars;
	}
}
BASE_EXPORT ULONG_PTR RemoteStrlen(HANDLE hProcess, void* REMOTE lpremotesz) {
	return RemoteScanImpl<char>(hProcess, lpremotesz, nullptr, 0, nullptr);
}
BASE_EXPORT ULONG_PTR RemotewcStrlen(HANDLE hProcess, void* REMOTE lpremotesz) {
	return RemoteScanImpl<wchar_t>(hProcess, lpremotesz, nullptr, 0, nullptr);
}
BASE_EXPORT ULONG_PTR RemoteStrcpy(HANDLE hProcess, void* REMOTE lpremotesz, LPSTR LOCAL lpsz) {
	if (!lpsz) return 0;
	return RemoteScanImpl<char>(hProcess, lpremotesz, lpsz, (SIZE_T)-1, nullptr);
}
BASE_EXPORT ULONG_PTR RemotewcStrcpy(HANDLE hProcess, void* REMOTE lpremotesz, LPWSTR LOCAL lpsz) {
	if (!lpsz) return 0;
	return RemoteScanImpl<wchar_t>(hProcess, lpremotesz, lpsz, (SIZE_T)-1, nullptr);
}
BASE_EXPORT ULONG_PTR RemoteStrcpySafe(HANDLE hProcess, void* REMOTE lpremotesz, LPSTR LOCAL lpsz, ULONG_PTR dwLocalSize, REMOTE_COPY_RESULT* pdwResult) {
	return RemoteScanImpl<char>(hProcess, lpremotesz, lpsz, (SIZE_T)dwLocalSize, pdwResult);
}
BASE_EXPORT ULONG_PTR RemotewcStrcpySafe(HANDLE hProcess, void* REMOTE lpremotesz, LPWSTR LOCAL lpsz, ULONG_PTR dwLocalSize, REMOTE_COPY_RESULT* pdwResult) {
	return RemoteScanImpl<wchar_t>(hProcess, lpremotesz, lpsz, (SIZE_T)dwLocalSize, pdwResult);
}
BASE_EXPORT bool FreeRemoteMemory(HANDLE hProcess, void* REMOTE lpBlock) {
	if (!lpBlock) return false;
	return VirtualFreeEx(hProcess, lpBlock, 0, MEM_RELEASE) == TRUE;
}
}
#endif // OS_WIN
#include "Core/main/main.h"
#include "Base/win32/process_util.h"
#include "Base/win32/path_util.h"
#include "Base/win32/win_util.h"
#include "libInjecter/libInjecter.h"
#include "logger/LiteLog.hpp"
using namespace nbase;
using namespace RemoteMemory;
namespace Main {
bool StartInjectControler() {
	// 已注入
	if (Injected) return true;
	// 验证进程ID
	if (!win32::IsProcessIDValid(TargetPID)) {
		LOG_ERROR("注入失败：目标进程 PID %lu 无效（进程可能已退出）。", TargetPID);
		return false;
	}
	// 初始化共享内存
	if (!Shm.Create(SHMNAME, sizeof(ShareMain) + SHMSIZE) && !Shm.Open(SHMNAME)) {
		LOG_ERROR("注入失败：无法创建或打开共享内存，原因：%s", win32::GetLastErrorString().c_str());
		return false;
	}
	if (!ShmView.OpenView(&Shm, true)) {
		LOG_ERROR("注入失败：共享内存映射失败，原因：%s", win32::GetLastErrorString().c_str());
		return false;
	}
	ShareMain* props = (ShareMain*)ShmView.get();
	if (!props) {
		LOG_ERROR("注入失败：共享内存映射地址为空");
		return false;
	}
	if (props->magic != MAGIC) {
		props = new(ShmView.get()) ShareMain;
		pShareProps = props;
		pShareProps->magic = MAGIC;
		pShareProps->Width = GetSystemMetrics(SM_CXSCREEN);
		pShareProps->Height = GetSystemMetrics(SM_CYSCREEN);
		pShareProps->Stride = ShareFrameStride(pShareProps->Width);
		LOG_INFO("共享内存首次初始化，屏幕尺寸 %dx%d", pShareProps->Width, pShareProps->Height);
	}
	pShareProps = props;
	if (!InitDC() || !InitBitmap()) {
		LOG_ERROR("位图初始化失败，可能导致功能‘修改受控端软件监控到的画面’不可用");
		CleanInjectControler();
		// 回滚已关闭共享内存、清空 pShareProps，继续注入只会在无效状态下运行
		return false;
	}
	hControler = OpenProcess(PROCESS_ALL_ACCESS, FALSE, TargetPID);
	if (!IS_HANDLE_VALID(hControler)) {
		LOG_ERROR("注入失败：无法打开目标进程 PID %lu，原因：%s", TargetPID, win32::GetLastErrorString().c_str());
		hControler = NULL;
		CleanInjectControler();                 // 回收已建好的共享内存映射与位图
		return false;
	}
	Injected = RemoteMemory::RemoteLoadLibrary(hControler, true, std::wstring(win32::GetCurrentModuleDirectory()) + DLLNAME, (void**)&hRemoteDll);
	
	if (!Injected) {
		LOG_ERROR("注入失败：远程加载 DLL 失败，目标进程 PID %lu，原因：%s", TargetPID, win32::GetLastErrorString().c_str());
		goto _clean;
	}
	if ((!RemoteMemory::RemoteGetProcAddress(hControler, true, hRemoteDll, "Init", (void**)&pFuncInit) || !pFuncInit) ||
		(!RemoteMemory::RemoteGetProcAddress(hControler, true, hRemoteDll, "UnInit", (void**)&pFuncUnInit) || !pFuncUnInit) ||
		(!RemoteMemory::RemoteGetProcAddress(hControler, true, hRemoteDll, "Refush", (void**)&pFuncRefush) || !pFuncRefush)) {
		LOG_ERROR("注入失败：在远程 DLL 中找不到必要的导出函数: Init，UnInit，Refush，目标 PID %lu，原因：%s", TargetPID, win32::GetLastErrorString().c_str());
		goto _clean;
	}
	if (DWORD Init_ret = 0;
		!CustomRemoteCallInit(&Init_ret)) {
		Init_ret == 0 ?
			LOG_ERROR("注入失败：远程调用初始化函数未成功，目标 PID %lu，原因：%s", TargetPID, win32::GetLastErrorString().c_str()) :
			LOG_ERROR("注入失败：远程调用初始化函数过程中出现错误，目标 PID %lu，目标进程错误代码：%lu", TargetPID, Init_ret);
		goto _clean;
	}
	goto _continue;
_clean:
	LOG_WARN("注入未成功，开始回滚清理，目标 PID %lu", TargetPID);
	CleanInjectControler();
	return false;
_continue:
	LOG_INFO("注入成功，目标 PID %lu", TargetPID);
	return Injected;
}
bool EndInjectControler() {
	if (!Injected) return true;
	LOG_INFO("正在结束注入，目标 PID %lu", TargetPID);
	return CleanInjectControler();
}
bool CleanInjectControler() {
	DestroyModifyVideoStreamVideo();
	delete VideoInfo;
	VideoInfo = nullptr;
	Sleep(100);
	const bool was_injected = Injected;
	if (was_injected) {
		void* uninit_ret = nullptr;
		CustomRemoteCallUnInit(&uninit_ret);
	}
	UnInitBitmap();
	UnInitDC();
	ShmView.CloseView();
	Shm.Close();
	pShareProps = nullptr;
	// 注入状态一律复位：即使下面跳过卸载远程 DLL，也不能留下“已注入”的假象
	Injected = false;
	pFuncInit = nullptr;
	pFuncRefush = nullptr;
	pFuncUnInit = nullptr;
	if (!IS_HANDLE_VALID(hControler)) {
		LOG_WARN("清理时发现目标进程句柄无效，跳过卸载远程 DLL");
		return false;
	}
	bool ret = false;
	if (was_injected) {
		ret = RemoteMemory::RemoteFreeLibrary(hControler, true, hRemoteDll);
		if (!ret) LOG_ERROR("远程 DLL 卸载失败，目标进程可能已崩溃，原因：%s", win32::GetLastErrorString().c_str());
	}
	CloseHandle(hControler);
	hControler = NULL;
	hRemoteDll = NULL;
	return ret;
}
bool InitDC() {
	hVideoFrameDC = CreateCompatibleDC(NULL);
	if (!hVideoFrameDC) {
		LOG_ERROR("位图初始化失败：无法创建内存设备上下文，原因：%s", win32::GetLastErrorString().c_str());
		return false;
	}
	return true;
}
void UnInitDC() {
	if (hVideoFrameDC) DeleteDC(hVideoFrameDC);
	hVideoFrameDC = NULL;
	LOG_INFO("位图场景已清理！");
}
bool InitBitmap() {
	if (!hVideoFrameDC || !pShareProps) return false;
	UnInitBitmap();
	BITMAPINFO bmi = { 0 };
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = pShareProps->Width;
	bmi.bmiHeader.biHeight = -static_cast<long>(pShareProps->Height);
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 24;
	bmi.bmiHeader.biCompression = BI_RGB; // 无压缩
	bmi.bmiHeader.biSizeImage = 0; // 对于 BI_RGB 可以设为 0
	bits = nullptr;
	hVideoFrame = CreateDIBSection(hVideoFrameDC, &bmi, DIB_RGB_COLORS, (void**)&bits, Shm.Get(), (sizeof(ShareMain) + 3) & ~3);
	if (!hVideoFrame || !bits) {
		// 失败时 bits 一定为空：必须先退出，不能拿它去 ZeroMemory
		if (hVideoFrame) {
			DeleteObject(hVideoFrame);
			hVideoFrame = nullptr;
		}
		bits = nullptr;
		LOG_ERROR("位图初始化失败：创建 DIB 位图返回空句柄，无法生成视频帧，原因 %s", win32::GetLastErrorString().c_str());
		return false;
	}
	ZeroMemory(bits, (size_t)ShareFrameStride(pShareProps->Width) * pShareProps->Height);
	hOldGdiobject = SelectObject(hVideoFrameDC, hVideoFrame);
	return hOldGdiobject != nullptr;
}
void UnInitBitmap() {
	if (!hVideoFrame) return;
	if (hOldGdiobject && !SelectObject(hVideoFrameDC, hOldGdiobject)) {
		LOG_ERROR("位图清理失败：解绑位图句柄未成功，原因 %s", win32::GetLastErrorString().c_str());
		return;
	}
	if (hVideoFrame) DeleteObject(hVideoFrame);
	hVideoFrame = NULL;
	LOG_INFO("位图对象已清理！");
}
bool CustomRemoteCallRefush(int type, UINT_PTR arg1, UINT_PTR arg2, void** ret) {
	void* result = nullptr;
	RemoteArg Arg{ type, arg1, arg2 };
	void* RemoteStructArg = AllocRemoteMemory(hControler, &Arg, sizeof(Arg));
	if (!RemoteStructArg) {
		LOG_ERROR("在目标进程分配内存失败，原因 %s", win32::GetLastErrorString().c_str());
		return false;
	}
	const bool called = RemoteCall(hControler, true, pFuncRefush, &result, (PBYTE)"p", 1, RemoteStructArg);
	FreeRemoteMemory(hControler, RemoteStructArg);
	if (ret) *ret = result;
	if (!called) {
		LOG_ERROR("远程调用 Refush 失败，原因 %s", win32::GetLastErrorString().c_str());
		return false;
	}
	// 远端 Refush 以 BOOL 表示成功，返回 FALSE 说明目标进程拒绝了本次刷新
	if (!result) {
		LOG_ERROR("远程 Refush 返回失败，目标 PID %lu", TargetPID);
		return false;
	}
	return true;
}
bool CustomRemoteCallInit(DWORD* ret) {
	// 远端返回值为指针宽度，必须用 void* 接收后再截断成 DWORD：
	// 直接把 DWORD* 当 void** 传进去会让 RemoteCall 写满 8 字节，踩坏栈上相邻数据。
	void* result = nullptr;
	const bool called = RemoteCall(hControler, true, pFuncInit, &result, nullptr, 0);
	const DWORD code = static_cast<DWORD>(reinterpret_cast<ULONG_PTR>(result));
	if (ret) *ret = code;
	if (!called) return false;
	// Hook 导出 Init() 的约定：0 表示成功，非 0 为错误码
	return code == 0;
}
bool CustomRemoteCallUnInit(void** ret) {
	void* result = nullptr;
	if (!RemoteCall(hControler, true, pFuncUnInit, &result, nullptr, 0)) return false;
	if (ret) *ret = result;
	return true;
}
DWORD PushFiltedProcess(const std::wstring& name) {
	void* remotename = AllocRemoteMemory(hControler, name);
	if (!remotename) return (DWORD)-1;
	UINT_PTR ret = NULL;
	CustomRemoteCallRefush(PUSHFILTERPROCESS, (UINT_PTR)remotename, NULL, (void**)&ret);
	return ret;
}
std::wstring GetFiltedProcess(DWORD index) {
	UINT_PTR remotesz = NULL;
	CustomRemoteCallRefush(GETFILTERPROCESS, (UINT_PTR)index, NULL, (void**)&remotesz);
	UINT_PTR length = RemotewcStrlen(hControler, (void*)remotesz) + 1;
	if (length == 0) return std::wstring();
	std::wstring szret(length * sizeof(wchar_t), L'\0');
	REMOTE_COPY_RESULT wcscpyret = {};
	RemotewcStrcpySafe(hControler, (void*)remotesz, &szret[0], length, &wcscpyret);
	if (wcscpyret != RCR_OK) return std::wstring();
	return szret;
}
bool SetFiltedProcess(DWORD index, const std::wstring& name) {
	UINT_PTR remotesz = NULL;
	CustomRemoteCallRefush(GETFILTERPROCESS, (UINT_PTR)index, NULL, (void**)&remotesz);
	if (!remotesz) return false;
	if (!FreeRemoteMemory(hControler, (void*)remotesz)) return false;
	void* remotename = AllocRemoteMemory(hControler, name);
	if (!remotename) return (DWORD)-1;
	UINT_PTR ret = NULL;
	CustomRemoteCallRefush(SETFILTERPROCESS, (UINT_PTR)index, (UINT_PTR)remotename, (void**)&ret);
	return ret == TRUE;
}
bool RemoveFiltedProcess(DWORD index) {
	UINT_PTR remotesz = NULL;
	CustomRemoteCallRefush(GETFILTERPROCESS, (UINT_PTR)index, NULL, (void**)&remotesz);
	if (!remotesz) return false;
	if (!FreeRemoteMemory(hControler, (void*)remotesz)) return false;
	UINT_PTR ret = NULL;
	CustomRemoteCallRefush(REMOVEFILTERPROCESS, (UINT_PTR)index, NULL, (void**)&ret);
	return ret == TRUE;
}
void RemoveAllFiltedProcess() {
	size_t count = GetFiltedProcessCount();
	for (size_t i = 0; i < count; ++i)
		RemoveFiltedProcess(i);
}
DWORD GetFiltedProcessCount() {
	ULONG_PTR ret = NULL;
	CustomRemoteCallRefush(GETFILTERPROCESSCOUNT, NULL, NULL, (void**)&ret);
	return ret;
}
}
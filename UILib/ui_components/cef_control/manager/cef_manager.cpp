#include "stdafx.h"
#include "cef_manager.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/base/cef_callback.h"
#include "include/base/cef_bind.h"

#include "Base/win32/win_util.h"

#include "cef_control/app/client_app.h"
#include "cef_control/handler/browser_handler.h"

namespace nim_comp
{

BOOL CefMessageLoopDispatcher::IsIdleMessage(const MSG* pMsg)
{
	switch (pMsg->message)
	{
	case WM_MOUSEMOVE:
	case WM_NCMOUSEMOVE:
	case WM_PAINT:
		return FALSE;
	}

	return TRUE;
}

bool CefMessageLoopDispatcher::Dispatch(const MSG &msg)
{
	static BOOL bDoIdle = TRUE;

	TranslateMessage(&msg);
	DispatchMessage(&msg);

	if (IsIdleMessage(&msg))
	{
		bDoIdle = TRUE;
	}

	while (bDoIdle && !::PeekMessage(const_cast<MSG*>(&msg), NULL, 0, 0, PM_NOREMOVE))
	{
		CefDoMessageLoopWork();
		bDoIdle = FALSE;
	}

	return true;
}

///////////////////////////////////////////////////////////////////////////////////

// 发现一个非常奇葩的bug，离屏渲染+多线程消息循环模式下，在浏览器对象上右击弹出菜单，是无法正常关闭的
// 翻cef源码后发现菜单是用TrackPopupMenu函数创建的，在MSDN资料上查看后发现调用TrackPopupMenu前
// 需要给其父窗口调用SetForegroundWindow。但是在cef源码中没有调用
// 最终翻cef源码后得到的解决方法是在cef的UI线程创建一个窗口，这个窗体的父窗口必须是在主程序UI线程创建的
// 这样操作之后就不会出现菜单无法关闭的bug了，虽然不知道为什么但是bug解决了
void FixContextMenuBug(HWND hwnd)
{
	CreateWindow(L"Static", L"", WS_CHILD, 0, 0, 0, 0, hwnd, NULL, NULL, NULL);
	PostMessage(hwnd, WM_CLOSE, 0, 0);
}

///////////////////////////////////////////////////////////////////////////////////
CefManager::CefManager()
{
	browser_count_ = 0;
	is_enable_offset_render_ = true;
}

CefManager::~CefManager()
{
	ASSERT(map_drag_target_reference_.empty());
}

bool CefManager::CheckCefRuntime() const
{
#if !defined(SUPPORT_CEF)
	return true;
#endif

	// CEF 109 的运行时文件（libcef.dll、chrome_elf.dll、*.pak、icudtl.dat、locales 等）
	// 需要与宿主程序位于同一目录，Windows 加载器会直接从程序目录加载，无需再改写 PATH
	std::wstring module_dir = nbase::win32::GetCurrentModuleDirectory();
	return nbase::FilePathIsExist(module_dir + L"libcef.dll", false);
}

///////////////////////////////////////////////////////////////////////////////////

namespace
{
// 把 Win32 错误码转成 “错误码(系统描述)”
std::wstring DescribeWin32Error(DWORD error)
{
	std::wstring text = nbase::win32::GetLastErrorStringW();
	if (text.empty())
		return std::to_wstring(error);
	return std::to_wstring(error) + L" " + text;
}
}

bool CefManager::CheckCefIpcSupport(std::wstring* error_message) const
{
#if !defined(SUPPORT_CEF)
	return true;
#endif

	// 参数与 Chromium mojo/public/cpp/platform/platform_channel.cc 的 CreateChannel() 保持一致：
	// 1) CreateNamedPipeW 建服务端；2) 同一进程里 CreateFileW 以读写方式打开客户端端。
	// 两步都用 PCHECK，任一失败 libcef 就 int3，所以这里提前复刻一遍。
	wchar_t pipe_name[64] = { 0 };
	swprintf_s(pipe_name, L"\\\\.\\pipe\\mojo.check.%lu.%llu",
		::GetCurrentProcessId(), static_cast<unsigned long long>(::GetTickCount64()));

	HANDLE server = ::CreateNamedPipeW(pipe_name,
		PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
		PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1, 4096, 4096, 5000, nullptr);
	if (server == INVALID_HANDLE_VALUE)
	{
		DWORD error = ::GetLastError();
		if (error_message != nullptr)
			*error_message = L"CreateNamedPipeW 失败（Win32 " + DescribeWin32Error(error) + L"）";
		return false;
	}

	SECURITY_ATTRIBUTES security_attributes = { sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
	HANDLE client = ::CreateFileW(pipe_name, GENERIC_READ | GENERIC_WRITE, 0,
		&security_attributes, OPEN_EXISTING,
		SECURITY_SQOS_PRESENT | SECURITY_ANONYMOUS | FILE_FLAG_OVERLAPPED, nullptr);
	if (client == INVALID_HANDLE_VALUE)
	{
		DWORD error = ::GetLastError();
		::CloseHandle(server);
		if (error_message != nullptr)
			*error_message = L"CreateFileW 打不开命名管道（Win32 " + DescribeWin32Error(error) + L"）";
		return false;
	}

	// 收尾与 Chromium 相同：客户端已连接时 ConnectNamedPipe 返回 FALSE，
	// 且 GetLastError() 必须是 ERROR_PIPE_CONNECTED。
	BOOL connected = ::ConnectNamedPipe(server, nullptr);
	DWORD connect_error = ::GetLastError();
	::CloseHandle(client);
	::CloseHandle(server);

	if (connected || connect_error != ERROR_PIPE_CONNECTED)
	{
		if (error_message != nullptr)
			*error_message = L"ConnectNamedPipe 失败（Win32 " + DescribeWin32Error(connect_error) + L"）";
		return false;
	}

	return true;
}

// Cef的初始化接口
// 当前内核为 CEF 109.1.18（Chromium 109），运行时文件随输出目录部署，
// 初始化前可用 CheckCefRuntime() 检查运行时是否完整。
bool CefManager::Initialize(const std::wstring& app_data_dir, CefSettings &settings, bool is_enable_offset_render /*= true*/)
{
#if !defined(SUPPORT_CEF)
	return true;
#endif
	is_enable_offset_render_ = is_enable_offset_render;

	CefMainArgs main_args(GetModuleHandle(NULL));
	CefRefPtr<ClientApp> app(new ClientApp);
	
	// 如果是在子进程中调用，会堵塞直到子进程退出，并且exit_code返回大于等于0
	// 如果在Browser进程中调用，则立即返回-1
	int exit_code = CefExecuteProcess(main_args, app, nullptr);
	if (exit_code >= 0)
		return false;

	GetCefSetting(app_data_dir, settings);

	bool bRet = CefInitialize(main_args, settings, app, nullptr);
	
	if (is_enable_offset_render_)
	{
		// 该隐藏窗口用于规避 CEF 右键菜单无法关闭的问题，必须保存并在 UnInitialize 里
		// 销毁：旧实现不保存句柄也从不 DestroyWindow，每次初始化都残留一个 WS_POPUP 窗口。
		hidden_message_wnd_ = ::CreateWindow(L"Static", L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
		if (hidden_message_wnd_ != NULL)
			CefPostTask(TID_UI, base::BindOnce(&FixContextMenuBug, hidden_message_wnd_));
	}

	return bRet;
}

void CefManager::UnInitialize()
{
#if !defined(SUPPORT_CEF)
	return;
#endif
	CefShutdown();

	if (hidden_message_wnd_ != nullptr)
	{
		// 子窗口随父窗口一起销毁，但句柄本身必须显式回收，否则在进程退出前一直残留。
		if (::IsWindow(hidden_message_wnd_))
			::DestroyWindow(hidden_message_wnd_);
		hidden_message_wnd_ = nullptr;
	}
}

bool CefManager::IsEnableOffsetRender() const
{
	return is_enable_offset_render_;
}

nbase::Dispatcher* CefManager::GetMessageDispatcher()
{
	return &message_dispatcher_;
}

void CefManager::AddBrowserCount()
{
	browser_count_++;
}

void CefManager::SubBrowserCount()
{
	browser_count_--;
	ASSERT(browser_count_ >= 0);
}

int CefManager::GetBrowserCount()
{
	return browser_count_;
}

void CefManager::PostQuitMessage(int nExitCode)
{
#if !defined(SUPPORT_CEF)
	::PostQuitMessage(nExitCode);
	return;
#endif

	// 当我们需要结束进程时，千万不要直接调用::PostQuitMessage，这是可能还有浏览器对象没有销毁
	// 应该等所有浏览器对象都销毁后再调用::PostQuitMessage
	if (browser_count_ == 0)
	{
		nbase::ThreadManager::PostTask(kThreadUI, [nExitCode]()
	 	{
			::PostQuitMessage(nExitCode);
		});
	}
	else
	{
		auto cb = [nExitCode]()
		{
			CefManager::GetInstance()->PostQuitMessage(nExitCode);
		};

		nbase::ThreadManager::PostDelayedTask(kThreadUI, cb, nbase::TimeDelta::FromMilliseconds(500));
	}
}

client::DropTargetHandle CefManager::GetDropTarget(HWND hwnd)
{
	// 查找是否存在这个弱引用
	auto it = map_drag_target_reference_.find(hwnd);
	if (it == map_drag_target_reference_.end()) {
		auto deleter = [this](client::DropTargetWin *src) {
			auto it = map_drag_target_reference_.find(src->GetHWND());
			if (it != map_drag_target_reference_.end()) {
				RevokeDragDrop(src->GetHWND());

				// 移除弱引用对象
				map_drag_target_reference_.erase(it);
			}
			else {
				ASSERT(false);
			}

			delete src;
		};
		
		// 如果不存在就新增一个
		client::DropTargetHandle handle(new client::DropTargetWin(hwnd), deleter);
		map_drag_target_reference_[hwnd] = handle;

		HRESULT register_res = RegisterDragDrop(hwnd, handle.get());
		ASSERT(register_res == S_OK);

		return handle;
	}
	else {
		// 如果存在就返回弱引用对应的强引用指针
		return it->second.lock();
	}
}

void CefManager::GetCefSetting(const std::wstring& app_data_dir, CefSettings &settings)
{
	if (false == nbase::FilePathIsExist(app_data_dir, true))
		nbase::CreateDirectory(app_data_dir);

	settings.no_sandbox = true;

	// 设置localstorage，不要在路径末尾加"\\"，否则运行时会报错
	CefString(&settings.cache_path) = app_data_dir + L"CefLocalStorage";

	// 设置debug log文件位置
	CefString(&settings.log_file) = app_data_dir + L"cef.log";

	// 开启Cef多线程消息循环，兼容nbase库消息循环
	settings.multi_threaded_message_loop = true;

	// 开启离屏渲染
	settings.windowless_rendering_enabled = is_enable_offset_render_;
}

}

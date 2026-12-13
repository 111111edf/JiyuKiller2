#include "stdafx.h"
#include "shadow_wnd.h"

namespace nim_comp {

ShadowWnd::ShadowWnd()
{

}

std::wstring ShadowWnd::GetSkinFolder()
{
	return L"shadow";
}

std::wstring ShadowWnd::GetSkinFile()
{
	return L"shadow.xml";
}

std::wstring ShadowWnd::GetWindowClassName() const
{
	return L"ShadowWindow";
}

HWND ShadowWnd::Create(Window* window)
{
	window_ = window;
	return Window::Create(NULL, L"ShadowWindow", WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX, WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW, true);
}

void ShadowWnd::OnFinalMessage(HWND hWnd)
{
	// 对象由 WindowImplBase::OnFinalMessage 里的 delete this 回收；先通知宿主的
	// 裸指针置空，否则宿主析构时会访问/释放已销毁的对象。
	if (owner_ != nullptr)
	{
		owner_->OnShadowWndDestroyed();
		owner_ = nullptr;
	}
	__super::OnFinalMessage(hWnd);
}

LRESULT ShadowWnd::MessageHandler(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	if (window_ == NULL || window_->GetHWND() == NULL)
	{
		return FALSE;
	}

	switch (uMsg)
	{
	case WM_ERASEBKGND:
	case WM_PAINT:
	case WM_MOVE:
	case WM_ACTIVATE:
	case WM_NCACTIVATE:
	{
		if (::IsWindowVisible(window_->GetHWND()))
		{
			RECT rc;
			::GetWindowRect(window_->GetHWND(), &rc);
			SetPos(rc, false, SWP_SHOWWINDOW | SWP_NOACTIVATE, window_->GetHWND());
		}
		break;
	}
	case WM_CLOSE:
	{
		ShowWindow(false, false);
		Close(0);
		break;
	}
	case WM_SHOWWINDOW:
	{
		ShowWindow(wParam == 0 ? false : true, false);
		break;
	}
	default:
	{
		break;
	}

	}

	bHandled = FALSE;
	return FALSE;
}

ShadowWndBase::ShadowWndBase()
{
	shadow_wnd_ = new ShadowWnd;
	shadow_wnd_->SetOwnerBase(this);
	this->AddMessageFilter(shadow_wnd_);
}

ShadowWndBase::~ShadowWndBase()
{
	// ShadowWnd 与它的窗口同生共死：窗口销毁时 WindowImplBase::OnFinalMessage 会
	// delete this，并通过 OnShadowWndDestroyed 把这里的指针置空。因此
	//  - 窗口还在：交给 DestroyWindow 触发上面的回收流程；
	//  - 窗口从未建出来：对象不会再被回收，必须显式 delete。
	if (shadow_wnd_ != nullptr)
	{
		ShadowWnd* wnd = shadow_wnd_;
		shadow_wnd_ = nullptr;
		wnd->SetOwnerBase(nullptr);
		RemoveMessageFilter(wnd);
		HWND hwnd = wnd->GetHWND();
		if (::IsWindow(hwnd))
			::DestroyWindow(hwnd);
		else
			delete wnd;
	}
}

HWND ShadowWndBase::Create(HWND hwndParent, LPCTSTR pstrName, DWORD dwStyle, DWORD dwExStyle, 
	bool isLayeredWindow /*= false*/, const ui::UiRect& rc /*= ui::UiRect(0, 0, 0, 0)*/)
{
	__super::Create(hwndParent, pstrName, dwStyle, dwExStyle, false, rc);

	shadow_wnd_->Create(this);
	::EnableWindow(shadow_wnd_->GetHWND(), FALSE);
	if (::IsWindowVisible(GetHWND()))
		shadow_wnd_->ShowWindow();
	return GetHWND();
}

} // namespace ui

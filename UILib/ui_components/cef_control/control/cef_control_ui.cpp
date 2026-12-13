#include "stdafx.h"
#include "cef_control.h"
#include "include/cef_browser.h"
#include "include/cef_frame.h"
#include "cef_control/handler/browser_handler.h"
#include "cef_control/manager/cef_manager.h"
#include "cef_control/app/cef_js_bridge.h"

namespace nim_comp {

namespace {
	#define GET_X_LPARAM(lp)                        ((int)(short)LOWORD(lp))
	#define GET_Y_LPARAM(lp)                        ((int)(short)HIWORD(lp))
}

CefControl::CefControl(void)
{

}

CefControl::~CefControl(void)
{
	if (browser_handler_.get())
	{
		browser_handler_->SetHostWindow(NULL);
		browser_handler_->SetHandlerDelegate(NULL);

		if (browser_handler_->GetBrowser().get()) {
			// Request that the main browser close.
			browser_handler_->CloseAllBrowser();
		}
	}
	m_pWindow->RemoveMessageFilter(this);
}

void CefControl::Init()
{
	if (browser_handler_.get() == nullptr)
	{
		m_pWindow->AddMessageFilter(this);
		
		browser_handler_ = new nim_comp::BrowserHandler;
		browser_handler_->SetHostWindow(m_pWindow->GetHWND());
		browser_handler_->SetHandlerDelegate(this);
		// 这里不创建浏览器：Init 由 XML 挂载阶段的 SetWindow 触发，控件还没参与布局，
		// 尺寸仍是 0×0。CEF 109 的离屏渲染在 0×0 视图上创建浏览器会触发
		// render_widget_host_view_osr.cc 的 CHECK，进程以 0x80000003 直接退出。
		// 浏览器推迟到 SetPos 拿到非空尺寸后再创建。
	}

	if (!js_bridge_.get())
	{
		js_bridge_.reset(new nim_comp::CefJSBridge);
	}

	__super::Init();
}

void CefControl::ReCreateBrowser()
{
	if (browser_handler_->GetBrowser() == nullptr && !browser_creating_)
	{
		// 使用无窗模式，离屏渲染
		CefWindowInfo window_info;
		window_info.SetAsWindowless(m_pWindow->GetHWND());
		CefBrowserSettings browser_settings;
		//browser_settings.file_access_from_file_urls = STATE_ENABLED;
		//browser_settings.universal_access_from_file_urls = STATE_ENABLED;
		browser_creating_ = true;
		if (!CefBrowserHost::CreateBrowser(window_info, browser_handler_, L"", browser_settings, nullptr, nullptr))
			browser_creating_ = false;   // 创建请求被拒绝时允许下次重试
	}	
}

void CefControl::SetPos(UiRect rc)
{
	__super::SetPos(rc);

	if (browser_handler_.get())
	{
		// 先登记视图尺寸（内部会派发到 CEF UI 线程），保证 CEF 第一次调用 GetViewRect
		// 时拿到的不是 0×0；尺寸非空时才真正创建浏览器。
		browser_handler_->SetViewRect(rc);
		if (browser_handler_->GetBrowser().get() != nullptr)
			browser_creating_ = false;
		if (rc.GetWidth() > 0 && rc.GetHeight() > 0)
		{
			ReCreateBrowser();
		}
	}
}

void CefControl::HandleMessage(EventArgs& event)
{
	if (browser_handler_.get() && browser_handler_->GetBrowser().get() == NULL)
		return __super::HandleMessage(event);

	else if (event.Type == kEventInternalSetFocus)
	{
		if (browser_handler_->GetBrowserHost().get())
		{
			browser_handler_->GetBrowserHost()->SetFocus(true);
		}
	}
	else if (event.Type == kEventInternalKillFocus)
	{
		if (browser_handler_->GetBrowserHost().get())
		{
			browser_handler_->GetBrowserHost()->SetFocus(false);
		}
	}

	__super::HandleMessage(event);
}

void CefControl::SetVisible(bool bVisible /*= true*/)
{
	__super::SetVisible(bVisible);
	if (browser_handler_.get() && browser_handler_->GetBrowserHost().get())
	{
		browser_handler_->GetBrowserHost()->WasHidden(!bVisible);
	}
}

void CefControl::SetInternVisible(bool bVisible)
{
	__super::SetInternVisible(bVisible);
	if (browser_handler_.get() && browser_handler_->GetBrowserHost().get())
	{
		browser_handler_->GetBrowserHost()->WasHidden(!bVisible);
	}	
}

void CefControl::Paint(IRenderContext* pRender, const UiRect& rcPaint)
{
	__super::Paint(pRender, rcPaint);

	if (dc_cef_.IsValid() && browser_handler_.get() && browser_handler_->GetBrowser().get())
	{
		// 绘制cef PET_VIEW类型的位图
		// 缩放窗口/控件时，CEF 按新尺寸渲染出来的帧是异步到达的，这段时间位图尺寸和
		// 控件尺寸并不一致。若只按 min() 画左上角一块，剩余区域会露出背景，快速拖拽
		// 时新旧尺寸的帧交替出现，看起来就是画面被“撕裂”。这里始终把整帧铺满控件：
		// 尺寸一致时就是 1:1 拷贝、不产生缩放；尺寸不一致时先拉伸顶住，等新帧到达后
		// 自动恢复清晰。
		const int viewWidth = dc_cef_.GetWidth();
		const int viewHeight = dc_cef_.GetHeight();
		if (viewWidth > 0 && viewHeight > 0 && !m_rcItem.IsRectEmpty())
		{
			pRender->DrawPixels(m_rcItem,
				UiRect(0, 0, viewWidth, viewHeight),
				dc_cef_.GetBits(), viewWidth, viewHeight,
				viewWidth * 4, true);
		}

		// 绘制cef PET_POPUP类型的位图
		if (!rect_popup_.IsEmpty() && dc_cef_popup_.IsValid())
		{
			// 假如popup窗口位置在控件的范围外，则修正到控件范围内，指绘制控件范围内的popup窗口
			int paint_x = rect_popup_.x;
			int paint_y = rect_popup_.y;
			int paint_buffer_x = 0;
			int paint_buffer_y = 0;
			if (rect_popup_.x < 0)
			{
				paint_x = 0;
				paint_buffer_x = -rect_popup_.x;
			}
			if (rect_popup_.y < 0)
			{
				paint_y = 0;
				paint_buffer_y = -rect_popup_.y;
			}

			pRender->DrawPixels(UiRect(m_rcItem.left + paint_x, m_rcItem.top + paint_y,
				m_rcItem.left + paint_x + rect_popup_.width, m_rcItem.top + paint_y + rect_popup_.height),
				UiRect(paint_buffer_x, paint_buffer_y,
					paint_buffer_x + rect_popup_.width, paint_buffer_y + rect_popup_.height),
				dc_cef_popup_.GetBits(), dc_cef_popup_.GetWidth(), dc_cef_popup_.GetHeight(),
				dc_cef_popup_.GetWidth() * 4, true);
		}
	}
}

void CefControl::SetWindow(ui::Window* pManager, ui::Box* pParent, bool bInit)
{
	if (!browser_handler_)
	{
		__super::SetWindow(pManager, pParent, bInit);
		return;
	}

	if (m_pWindow)
	{
		m_pWindow->RemoveMessageFilter(this);
		__super::SetWindow(pManager, pParent, bInit);
		pManager->AddMessageFilter(this);
	}

	browser_handler_->SetHostWindow(pManager->GetHWND());
}

LRESULT CefControl::MessageHandler(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	if (!IsVisible() || !IsEnabled())
	{
		bHandled = false;
		return 0;
	}

	bHandled = false;
	if (browser_handler_.get() == nullptr || browser_handler_->GetBrowser().get() == nullptr)
		return 0;

	switch (uMsg)
	{
	case WM_MOUSEMOVE:
	{
		return SendMouseMoveEvent(uMsg, wParam, lParam, bHandled);
	}
	break;

	case WM_SETCURSOR:
	{
		// 这里拦截WM_SETCURSOR消息，不让duilib处理（duilib会改变光标样式），否则会影响Cef中的鼠标光标
		POINT pt = { 0 };
		::GetCursorPos(&pt);
		::ScreenToClient(m_pWindow->GetHWND(), &pt);
		if (!m_rcItem.IsPointIn(pt))
			return 0;

		m_pWindow->CallWindowProc(uMsg, wParam, lParam);
		bHandled = true;
		return 0;
	}
	break;

	case WM_LBUTTONDOWN:
	case WM_MBUTTONDOWN:
	case WM_RBUTTONDOWN:
	{
		return SendButtonDownEvent(uMsg, wParam, lParam, bHandled);
	}
	break;

	case WM_LBUTTONUP:
	case WM_MBUTTONUP:
	case WM_RBUTTONUP:
	{
		return SendButtonUpEvent(uMsg, wParam, lParam, bHandled);
	}
	break;

	case WM_SYSCHAR:
	case WM_SYSKEYDOWN:
	case WM_SYSKEYUP:
	case WM_KEYDOWN:
	case WM_KEYUP:
	case WM_CHAR:
	{
		if (IsFocused())
		{
			return SendKeyEvent(uMsg, wParam, lParam, bHandled);
		}
	}
	break;

	case WM_LBUTTONDBLCLK:
	case WM_MBUTTONDBLCLK:
	case WM_RBUTTONDBLCLK:
	{
		return SendButtonDoubleDownEvent(uMsg, wParam, lParam, bHandled);
	}
	break;

	case WM_CAPTURECHANGED:
	case WM_CANCELMODE:
	{
		return SendCaptureLostEvent(uMsg, wParam, lParam, bHandled);
	}
	break;

	case WM_MOUSEWHEEL:
	{
		return SendMouseWheelEvent(uMsg, wParam, lParam, bHandled);
	}
	break;

	case WM_MOUSELEAVE:
	{
		return SendMouseLeaveEvent(uMsg, wParam, lParam, bHandled);
	}
	break;

	case WM_TOUCH: {
		return SendTouchEvent(uMsg, wParam, lParam, bHandled);
	}

	// Windows 8+ 的指针触摸消息（与 WM_TOUCH 是两套触摸输入模型）
	case WM_POINTERDOWN:
	case WM_POINTERUPDATE:
	case WM_POINTERUP:
	case WM_POINTERCAPTURECHANGED: {
		return SendPointerEvent(uMsg, wParam, lParam, bHandled);
	}
	default:
		bHandled = false;
	}

	return 0;
}

bool CefControl::AttachDevTools(Control* control)
{
	CefControl *view = dynamic_cast<CefControl*>(control);
	if (devtool_attached_ || !view)
		return true;

	auto browser = browser_handler_->GetBrowser();
	auto view_browser = view->browser_handler_->GetBrowser();
	if (browser == nullptr || view_browser == nullptr)
	{
		auto weak = view->GetWeakFlag();
		auto task = [this, weak, view](){
			nbase::ThreadManager::PostTask(kThreadUI, ToWeakCallback([this, weak, view](){
				if (weak.expired())
					return;
				AttachDevTools(view);
			}));
		};
		view->browser_handler_->AddAfterCreateTask(task);
	}
	else
	{
		CefWindowInfo windowInfo;
		windowInfo.SetAsWindowless(GetWindow()->GetHWND());
		CefBrowserSettings settings;
		browser->GetHost()->ShowDevTools(windowInfo, view_browser->GetHost()->GetClient(), settings, CefPoint());
		devtool_attached_ = true;
		if (cb_devtool_visible_change_ != nullptr)
			cb_devtool_visible_change_(devtool_attached_);
	}
	return true;
}

//////////////////////////////////////////////////////////////////////////////////
LRESULT CefControl::SendButtonDownEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	CefRefPtr<CefBrowserHost> host = browser_handler_->GetBrowserHost();

	CPoint pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	pt.Offset(GetScrollOffset());
	if (!m_rcItem.IsPointIn(pt))
		return 0;

	this->SetFocus();
	CefMouseEvent mouse_event;
	mouse_event.x = pt.x - m_rcItem.left;
	mouse_event.y = pt.y - m_rcItem.top;
	mouse_event.modifiers = GetCefMouseModifiers(wParam);

	CefBrowserHost::MouseButtonType btnType =
		(uMsg == WM_LBUTTONDOWN ? MBT_LEFT : (
		uMsg == WM_RBUTTONDOWN ? MBT_RIGHT : MBT_MIDDLE));

	host->SendMouseClickEvent(mouse_event, btnType, false, 1);
	bHandled = false;
	return 0;
}

LRESULT CefControl::SendButtonDoubleDownEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	CefRefPtr<CefBrowserHost> host = browser_handler_->GetBrowserHost();

	CPoint pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	pt.Offset(GetScrollOffset());
	if (!m_rcItem.IsPointIn(pt))
		return 0;

	CefMouseEvent mouse_event;
	mouse_event.x = pt.x - m_rcItem.left;
	mouse_event.y = pt.y - m_rcItem.top;
	mouse_event.modifiers = GetCefMouseModifiers(wParam);

	CefBrowserHost::MouseButtonType btnType =
		(uMsg == WM_LBUTTONDOWN ? MBT_LEFT : (
		uMsg == WM_RBUTTONDOWN ? MBT_RIGHT : MBT_MIDDLE));

	host->SendMouseClickEvent(mouse_event, btnType, false, 2);

	bHandled = true;
	return 0;
}

LRESULT CefControl::SendButtonUpEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	CefRefPtr<CefBrowserHost> host = browser_handler_->GetBrowserHost();

	CPoint pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	pt.Offset(GetScrollOffset());
	if (!m_rcItem.IsPointIn(pt) && !m_pWindow->IsCaptured())
		return 0;

	CefMouseEvent mouse_event;
	if (uMsg == WM_RBUTTONUP)
	{
		mouse_event.x = pt.x/* - m_rcItem.left*/;	// 这里不进行坐标转换，否则右键菜单位置不正确
		mouse_event.y = pt.y/* - m_rcItem.top*/;
	}
	else
	{
		mouse_event.x = pt.x - m_rcItem.left;
		mouse_event.y = pt.y - m_rcItem.top;
	}

	mouse_event.modifiers = GetCefMouseModifiers(wParam);

	CefBrowserHost::MouseButtonType btnType =
		(uMsg == WM_LBUTTONUP ? MBT_LEFT : (
		uMsg == WM_RBUTTONUP ? MBT_RIGHT : MBT_MIDDLE));

	host->SendMouseClickEvent(mouse_event, btnType, true, 1);

	bHandled = false;
	return 0;
}

LRESULT CefControl::SendMouseMoveEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	CefRefPtr<CefBrowserHost> host = browser_handler_->GetBrowserHost();

	CPoint pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	pt.Offset(GetScrollOffset());
	if (!m_rcItem.IsPointIn(pt) && !m_pWindow->IsCaptured())
		return 0;

	CefMouseEvent mouse_event;
	mouse_event.x = pt.x - m_rcItem.left;
	mouse_event.y = pt.y - m_rcItem.top;
	mouse_event.modifiers = GetCefMouseModifiers(wParam);
	host->SendMouseMoveEvent(mouse_event, false);

	bHandled = false;
	return 0;
}

LRESULT CefControl::SendMouseWheelEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	CefRefPtr<CefBrowserHost> host = browser_handler_->GetBrowserHost();

	CPoint pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	HWND scrolled_wnd = ::WindowFromPoint(pt);
	if (scrolled_wnd != m_pWindow->GetHWND())
		return 0;

	ScreenToClient(m_pWindow->GetHWND(), &pt);
	pt.Offset(GetScrollOffset());
	if (!m_rcItem.IsPointIn(pt))
		return 0;

	int delta = GET_WHEEL_DELTA_WPARAM(wParam);

	CefMouseEvent mouse_event;
	mouse_event.x = pt.x - m_rcItem.left;
	mouse_event.y = pt.y - m_rcItem.top;
	mouse_event.modifiers = GetCefMouseModifiers(wParam);
	host->SendMouseWheelEvent(mouse_event, IsKeyDown(VK_SHIFT) ? delta : 0, !IsKeyDown(VK_SHIFT) ? delta : 0);

	bHandled = true;
	return 0;
}

LRESULT CefControl::SendMouseLeaveEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	CefRefPtr<CefBrowserHost> host = browser_handler_->GetBrowserHost();

	CPoint pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	pt.Offset(GetScrollOffset());
	if (!m_rcItem.IsPointIn(pt))
		return 0;

	CefMouseEvent mouse_event;
	mouse_event.x = pt.x - m_rcItem.left;
	mouse_event.y = pt.y - m_rcItem.top;
	mouse_event.modifiers = GetCefMouseModifiers(wParam);

	host->SendMouseMoveEvent(mouse_event, true);

	bHandled = true;
	return 0;
}

LRESULT CefControl::SendKeyEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	CefRefPtr<CefBrowserHost> host = browser_handler_->GetBrowserHost();
	
	CefKeyEvent event;
	event.windows_key_code = wParam;
	event.native_key_code = lParam;
	event.is_system_key = uMsg == WM_SYSCHAR || uMsg == WM_SYSKEYDOWN || uMsg == WM_SYSKEYUP;

	if (uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN)
		event.type = KEYEVENT_RAWKEYDOWN;
	else if (uMsg == WM_KEYUP || uMsg == WM_SYSKEYUP)
		event.type = KEYEVENT_KEYUP;
	else
		event.type = KEYEVENT_CHAR;
	event.modifiers = GetCefKeyboardModifiers(wParam, lParam);

	host->SendKeyEvent(event);

	bHandled = true;
	return 0;
}

LRESULT CefControl::SendCaptureLostEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	CefRefPtr<CefBrowserHost> host = browser_handler_->GetBrowserHost();

	host->SendCaptureLostEvent();
	bHandled = true;
	return 0;
}

LRESULT CefControl::SendTouchEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	bHandled = false;

	// 只处理 WM_TOUCH：宿主窗口由 duilib 的 Window 统一注册触摸（RegisterTouchWindow）
	if (uMsg != WM_TOUCH || lParam == 0)
		return 0;

	CefRefPtr<CefBrowserHost> host = browser_handler_.get() ? browser_handler_->GetBrowserHost() : nullptr;
	if (!host.get() || m_pWindow == nullptr)
		return 0;

	// WM_TOUCH 的 wParam 低字为触点数量，lParam 为 HTOUCHINPUT 句柄
	const UINT input_count = LOWORD(wParam);
	if (input_count == 0)
		return 0;

	// 这里只读取触点，不关闭句柄：没有接管本消息时句柄由 Window::OnTouch 关闭
	std::vector<::TOUCHINPUT> inputs(input_count);
	if (!::GetTouchInputInfo(reinterpret_cast<::HTOUCHINPUT>(lParam), input_count,
		inputs.data(), sizeof(::TOUCHINPUT)))
		return 0;

	const HWND hwnd = m_pWindow->GetHWND();
	const int modifiers = GetCefModifiersFromKeyState();
	bool claimed = false;

	for (const ::TOUCHINPUT& input : inputs)
	{
		const bool is_down = (input.dwFlags & TOUCHEVENTF_DOWN) != 0;
		const bool is_up = (input.dwFlags & TOUCHEVENTF_UP) != 0;
		const bool is_move = (input.dwFlags & TOUCHEVENTF_MOVE) != 0;
		if (!is_down && !is_up && !is_move)
			continue;

		// TOUCHINPUT 的坐标是屏幕坐标，单位为 0.01 像素，先换算成客户区坐标
		CPoint pt(TOUCH_COORD_TO_PIXEL(input.x), TOUCH_COORD_TO_PIXEL(input.y));
		::ScreenToClient(hwnd, &pt);
		pt.Offset(GetScrollOffset());

		if (is_down)
		{
			// 只接管落在本控件上的触点，其余触点留给 duilib 的其他控件
			if (!m_rcItem.IsPointIn(pt))
				continue;
			touch_point_ids_.insert(input.dwID);
			this->SetFocus();
		}
		else if (touch_point_ids_.find(input.dwID) == touch_point_ids_.end())
		{
			// 触点不是从本控件开始的（例如在别的控件上按下后滑进来）
			continue;
		}

		CefTouchEvent touch_event;
		touch_event.id = static_cast<int>(input.dwID);
		// CEF 要求的是相对浏览器视图（控件内容区）左上角的坐标
		touch_event.x = static_cast<float>(pt.x - m_rcItem.left);
		touch_event.y = static_cast<float>(pt.y - m_rcItem.top);
		// TOUCHINPUT 不提供接触面积、旋转角度和压力，按 CEF 约定填 0
		touch_event.radius_x = 0.0f;
		touch_event.radius_y = 0.0f;
		touch_event.rotation_angle = 0.0f;
		touch_event.pressure = 0.0f;
		touch_event.modifiers = static_cast<uint32>(modifiers);
		touch_event.pointer_type = CEF_POINTER_TYPE_TOUCH;
		if (is_up)
			touch_event.type = CEF_TET_RELEASED;
		else if (is_down)
			touch_event.type = CEF_TET_PRESSED;
		else
			touch_event.type = CEF_TET_MOVED;

		host->SendTouchEvent(touch_event);
		claimed = true;

		if (is_up)
			touch_point_ids_.erase(input.dwID);
	}

	// 接管了触点就吃掉本条消息并关闭句柄，避免 duilib 再按触摸去滚动父容器；
	// 没有接管时保持 bHandled=false，句柄由 Window::OnTouch 负责关闭。
	if (claimed)
	{
		bHandled = true;
		::CloseTouchInputHandle(reinterpret_cast<::HTOUCHINPUT>(lParam));
	}
	return 0;
}

LRESULT CefControl::SendPointerEvent(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled)
{
	bHandled = false;

	// 第二套触摸消息：Windows 8 及以上把触摸/笔输入下发为 WM_POINTER*
	switch (uMsg)
	{
	case WM_POINTERDOWN:
	case WM_POINTERUPDATE:
	case WM_POINTERUP:
	case WM_POINTERCAPTURECHANGED:
		break;
	default:
		return 0;
	}

	CefRefPtr<CefBrowserHost> host = browser_handler_.get() ? browser_handler_->GetBrowserHost() : nullptr;
	if (!host.get() || m_pWindow == nullptr)
		return 0;

	const HWND hwnd = m_pWindow->GetHWND();
	const UINT32 pointer_id = GET_POINTERID_WPARAM(wParam);
	const bool is_cancel = (uMsg == WM_POINTERCAPTURECHANGED);

	// 指针信息通过 duilib 的 ApiWrapper 动态加载，保证 Windows 7 上也能正常启动
	CPoint pt(0, 0);
	cef_pointer_type_t cef_pointer_type = CEF_POINTER_TYPE_TOUCH;
	float pressure = 0.0f;
	float radius_x = 0.0f;
	float radius_y = 0.0f;
	float rotation_angle = 0.0f;
	bool got_info = false;

	ui::POINTER_INPUT_TYPE pointer_type = ui::PT_POINTER;
	if (ui::GetPointerTypeWrapper(pointer_id, &pointer_type))
	{
		if (pointer_type == ui::PT_TOUCH)
		{
			ui::POINTER_TOUCH_INFO touch_info = {};
			if (ui::GetPointerTouchInfoWrapper(pointer_id, &touch_info))
			{
				pt = CPoint(touch_info.pointerInfo.ptPixelLocationRaw.x, touch_info.pointerInfo.ptPixelLocationRaw.y);
				if (touch_info.touchMask & TOUCH_MASK_CONTACTAREA)
				{
					radius_x = static_cast<float>(touch_info.rcContact.right - touch_info.rcContact.left) / 2.0f;
					radius_y = static_cast<float>(touch_info.rcContact.bottom - touch_info.rcContact.top) / 2.0f;
				}
				if (touch_info.touchMask & TOUCH_MASK_ORIENTATION)
					rotation_angle = static_cast<float>(touch_info.orientation) * 3.14159265f / 180.0f;
				if (touch_info.touchMask & TOUCH_MASK_PRESSURE)
					pressure = static_cast<float>(touch_info.pressure) / 1024.0f;
				cef_pointer_type = CEF_POINTER_TYPE_TOUCH;
				got_info = true;
			}
		}
		else if (pointer_type == ui::PT_PEN)
		{
			ui::POINTER_PEN_INFO pen_info = {};
			if (ui::GetPointerPenInfoWrapper(pointer_id, &pen_info))
			{
				pt = CPoint(pen_info.pointerInfo.ptPixelLocationRaw.x, pen_info.pointerInfo.ptPixelLocationRaw.y);
				if (pen_info.penMask & PEN_MASK_ROTATION)
					rotation_angle = static_cast<float>(pen_info.rotation) * 3.14159265f / 180.0f;
				if (pen_info.penMask & PEN_MASK_PRESSURE)
					pressure = static_cast<float>(pen_info.pressure) / 1024.0f;
				cef_pointer_type = CEF_POINTER_TYPE_PEN;
				got_info = true;
			}
		}
		else
		{
			// 鼠标指针由 WM_MOUSE* 流程处理，这里不重复转发
			return 0;
		}
	}

	if (got_info)
	{
		// ptPixelLocationRaw 是屏幕坐标，先换算成客户区坐标，再换算到控件内容区
		::ScreenToClient(hwnd, &pt);
		pt.Offset(GetScrollOffset());
	}

	const auto it = pointer_points_.find(pointer_id);
	if (uMsg == WM_POINTERDOWN)
	{
		// 只接管落在本控件上的指针，其余指针留给 duilib 的其他控件处理
		if (!got_info || !m_rcItem.IsPointIn(pt))
			return 0;
		this->SetFocus();
	}
	else if (it == pointer_points_.end())
	{
		// 不是从本控件开始的指针（例如在别的控件上按下后滑进来）
		return 0;
	}
	else if (!got_info && !is_cancel)
	{
		return 0;
	}

	int view_x = 0;
	int view_y = 0;
	if (got_info)
	{
		// CEF 要求的是相对浏览器视图（控件内容区）左上角的坐标
		view_x = pt.x - m_rcItem.left;
		view_y = pt.y - m_rcItem.top;
	}
	else
	{
		// 只有取消事件可能取不到指针信息，回退到最近一次的控件内坐标
		view_x = it->second.x;
		view_y = it->second.y;
	}

	if (uMsg != WM_POINTERUP && uMsg != WM_POINTERCAPTURECHANGED)
	{
		POINT view_pt = { view_x, view_y };
		pointer_points_[pointer_id] = view_pt;
	}

	CefTouchEvent touch_event;
	touch_event.id = static_cast<int>(pointer_id);
	touch_event.x = static_cast<float>(view_x);
	touch_event.y = static_cast<float>(view_y);
	touch_event.radius_x = radius_x;
	touch_event.radius_y = radius_y;
	touch_event.rotation_angle = rotation_angle;
	touch_event.pressure = pressure;
	touch_event.modifiers = static_cast<uint32>(GetCefModifiersFromKeyState());
	touch_event.pointer_type = cef_pointer_type;

	switch (uMsg)
	{
	case WM_POINTERDOWN:
		touch_event.type = CEF_TET_PRESSED;
		break;
	case WM_POINTERUP:
		touch_event.type = CEF_TET_RELEASED;
		break;
	case WM_POINTERCAPTURECHANGED:
		touch_event.type = CEF_TET_CANCELLED;
		break;
	default:
		touch_event.type = CEF_TET_MOVED;
		break;
	}

	host->SendTouchEvent(touch_event);
	bHandled = true;

	if (uMsg == WM_POINTERDOWN)
	{
		// 窗口需要持有指针捕获，保证触点移出窗口后仍能收到 UPDATE/UP
		::SetCapture(hwnd);
	}
	else if (uMsg == WM_POINTERUP || uMsg == WM_POINTERCAPTURECHANGED)
	{
		pointer_points_.erase(pointer_id);
		::ReleaseCapture();
	}

	return 0;
}

bool CefControl::IsKeyDown(WPARAM wparam) 
{
	return (GetKeyState(wparam) & 0x8000) != 0;
}

int CefControl::GetCefModifiersFromKeyState()
{
	int modifiers = 0;
	if (IsKeyDown(VK_SHIFT))
		modifiers |= EVENTFLAG_SHIFT_DOWN;
	if (IsKeyDown(VK_CONTROL))
		modifiers |= EVENTFLAG_CONTROL_DOWN;
	if (IsKeyDown(VK_MENU))
		modifiers |= EVENTFLAG_ALT_DOWN;

	// Low bit set from GetKeyState indicates "toggled".
	if (::GetKeyState(VK_NUMLOCK) & 1)
		modifiers |= EVENTFLAG_NUM_LOCK_ON;
	if (::GetKeyState(VK_CAPITAL) & 1)
		modifiers |= EVENTFLAG_CAPS_LOCK_ON;
	return modifiers;
}

int CefControl::GetCefMouseModifiers(WPARAM wparam)
{
	int modifiers = GetCefModifiersFromKeyState();
	if (wparam & MK_CONTROL)
		modifiers |= EVENTFLAG_CONTROL_DOWN;
	if (wparam & MK_SHIFT)
		modifiers |= EVENTFLAG_SHIFT_DOWN;
	if (wparam & MK_LBUTTON)
		modifiers |= EVENTFLAG_LEFT_MOUSE_BUTTON;
	if (wparam & MK_MBUTTON)
		modifiers |= EVENTFLAG_MIDDLE_MOUSE_BUTTON;
	if (wparam & MK_RBUTTON)
		modifiers |= EVENTFLAG_RIGHT_MOUSE_BUTTON;
	return modifiers;
}

int CefControl::GetCefKeyboardModifiers(WPARAM wparam, LPARAM lparam)
{
	int modifiers = GetCefModifiersFromKeyState();

	switch (wparam) {
	case VK_RETURN:
		if ((lparam >> 16) & KF_EXTENDED)
			modifiers |= EVENTFLAG_IS_KEY_PAD;
		break;
	case VK_INSERT:
	case VK_DELETE:
	case VK_HOME:
	case VK_END:
	case VK_PRIOR:
	case VK_NEXT:
	case VK_UP:
	case VK_DOWN:
	case VK_LEFT:
	case VK_RIGHT:
		if (!((lparam >> 16) & KF_EXTENDED))
			modifiers |= EVENTFLAG_IS_KEY_PAD;
		break;
	case VK_NUMLOCK:
	case VK_NUMPAD0:
	case VK_NUMPAD1:
	case VK_NUMPAD2:
	case VK_NUMPAD3:
	case VK_NUMPAD4:
	case VK_NUMPAD5:
	case VK_NUMPAD6:
	case VK_NUMPAD7:
	case VK_NUMPAD8:
	case VK_NUMPAD9:
	case VK_DIVIDE:
	case VK_MULTIPLY:
	case VK_SUBTRACT:
	case VK_ADD:
	case VK_DECIMAL:
	case VK_CLEAR:
		modifiers |= EVENTFLAG_IS_KEY_PAD;
		break;
	case VK_SHIFT:
		if (IsKeyDown(VK_LSHIFT))
			modifiers |= EVENTFLAG_IS_LEFT;
		else if (IsKeyDown(VK_RSHIFT))
			modifiers |= EVENTFLAG_IS_RIGHT;
		break;
	case VK_CONTROL:
		if (IsKeyDown(VK_LCONTROL))
			modifiers |= EVENTFLAG_IS_LEFT;
		else if (IsKeyDown(VK_RCONTROL))
			modifiers |= EVENTFLAG_IS_RIGHT;
		break;
	case VK_MENU:
		if (IsKeyDown(VK_LMENU))
			modifiers |= EVENTFLAG_IS_LEFT;
		else if (IsKeyDown(VK_RMENU))
			modifiers |= EVENTFLAG_IS_RIGHT;
		break;
	case VK_LWIN:
		modifiers |= EVENTFLAG_IS_LEFT;
		break;
	case VK_RWIN:
		modifiers |= EVENTFLAG_IS_RIGHT;
		break;
	}
	return modifiers;
}

//////////////////////////////////////////////////////////////////////////////////

}

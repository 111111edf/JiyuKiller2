#include "MainWindow.h"

#include "App/HostBridge.h"
#include "Script/ScriptConfirmOverlay.h"
#include "Script/ScriptDispatcher.h"
#include "Script/ScriptRuntime.h"
#include "resources/resource.h"
#include "Core/utils/Tool.h"
#include "Core/main/main.h"
#include "Core/main/custom_util.h"
#include "Core/utils/NetWork_util.h"
#include "Base/win32/dwm_util.h"
#include "Base/win32/process_util.h"
#include "Base/win32/platform_string_util.h"
#include "Base/win32/path_util.h"
#include "Base/win32/picture_util.h"
#include "Base/win32/Shell_util.h"
#include "Base/win32/display_util.h"
#include "Base/win32/win_util.h"
#include "Base/file/file_util.h"
#include "Base/util/string_util.h"
#include "Base/network/network_util.h"
#include "Controls/CustomItemFactory.h"
#include "Common/CustomDefines.h"
#include "Common/Localization.h"
#include "Common/UiHelper.h"
#include "Pages/Pages.h"
#include "Bootstrap/AppGlobal.h"
#include "logger/LiteLog.hpp"

namespace {
	// 调节边框（可拖动改变窗口大小的边框）落在客户区之外的非客户区里：
	// WM_NCCALCSIZE 把客户区四边内缩留出这条边，WM_NCHITTEST 在同一条边里返回 HT*。
	// 这样边框不压住界面内容，也不会抢走贴着窗口边缘的控件（如右上角关闭按钮）的点击。
	constexpr int kResizeBorder = 7;     // 左边/右边/下边宽度
	constexpr int kResizeBorderTop = 1;  // 上边只留 1px，与标题栏分隔线同宽
	// 第一轮 WM_NCCALCSIZE 早于 InitWindow（此时成员 Winver 还没赋值），单独缓存系统版本
	DWORD SystemVersion() {
		static const DWORD version = win32::GetWindowsVer();
		return version;
	}
	// 实际留出的边框宽度：Win8.1 及更早的系统由窗口自绘边框，多算 1px 系统边框
	int ResizeBorderWidth() {
		return kResizeBorder + ((SystemVersion() <= 9908) ? 1 : 0);
	}
	void RemoveZero(std::wstring& Src) {
		size_t pos = Src.find_first_not_of(L'0');
		if (pos == std::wstring::npos) Src.clear();
		else if (pos > 0) Src.erase(0, pos);
	}
	/// <summary>
	/// 给容器内所有复合项挂同一个事件回调（复合项用自身的 dataid 区分具体功能）
	/// </summary>
	/// <param name="Parent">复合项所在容器</param>
	/// <param name="Event">事件回调</param>
	void AttachItemEvent(Box* Parent, const CtrlEvent& Event) {
		if (!Parent) return;
		for (int i = 0; i < Parent->GetCount(); ++i) {
			auto* Item = dynamic_cast<CustomItem*>(Parent->GetItemAt(i));
			if (Item) Item->SetEvent(Event);
		}
	}
}
ProcessList_t MainWindow::Processes;
std::mutex MainWindow::Processes_mtx;
pProcDescInfoCache_t MainWindow::ProcessDescriptionInfo_;
std::mutex MainWindow::DeviceInfodata_mtx;
std::mutex MainWindow::FiltedProcInfoData_mtx;
DeviceInfoList_t MainWindow::DeviceInfodata;
ProcDescInfo::ProcDescInfo(spImageInfo icon, std::wstring description, std::wstring icontext)
	: ProcessIcon(std::move(icon))
	, ProcessDescription(description)
	, ProcessIconText(icontext) {
}
ProcDescInfo::~ProcDescInfo() {
	ProcessIcon.reset();
}

MainWindow::MainWindow()
	: ClassName(GetRandomStringW(4))
{ }
MainWindow::~MainWindow() {
	// 先关闭脚本运行时：取消挂起的网络请求并释放 Lua 回调引用
	script::ScriptRuntime::Get().Shutdown();
	ConfirmOverlay.reset();
	if (ScriptDispatcher_) ScriptDispatcher_->SetWindow(nullptr);
	// 先请求设备列表扫描停下，避免扫描线程在本对象销毁后继续回调
	cancelFlag->store(true, std::memory_order_release);
	delete ThreadFetchProcess; // 先停掉并 join 抓取线程，回调不会再访问本对象
	ThreadFetchProcess = nullptr;
	// 页面对象只持有 XML 控件指针，不拥有控件，随窗口控件树一起由 duilib 销毁
	delete pPageManager;
	pPageManager = nullptr;
	// 释放进程描述/图标缓存，以及进程快照（GetProcessList 用 malloc 分配每条记录）
	for (auto& Pair : ProcessDescriptionInfo_) delete Pair.second;
	ProcessDescriptionInfo_.clear();
	for (auto* Process : Processes) ::free(Process);
	Processes.clear();
	HostBridge::Shutdown();
	HBRUSH h = (HBRUSH)SelectObject(hWindowdc, oldBrush);
	if (h != hBrush) {
		assert(0);
		return;
	}
	DeleteObject(h);
	ReleaseDC(m_hWnd, hWindowdc);
}
void MainWindow::FreeProcessInfoList(std::vector<ProcessInfo>* List) {
	if (!List) return;
	for (auto& Info : *List) delete Info.DescriptionInfo; // 每条记录独占的描述副本
	List->clear();
	delete List;
}
std::wstring MainWindow::GetWindowClassName() const { 
	return ClassName.c_str();
}
UINT MainWindow::GetClassStyle() const {
	return UI_CLASSSTYLE_FRAME | CS_DBLCLKS;
}
Control* MainWindow::CreateControl(const std::wstring& pstrClass) {
	return CreateCustomControl(pstrClass);
}
void MainWindow::InitWindow() {
	HostBridge::Initialize();
	HostBridge::AttachControlerProcess();
	Main::hWnd = m_hWnd;
	Winver = win32::GetWindowsVer();
	if (Winver <= 9908) {
		// 旧系统由本窗口自绘边框，标题栏不画背景色（此时 Controls 尚未登记，直接用 Find 取用）
		if (auto* Title = Find<HBox>(_Title)) Title->SetBkColor(L"");
		if (auto* TitleBkg = Find<Control>(_TitleBkg)) TitleBkg->SetBkColor(L"");
	}
	InitDefaultSettings();
	InitElements();
	// 脚本运行时：VM、沙箱、内置 API、主窗口内的确认层与任务投递器
	ConfirmOverlay = std::make_unique<script::ScriptConfirmOverlay>(this);
	ScriptDispatcher_ = std::make_shared<script::ScriptDispatcher>(m_hWnd);
	script::ScriptEngine::Options scriptOptions;
	std::string scriptError;
	if (!script::ScriptRuntime::Get().Initialize(ScriptDispatcher_, ConfirmOverlay.get(), scriptOptions, &scriptError)) {
		LOG_ERROR_T("SCRIPT", "初始化失败：%s", scriptError.c_str());
	}
	InitIcon();
	win32::DwmSetMargin(m_hWnd, 1, 1, 32, 1);
	hWindowdc = GetWindowDC(m_hWnd);
	hBrush = CreateSolidBrush(0x000000);
	oldBrush = (HBRUSH)SelectObject(hWindowdc, hBrush);

	Main::InitSocket();
}
void MainWindow::HandleScriptTasks() {
	if (!ScriptDispatcher_) return;
	// 确认层是模态的：期间不执行脚本回调，确认结束后由确认层重新投递唤醒消息
	if (ConfirmOverlay && ConfirmOverlay->IsConfirming()) return;

	std::vector<std::function<void()>> tasks;
	ScriptDispatcher_->TakeTasks(tasks);
	for (auto& task : tasks) {
		if (!task) continue;
		try {
			task();
		}
		catch (const std::exception& ex) {
			LOG_ERROR_T("SCRIPT", "脚本任务执行异常：%s", ex.what());
		}
		catch (...) {
			LOG_ERROR_T("SCRIPT", "脚本任务执行未知异常");
		}
	}
}
void MainWindow::InitIcon() {
	HICON hIcon = LoadIconW(g_hInstance, MAKEINTRESOURCE(IDI_ICON));
	::PostMessageW(m_hWnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
	::PostMessageW(m_hWnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
}
LRESULT MainWindow::HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) {
	switch (uMsg) {
		case WM_DISPLAYCHANGE: {
			Main::ReLoadModifyVideoStreamTargetSize(lParam);
			auto* Player = GetControl<VideoPlayerControl>(_VideoPlayerView);
			if (Player && Main::pShareProps && Main::EnableModifyVideoStream)
				Player->SetVideoSize(Main::EnableModifyVideoStream ? Main::pShareProps->Width : 0, Main::EnableModifyVideoStream ? Main::pShareProps->Height : 0);
			break;
		}
		//case WM_SIZE: {
		//	// 预览画面的 letterbox/pillarbox 由 VideoPlayerControl 在绘制时按视频宽高比计算，
		//	// 这里不需要按窗口尺寸算边距（WM_SIZE 早于布局，取到的是上一次的容器尺寸）。
		//	break;
		//}
		case WM_SHOWWINDOW: {
			//win32::SetWindowDisplayAffinityEx(m_hWnd, false);
			win32::SetWindowDisplayAffinityEx(m_hWnd, Main::DontCapture);
			break;
		}
		case WM_DESTROY: {
			if (ScriptDispatcher_) ScriptDispatcher_->SetWindow(nullptr);
			::PostQuitMessage(0);
			break;
		}
		//case WM_NCCALCSIZE: {
		//	if (wParam != TRUE) break;
		//	if (IsZoomed(m_hWnd)) break; // 最大化时没有调节边框，客户区占满整窗
		//	// 客户区四边内缩，留出的非客户区就是调节边框的位置（本窗口接管计算，
		//	// 不再交给 DefWindowProc 重新算一遍，否则内缩会被覆盖掉）
		//	NCCALCSIZE_PARAMS* pParams = (NCCALCSIZE_PARAMS*)lParam;
		//	const int iBorder = ResizeBorderWidth();
		//	pParams->rgrc[0].left += iBorder;
		//	pParams->rgrc[0].top += kResizeBorderTop;
		//	pParams->rgrc[0].right -= iBorder;
		//	pParams->rgrc[0].bottom -= iBorder;
		//	return 0;
		//}
		//case WM_NCHITTEST: {
		//	if (IsZoomed(m_hWnd)) break;
		//	POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) }; // 鼠标坐标（屏幕坐标，含负值：左侧/上方副屏）
		//	RECT rc;
		//	GetWindowRect(m_hWnd, &rc);
		//	if (!PtInRect(&rc, pt)) break; // 鼠标不在窗口内部

		//	// 落在 WM_NCCALCSIZE 留出的那条非客户区边框上：宽度与内缩量保持一致
		//	const int iBorder = ResizeBorderWidth();
		//	const bool bLeft = pt.x < rc.left + iBorder, bRight = pt.x >= rc.right - iBorder;
		//	const bool bTop = pt.y < rc.top + kResizeBorderTop, bBottom = pt.y >= rc.bottom - iBorder;

		//	// 落在左右调节边框时，再按上下区分四角（角优先于边）
		//	if (bLeft || bRight) {
		//		return bLeft ? (bTop ? HTTOPLEFT : bBottom ? HTBOTTOMLEFT : HTLEFT)
		//					 : (bTop ? HTTOPRIGHT : bBottom ? HTBOTTOMRIGHT : HTRIGHT);
		//	}
		//	if (bTop) return HTTOP;
		//	if (bBottom) return HTBOTTOM;
		//	break;
		//}
		case WM_TIMER: {
			break;
		}
		//case WM_NCPAINT: {
		//	// 新系统的非客户区由 DWM 合成；旧系统没有 DWM 边框，自己把调节边框涂黑
		//	if (SystemVersion() > 9908) break;
		//	RECT rc{ 0 };
		//	GetWindowRect(m_hWnd, &rc); // 整个窗口的矩形（窗口 DC 的原点就在窗口左上角）
		//	const int width = rc.right - rc.left;
		//	const int height = rc.bottom - rc.top;
		//	const int band = ResizeBorderWidth();
		//	PatBlt(hWindowdc, 0, 0, width, kResizeBorderTop, PATCOPY);           // 上边框 1px
		//	PatBlt(hWindowdc, 0, height - band, width, band, PATCOPY);           // 下边框
		//	PatBlt(hWindowdc, 0, 0, band, height, PATCOPY);                      // 左边框
		//	PatBlt(hWindowdc, width - band, 0, band, height, PATCOPY);           // 右边框
		//	return 0;
		//}
		case WM_ADDPROCESSITEM: {
			if (!wParam) return 1;
			auto* ProcessInfo_ = (std::vector<ProcessInfo>*)wParam;
			auto* List = GetControl<ListBox>(_SelProcList);
			if (lParam != (LPARAM)this || !List) {
				FreeProcessInfoList(ProcessInfo_); // 消息无人接管也要释放，含每条 DescriptionInfo
				return 1;
			}
			while (ProcessInfo_->size() < (std::size_t)List->GetCount())
				List->RemoveAt(List->GetCount() - 1);
			while (ProcessInfo_->size() > (std::size_t)List->GetCount()) {
				auto* Item = AddCustomItem<CustomCheckVBox>(List, EVENT(HandleBasicItemClick_SelProc, CtrlEventArgs&));
				Item->SetDataID(L"PROCESS_ITEM");
				Item->SetFixedHeight(48);
				Item->SetClass(L"ListItem");
				auto* ItemContent = AddCustomItem<CustomCommonItem>(Item, nullptr);
				ItemContent->SetMargin({ 8, 4, 8, 4 });
			}
			for (std::size_t i = 0; i < ProcessInfo_->size(); ++i) {
				auto* Item = dynamic_cast<CustomCheckVBox*>(List->GetItemAt(i));
				if (!Item || Item->GetCount() < 1) continue;
				auto* ItemContent = dynamic_cast<CustomCommonItem*>(Item->GetItemAt(0));
				SelProcAddItem(Item, ItemContent, &ProcessInfo_->at(i));
			}
			FreeProcessInfoList(ProcessInfo_); // 连同每条 DescriptionInfo 一起释放
   			return 0;
   		}
		case WM_CLOSE: {
			// 脚本确认层是模态的：确认期间不允许关闭主窗口
			if (ConfirmOverlay && ConfirmOverlay->IsConfirming()) return 0;
			break;
		}
		case script::kScriptTaskMessage: {
			HandleScriptTasks();
			return 0;
		}
		case WM_SETOWNER: {
			if (!IsWindow((HWND)wParam)) return 0;
			if (!lParam) lParam = GetWindowThreadProcessId((HWND)wParam, NULL);
			GUITHREADINFO guiInfo = { 0 };
			guiInfo.cbSize = sizeof(GUITHREADINFO);
			GetGUIThreadInfo(lParam, &guiInfo);
			return SetWindowLongW((HWND)wParam, GWLP_HWNDPARENT, (LONG_PTR)guiInfo.hwndActive);
		}
		case WM_ONVIDEOFRAME: {
			if (wParam != (WPARAM)Main::OnModifyVideoStreamVideoFrame) break;
			auto* Player = GetControl<VideoPlayerControl>(_VideoPlayerView);
			if (!Player || !Player->GetVideoDC()) break;
			Player->Invalidate();
			break;
		}
		case WM_ONFETCHDEVICE: {
			if (lParam == 1 && wParam == (WPARAM)this) {
				DeviceListScanning = false;
				if (auto* Btn = GetControl<Button>(_DeviceListRefushBtn))
					Btn->SetClass(L"Button ButtonText Iconreflush");
				break;
			}
			if (lParam != (LPARAM)this) break;
			return DeviceListAddItem((DWORD)wParam);   // wParam 是 DeviceInfodata 的索引
		}
	}
	return WindowImplBase::HandleMessage(uMsg, wParam, lParam);
}
LRESULT MainWindow::OnNcActivate(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled) {
	if (Winver > 9908) {
		if (auto* Title = GetControl<HBox>(_Title))
			Title->SetBkColor(wParam == TRUE ? L"ThemeTransparent14" : L"ThemeTransparent10");
	}
	bHandled = FALSE;
	return 0;
}
std::wstring MainWindow::GetSkinFolder() {
	return L"MainWindow";
}
std::wstring MainWindow::GetSkinFile() {
	return L"Main.xml";
}
bool MainWindow::InitElements() {
	/* 登记运行期需要改属性/取值的控件（名字见 Common/CustomDefines.h），登记时顺带校验控件类型 */
	if (!AddControl<ListBox>(_Tab) ||
		!AddControl<HBox>(_Title) ||
		!AddControl<ListBox>(_SelProcList) ||
		!AddControl<RichEdit>(_SearchProcessBox) ||
		!AddControl<CustomCombo>(_CbFilterCheckedProcesses) ||
		!AddControl<Label>(_FilterCheckedProcessesTitle) ||
		!AddControl<VBox>(_FilterCheckedProcessesGroup) ||
		!AddControl<ListBox>(_FilterCheckedProcessesList) ||
		!AddControl<Button>(_ItemAddFilterProcItem) ||
		!AddControl<CustomButton>(_BtnSelectProcess) ||
		!AddControl<CustomButton>(_BtnOpenVideoFile) ||
		!AddControl<CustomhKeyPanel>(_hKeyHidePanel) ||
		!AddControl<CustomhKeyPanel>(_hKeyShowPanel) ||
		!AddControl<VBox>(_ModifyVideoPriviewGroup) ||
		!AddControl<VideoPlayerControl>(_VideoPlayerView) ||
		!AddControl<ListBox>(_DeviceList) ||
		!AddControl<Button>(_DeviceListRefushBtn) ||
		!AddControl<RichEdit>(_DeviceListSearchEdit) ||
		!AddControl<Button>(_ItemAddDeviceItem) ||
		!AddControl<CheckBox>(_RemotePowerTab) ||
		!AddControl<CheckBox>(_RemoteMessageTab) ||
		!AddControl<CheckBox>(_RemoteCommandTab) ||
		!AddControl<VBox>(_RemotePowerPage) ||
		!AddControl<VBox>(_RemoteMessagePage) ||
		!AddControl<VBox>(_RemoteCommandPage) ||
		!AddControl<CheckBox>(_RemotePowerFriendly) ||
		!AddControl<HBox>(_RemotePowerTimeGroup) ||
		!AddControl<RichEdit>(_RemotePowerTimeEdit) ||
		!AddControl<HBox>(_RemotePowerTipGroup) ||
		!AddControl<RichEdit>(_RemotePowerTipEdit) ||
		!AddControl<RichEdit>(_RemoteMsgEdit) ||
		!AddControl<RichEdit>(_RemoteCmdEdit))
		return false;

	pPageManager = new PageManager(GetControl<ListBox>(_Tab));
	if (!pPageManager) return false;
	/* 页面：控件全部由 Main.xml 声明，这里只做绑定 */
	SettingPage = pPageManager->GetPage(StrSettingPage, Find<ListContainerElement>(_TabSettingPage));
	BasicPage = pPageManager->GetPage(StrBasicPage, Find<ListContainerElement>(_TabBasicFeaturePage));
	HackerPage = pPageManager->GetPage(StrAdvacePage, Find<ListContainerElement>(_TabHackFeaturePage));
	if (!SettingPage || !BasicPage || !HackerPage) return false;

	/* 子页 = 标题栏 + 内容；标题栏与内容容器只由 Page 持有，不需要登记 */
	SettingPage->AddChild(Find<Control>(_TitleSetting), Find<Control>(_ContentSetting));
	SettingPage->AddChild(Find<Control>(_TitlePluginManage), Find<Control>(_PluginList));
	BasicPage->AddChild(Find<Control>(_TitleBasic), Find<Control>(_ContentBasic));
	BasicPage->AddChild(Find<Control>(_TitleSelectProcess), Find<Control>(_SelProcList));
	HackerPage->AddChild(Find<Control>(_TitleHacker), Find<Control>(_ContentHacker));

	/* 热键项绑定的目标热键对象 */
	auto* HidePanel = GetControl<CustomhKeyPanel>(_hKeyHidePanel);
	auto* ShowPanel = GetControl<CustomhKeyPanel>(_hKeyShowPanel);
	if (!HidePanel || !ShowPanel) return false;
	HidePanel->SetDesthKey(&Main::HidehKey);
	ShowPanel->SetDesthKey(&Main::ShowhKey);

	/* 复合项事件：同一页内的复合项共用一个回调，用自身 dataid 区分具体功能 */
	AttachItemEvent(Find<Box>(_ContentSetting), EVENT(HandleSettingItemClick, CtrlEventArgs&));
	AttachItemEvent(Find<Box>(_ContentBasic), EVENT(HandleBasicItemClick, CtrlEventArgs&));
	AttachItemEvent(Find<Box>(_ContentHacker), EVENT(HandleAdvanceItemClick, CtrlEventArgs&));

	/* 标题栏事件（返回按钮） */
	if (auto* TitleSelectProcess = Find<CustomTitleBar>(_TitlePluginManage))
		TitleSelectProcess->SetEvent(EVENT(HandleSettingItemClick, CtrlEventArgs&));
	if (auto* TitleSelectProcess = Find<CustomTitleBar>(_TitleSelectProcess))
		TitleSelectProcess->SetEvent(EVENT(HandleBasicItemClick, CtrlEventArgs&));
	
	/* 普通 duilib 控件事件 */
	if (auto* BtnAutoSelect = Find<Button>(_BtnAutoSelect))
		BtnAutoSelect->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
	if (auto* SearchEdit = GetControl<RichEdit>(_SearchProcessBox))
		SearchEdit->AttachTextChange(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
	if (auto* RefushBtn = GetControl<Button>(_DeviceListRefushBtn))
		RefushBtn->AttachClick(EVENT(HandleAdvanceItemClick_RightView, EventArgs*));
	if (auto* DeviceSearchEdit = GetControl<RichEdit>(_DeviceListSearchEdit))
		DeviceSearchEdit->AttachTextChange(EVENT(HandleAdvanceItemClick_RightView, EventArgs*));
	if (auto* PowerTimeEdit = GetControl<RichEdit>(_RemotePowerTimeEdit))
		PowerTimeEdit->AttachKillFocus(EVENT(HandleAdvanceItemClick_RemotePower, EventArgs*));
	if (auto* AddDeviceItem = GetControl<Button>(_ItemAddDeviceItem))
		AddDeviceItem->AttachClick([this](EventArgs*) { return DeviceListAddNewItem(); });
	if (auto* AddFilterProcItem = GetControl<Button>(_ItemAddFilterProcItem))
		AddFilterProcItem->AttachClick([this](EventArgs*) { return FilterProcListAddNewItem(); });
	if (auto* FriendlyCheck = GetControl<CheckBox>(_RemotePowerFriendly)) {
		FriendlyCheck->AttachSelect(EVENT(HandleAdvanceItemClick_RemotePower, EventArgs*));
		FriendlyCheck->AttachUnSelect(EVENT(HandleAdvanceItemClick_RemotePower, EventArgs*));
	}
	for (const wchar_t* Name : { _RemotePowerTab, _RemoteMessageTab, _RemoteCommandTab }) {
		if (auto* Tab = Find<CheckBox>(Name)) {
			Tab->AttachSelect(EVENT(HandleAdvanceItemClick_RemoteFuncTab, EventArgs*));
			Tab->AttachUnSelect(EVENT(HandleAdvanceItemClick_RemoteFuncTab, EventArgs*));
		}
	}

	for (const wchar_t* Name : { _RemoteShutdown, _RemoteReboot, _RemoteCloseProgram, _RemoteLockInput, _RemoteSendMsg, _RemoteSendCmd }) {
		if (auto* Button_ = Find<Button>(Name))
			Button_->AttachClick(EVENT(HandleAdvanceItemClick_RemotePack, EventArgs*));
	}
	
	/* 先隐藏所有页面，避免多个页面同时显示；再显示默认页面 */
	for (Page* Page_ : { SettingPage, BasicPage, HackerPage }) Page_->SetVisible(false);
	
	RefushDisplayPID();
	pPageManager->SelectPage(StrSettingPage);
	BasicPage->SelectChildPage(0);
	return true;
}
void MainWindow::RefushDisplayPID() {
	auto* OpenProcessButton = GetControl<CustomButton>(_BtnSelectProcess);
	if (!OpenProcessButton) return;
	std::wstring BtnText = _TT(Main::TargetPID ? L"TITLE_UNSELECT" : L"TITLE_SELECT");
	std::wstring Title = _TT(L"FEATURE_SELECTPROCESS_CONTENT");
	std::wstring ProcessName = win32::GetProcessName(Main::TargetPID);
	if (ProcessName.empty()) ProcessName = L"无";
	StringReplaceAll(L"%Process", ProcessName, Title);
	OpenProcessButton->SetContentText(Title);
	OpenProcessButton->SetButtonText(BtnText);
}
bool MainWindow::HandleSettingItemClick(CtrlEventArgs& args) {
	Control* Ctrl = args.GetControl();
	if (!Ctrl) return false;
	const std::wstring DataID = Ctrl->GetDataID();
	if (DataID == _DontCaptureScreen) {
		return WithSwitch(args, [this](bool v) {
			Main::SetDontCapture(v);
			return true;
		});
	}
	else if (DataID == _AllowOnTop) {
		return WithSwitch(args, [](bool v) { Main::SetSelfAllowTop(v); return true; });
	}
	else if (DataID == _StartBySYSTEM) {
		if (!AsCtrl<CustomButton>(args, TypeCustomButton)) return false;
		bool ret = Main::StartBySystem();
		if (ret) ::SendMessageW(m_hWnd, WM_CLOSE, NULL, NULL);
		else MessageBoxW(m_hWnd, (L"提权没有成功，原因：" + win32::GetLastErrorStringW()).c_str(), _TT(L"TITLE_ERROR").c_str(), MB_ICONERROR);
		return ret;
	}
	else if (DataID == _UseDifferentKey) {
		auto* Switch = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!Switch) return false;
		auto* ShowPanel = GetControl<CustomhKeyPanel>(_hKeyShowPanel);
		if (!ShowPanel) return false;
		Main::UseDifferenthKey = Switch->Check();
		ShowPanel->SetVisible(Main::UseDifferenthKey);
		return true;
	}
	else if (DataID == _hKeyHide) {
		if (!AsCtrl<CustomhKeyPanel>(args, TypeCustomhKeyPanel)) return false;
		if (auto* ShowPanel = GetControl<CustomhKeyPanel>(_hKeyShowPanel)) ShowPanel->KillFocus();
		return true;
	}
	else if (DataID == _hKeyShow) {
		if (!AsCtrl<CustomhKeyPanel>(args, TypeCustomhKeyPanel)) return false;
		if (auto* HidePanel = GetControl<CustomhKeyPanel>(_hKeyHidePanel)) HidePanel->KillFocus();
		return true;
	}
	else if (DataID == _PluginListBtn) {
		if (SettingPage->GetChildPageCount() < 2) return false;
		SettingPage->SelectChildPage(1);
		return true;
	}
	else if (DataID == _PluginListBack) {
		if (args.EventFrom != TypeCustomTitleBar) return false;
		if (!args.Msg || !args.Msg->pSender || args.Msg->pSender->GetName() != L"BackButton") return false;
		if (SettingPage->GetChildPageCount() < 1) return false;
		SettingPage->SelectChildPage(0);
		return true;
	}
	return false;
}
bool MainWindow::FilterProcListAddItem(DWORD iIndex) {
	auto* List = GetControl<ListBox>(_FilterCheckedProcessesList);
	if (!List) return false;
	std::wstring text;
	{
		std::lock_guard<std::mutex> lock(FiltedProcInfoData_mtx);
		if (iIndex >= Main::GetFiltedProcessCount()) return false; // 上一次扫描残留的消息
		text = Main::GetFiltedProcess(iIndex);
	}
	CustomListItem* item = new CustomListItem;
	// 插到末尾的“添加设备”项之前；列表为空时直接追加
	std::size_t InsertAt = List->GetCount() > 0 ? (std::size_t)List->GetCount() - 1 : 0;
	if (!List->AddAt(item, InsertAt)) {
		delete item;
		return false;
	}
	item->SetTitleText(text);
	item->SetCheckIconVisible(false);
	item->SetFixedHeight(26);
	item->SetFlag(iIndex); // 显示项关联 FiltedProcInfoData 的索引
	item->AttachSelect(EVENT(HandleBasicItemClick_FilterProcList, EventArgs*));
	item->AttachUnSelect(EVENT(HandleBasicItemClick_FilterProcList, EventArgs*));
	item->SetEditCommitCallback(EVENT(HandleBasicItemClick_FilterProcList, CtrlEventArgs&));
	item->SetDeleteCallback(EVENT(HandleBasicItemClick_FilterProcList, CtrlEventArgs&));
	return true;
}
bool MainWindow::FilterProcListAddNewItem() {
	std::size_t Index;
	{
		std::lock_guard<std::mutex> lock(FiltedProcInfoData_mtx);
		Index = Main::PushFiltedProcess(L"输入进程");
	}
	return FilterProcListAddItem((DWORD)Index);
}
bool MainWindow::FilterProcListRemoveItem(DWORD iIndex) {
	auto* List = GetControl<ListBox>(_FilterCheckedProcessesList);
	if (!List) return false;
	// 末尾是“添加设备”项，它不对应 FiltedProcInfoData，越界直接失败（避免数据删了、显示项还在）
	if ((int)iIndex < 0 || (int)iIndex >= List->GetCount() - 1) return false;
	{
		std::lock_guard<std::mutex> lock(FiltedProcInfoData_mtx);
		if (iIndex >= Main::GetFiltedProcessCount()) return false;
		Main::RemoveFiltedProcess(iIndex);
	}
	if (!List->RemoveAt(iIndex)) return false;
	// 删除后，后面的显示项位置与 FiltedProcInfoData 索引都整体 -1，重新关联（末尾的“添加设备”项不是列表项，跳过）
	for (DWORD i = iIndex; i < (DWORD)List->GetCount(); ++i) {
		if (auto* Item = dynamic_cast<CustomListItem*>(List->GetItemAt(i)))
			Item->SetFlag(i);
	}
	return true;
}
bool MainWindow::HandleBasicItemClick(CtrlEventArgs& args) {
	Control* Ctrl = args.GetControl();
	if (!Ctrl) return false;
	const std::wstring DataID = Ctrl->GetDataID();
	if (DataID == _FeatureOpenProcess) {
		auto* c = AsCtrl<CustomButton>(args, TypeCustomButton);
		if (!c) return false;
		if (Main::TargetPID == 0) {
			if (BasicPage->GetChildPageCount() < 2) return false;
			BasicPage->SelectChildPage(1);
			FetchProcess();
			delete ThreadFetchProcess; // 重复进入时先停掉旧定时器，避免残留线程
			ThreadFetchProcess = new ThreadTimer(EVENT_VOID(FetchProcess), 1000, false);
		}
		bool ret = Main::SetTargetPID(0);
		RefushDisplayPID();
		return ret;
	}
	else if (DataID == _OnFulScreenWindowShow) {
		auto* c = AsCtrl<CustomCombo>(args, TypeCustomCombo);
		if (!c) return false;
		return Main::SetOnFullScreenWindowShow((Main::efswinshow)c->GetComboCurSel());
	}
	else if (DataID == _OpenModifyVideoStreamFile) {
		ShowOpenVideoDialog();
		return true;
	}
	else if (DataID == _ModifyVideoStream) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetEnableModifyVideoStream(c->Check());
		if (auto* OpenVideoFileBtn = GetControl<CustomButton>(_BtnOpenVideoFile))
			OpenVideoFileBtn->SetVisible(c->Check());
		if (auto* Priview = GetControl<VBox>(_ModifyVideoPriviewGroup))
			Priview->SetVisible(c->Check());
		if (!Main::Injected || !Main::pShareProps || !Main::hVideoFrameDC || !Main::hVideoFrame) {
			MessageBoxW(m_hWnd, L"没有注入控制端，该功能无法使用", _TT(L"TITLE_MBINFO").c_str(), MB_ICONWARNING);
			return false;
		}
		if (auto* Player = GetControl<VideoPlayerControl>(_VideoPlayerView)) {
			Player->SetVideoDC(Main::hVideoFrameDC);
			Player->SetVideoSize(Main::pShareProps->Width, Main::pShareProps->Height);
		}
		return true;
	}
	else if (DataID == _PauseControler) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetPauseControler(c->Check());
		return true;
	}
	else if (DataID == _StopControlerService) {
		auto* c = AsCtrl<CustomButton>(args, TypeCustomButton);
		if (!c) return false;
		Main::StopControlerService();
		return true;
	}
	else if (DataID == _FilterCheckedProcesses) {
		auto* c = AsCtrl<CustomCombo>(args, TypeCustomCombo);
		if (!c) return false;
		auto* Group = GetControl<VBox>(_FilterCheckedProcessesGroup);
		auto* Title = GetControl<Label>(_FilterCheckedProcessesTitle);
		if (!Group || !Title) return false;
		fcpsmode cursel = (fcpsmode)c->GetComboCurSel();
		bool ret = Main::SetFilterCheckedProcessesMode(cursel);
		Group->SetVisible(cursel == fcpsmode::HideList || cursel == fcpsmode::ShowList);
		if (cursel == fcpsmode::HideList)
			Title->SetText(L"教师端将不显示下列进程。");
		else if (cursel == fcpsmode::ShowList)
			Title->SetText(L"教师端将只显示下列进程。");
		return ret;
	}
	else if (DataID == _SelProcListBack) {
		if (args.EventFrom != TypeCustomTitleBar) return false;
		if (!args.Msg || !args.Msg->pSender || args.Msg->pSender->GetName() != L"BackButton") return false;
		if (BasicPage->GetChildPageCount() < 1) return false;
		delete ThreadFetchProcess;
		ThreadFetchProcess = nullptr;
		BasicPage->SelectChildPage(0);
		return true;
	}
	/* 其余为开关项：功能开关与 Main 中的设置一一对应 */
	auto* Switch = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
	if (!Switch) return false;
	const bool Checked = Switch->Check();
	if (DataID == _DisableRemoteControl) return Main::SetFeatureofControler(Main::FeatureType::DisableRemoteControl, Checked);
	if (DataID == _DisableBlockInput) return Main::SetFeatureofControler(Main::FeatureType::DisableBlockInput, Checked);
	if (DataID == _DisableRemoteRun) return Main::SetFeatureofControler(Main::FeatureType::DisableRemoteRun, Checked);
	if (DataID == _DisableRemoteShutdown) return Main::SetFeatureofControler(Main::FeatureType::DisableRemoteShutdown, Checked);
	if (DataID == _DisableControlerTopmost) return Main::SetFeatureofControler(Main::FeatureType::DisableControlerTopmost, Checked);
	if (DataID == _DisableCloseProgram) return Main::SetFeatureofControler(Main::FeatureType::DisableCloseProgram, Checked);
	return false;
}
bool MainWindow::HandleBasicItemClick_SelProc(CtrlEventArgs& args) {
	Control* Ctrl = args.GetControl();
	if (!Ctrl) return false;
	if (Ctrl->GetDataID() == L"PROCESS_ITEM") {
		auto* List = GetControl<ListBox>(_SelProcList);
		if (!List) return false;
		const int Count = List->GetCount();
		for (int i = 0; i < Count; ++i) {
			auto* Item = dynamic_cast<CustomCheckVBox*>(List->GetItemAt(i));
			if (!Item) continue;
			if (Item->GetControl() != Ctrl) {
				if (Item->GetCount() == 2)
					Item->RemoveAt(1);
				Item->SetFixedHeight(48);
				Item->Selected(false);
				continue;
			}
			Item->Selected(true);
			if (Item->GetCount() == 2)
				continue;
			CurrentProc = (DWORD)Item->GetFlag();
			Item->SetFixedHeight(80);

			HBox* ItemButtons = new HBox;
			ItemButtons->SetMargin({ 8, 0, 8, 0 });
			Item->Add(ItemButtons);

			auto* ButtonOpenFolder = new Button;
			ButtonOpenFolder->SetMargin({ 8, 0, 0, 0 });
			ButtonOpenFolder->SetFixedWidth(80);
			ButtonOpenFolder->SetFixedHeight(24);
			ButtonOpenFolder->SetClass(L"Button ButtonText");
			ButtonOpenFolder->SetText(L"定位进程");
			ButtonOpenFolder->SetName(L"BUTTONOPENFOLDER");
			ButtonOpenFolder->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
			auto* ButtonKill = new Button;
			ButtonKill->SetMargin({ 8, 0, 0, 0 });
			ButtonKill->SetFixedWidth(80);
			ButtonKill->SetFixedHeight(24);
			ButtonKill->SetClass(L"Button ButtonText");
			ButtonKill->SetText(L"结束进程");
			ButtonKill->SetName(L"BUTTONKILL");
			ButtonKill->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
			auto* ButtonSelect = new Button;
			ButtonSelect->SetMargin({ 8, 0, 0, 0 });
			ButtonSelect->SetFixedWidth(80);
			ButtonSelect->SetFixedHeight(24);
			ButtonSelect->SetClass(L"Button ButtonText");
			ButtonSelect->SetText(L"选择");
			ButtonSelect->SetName(L"BUTTONSELECT");
			ButtonSelect->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
			ItemButtons->Add(new Control);
			ItemButtons->Add(ButtonOpenFolder);
			ItemButtons->Add(ButtonKill);
			ItemButtons->Add(ButtonSelect);
		}
		return true;
	}
	return false;
}
bool MainWindow::HandleBasicItemClick_FilterProcList(CtrlEventArgs& args) {
	auto* Item = AsCtrl<CustomListItem>(args, TypeCustomListItem);
	if (!Item || !args.Msg) return false;
	if (args.Msg->Type == kEventKillFocus) {
		if (!args.Param1) return false;
		const std::wstring& Text = *static_cast<const std::wstring*>(args.Param1);
		Main::SetFiltedProcess((DWORD)Item->GetFlag(), Text);
		return true;
	}
	if (args.Msg->Type == kEventClick)
		return FilterProcListRemoveItem((DWORD)Item->GetFlag());
	return false;
}
bool MainWindow::HandleBasicItemClick_FilterProcList(EventArgs* args) {
	if (!args || !args->pSender) return false;
	auto* List = GetControl<ListBox>(_FilterCheckedProcessesList);
	Control* Ctrl = args->pSender;
	const int Count = List->GetCount();
	for (int i = 0; i < Count; ++i) {
		auto* Item = dynamic_cast<CustomListItem*>(List->GetItemAt(i));
		if (!Item) continue;
		Item->Selected(Item == Ctrl);
	}
	return true;
}
bool MainWindow::HandleBasicItemClick_SelProc(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	if (Tag == _BtnAutoSelect) {
		bool ret = HostBridge::AttachControlerProcess();
		delete ThreadFetchProcess;
		ThreadFetchProcess = nullptr;
		if (ret) {
			BasicPage->SelectChildPage(0);
			RefushDisplayPID();
		}
		return ret;
	}
	else if (Tag == _SearchProcessBox) {
		auto* SearchEdit = GetControl<RichEdit>(_SearchProcessBox);
		if (!SearchEdit) return false;
		std::lock_guard<std::mutex> lock(SearchProc_mtx); // 与抓取线程读取 SearchProc 互斥
		SearchProc = SearchEdit->GetText();
		LowerString(SearchProc);
		return true;
	}
	else if (Tag == L"BUTTONSELECT") {
		if (!CurrentProc) return false;
		bool ret = Main::SetTargetPID(CurrentProc);
		delete ThreadFetchProcess;
		ThreadFetchProcess = nullptr;
		if (ret) {
			BasicPage->SelectChildPage(0);
			RefushDisplayPID();
		}
		return ret;
	}
	else if (Tag == L"BUTTONKILL") {
		if (!CurrentProc) return false;
		HANDLE hProcess = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_INFORMATION | PROCESS_SET_INFORMATION, FALSE, CurrentProc);
		if (!hProcess || hProcess == INVALID_HANDLE_VALUE) return false;
		bool IsCritical = false;
		if (!win32::IsCriticalProcess(hProcess, &IsCritical)) return false;
		if (IsCritical) {
			// 模态框，提示用户是取消操作，强行结束进程还是去掉标志并强行结束进程
			if (!win32::SetCriticalProcess(hProcess, false))
				return false;
		}
		bool ret = win32::NtTerminateProcessByProcessID(hProcess);
		CloseHandle(hProcess);
		return ret;
	}
	else if (Tag == L"BUTTONOPENFOLDER") {
		if (!CurrentProc) return false;
		return win32::OpenFolderAndSelectItem(win32::GetProcessPath(CurrentProc).c_str());
	}
	return false;
}
bool MainWindow::HandleAdvanceItemClick(CtrlEventArgs& args) {
	Control* Ctrl = args.GetControl();
	if (!Ctrl || !args.Msg) return false;
	const std::wstring DataID = Ctrl->GetDataID();
	if (DataID == _SetPort || DataID == _SetChannel) {
		if (args.Msg->Type != kEventKillFocus) return false;
		auto* Edit = AsCtrl<CustomEdit>(args, TypeCustomEdit);
		if (!Edit) return false;
		std::wstring szVal = Edit->GetEditContentText();
		RemoveZero(szVal);
		if (DataID == _SetPort) {
			if (szVal.empty()) szVal = L"0";
			if (szVal.length() > 5)
				goto __PortOutOfRange;
		}
		else {
			if (szVal.empty()) szVal = L"1";
			if (szVal.length() > 2)
				goto __ChannelOutOfRange;
		}
		Edit->SetEditContentText(szVal);
		ULONG64 num = 0;
		try {
			num = std::stoul(szVal);
			if (DataID == _SetPort && num > 65535)
				throw std::out_of_range("port out of range");
			else if (DataID == _SetChannel && (num > 32 || num == 0))
				throw std::out_of_range("channel out of range");

		}
		catch (const std::invalid_argument&) {
			goto __InvalidVal;
		}
		catch (const std::out_of_range&) {
			// 不要用 err.what() == "..." 比较（指针比较），按 DataID 分流即可。
			if (DataID == _SetPort)
				goto __PortOutOfRange;
			else if (DataID == _SetChannel)
				goto __ChannelOutOfRange;
		}
		if (DataID == _SetPort)
			return Main::BindPort((WORD)num);
		else if (DataID == _SetChannel)
			return Main::SetChannel((BYTE)num);
	__InvalidVal:
		Edit->SetEditContentText(L"0");
		MessageBoxW(Main::hWnd, L"您只能在此项输入数字。", L"参数错误", MB_OK | MB_ICONERROR);
		return false;
	__PortOutOfRange:
		Edit->SetEditContentText(L"65535");
		MessageBoxW(Main::hWnd, L"端口号只能取0~65,535之间的任意一个值。", L"参数错误", MB_OK | MB_ICONERROR);
		return false;
	__ChannelOutOfRange:
		Edit->SetEditContentText(L"1");
		MessageBoxW(Main::hWnd, L"极域的频道只能取1~32之间的任意一个值。", L"参数错误", MB_OK | MB_ICONERROR);
		return false;
	}
	return false;
}
bool MainWindow::HandleAdvanceItemClick_RightView(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	if (Tag == _DeviceListRefushBtn) {
		// 扫描期间按钮显示为“取消”：只请求停止，按钮与状态由完成消息恢复
		if (DeviceListScanning)
			cancelFlag->store(true, std::memory_order_release);
		else
			RefushDeviceList();
	}
	else if (Tag == _DeviceListSearchEdit) {
		auto* SearchEdit = GetControl<RichEdit>(_DeviceListSearchEdit);
		if (!SearchEdit) return false;
		std::lock_guard<std::mutex> lock(SearchDevice_mtx); // 与抓取线程读取 SearchDevice 互斥
		SearchDevice = SearchEdit->GetText();
		LowerString(SearchDevice);
		FilterDevices();
		return true;
	}
	return false;
}
bool MainWindow::HandleAdvanceItemClick_DeviceList(CtrlEventArgs& args) {
	// 本回调同时挂在列表项的“编辑提交”和“删除”两条回调上，用原始事件类型区分：
	//   kEventKillFocus = 输入框失去焦点 → 校验 IP 并回写数据，返回 true 应用、false 丢弃（输入框保留）
	//   kEventClick     = 删除按钮被单击   → 删除数据与该显示项，返回 true 允许删除、false 取消
	auto* Item = AsCtrl<CustomListItem>(args, TypeCustomListItem);
	if (!Item || !args.Msg) return false;
	if (args.Msg->Type == kEventKillFocus) {
		if (!args.Param1) return false;
		const std::wstring& Text = *static_cast<const std::wstring*>(args.Param1);
		if (!CheckInputIPValid(Text)) {
			Item->FocusEdit();   // 不合法：丢弃本次编辑，输入框保留并取回焦点，便于继续修改
			return false;
		}
		DWORD Index = (DWORD)Item->GetFlag();
		std::string szip;
		win32::UnicodeToMBCS(Text, szip);
		std::lock_guard<std::mutex> lock(DeviceInfodata_mtx);
		if (Index >= DeviceInfodata.size()) return false;
		DeviceInfodata[Index].ipaddr = InetStringToNumber(szip);
		return true;
	}
	if (args.Msg->Type == kEventClick) {
		return DeviceListRemoveItem((DWORD)Item->GetFlag());
	}
	return false;
}
bool MainWindow::HandleAdvanceItemClick_DeviceList(EventArgs* args) {
	if (!args || !args->pSender) return false;
	auto* List = GetControl<ListBox>(_DeviceList);
	Control* Ctrl = args->pSender;
	const int Count = List->GetCount();
	for (int i = 0; i < Count; ++i) {
		auto* Item = dynamic_cast<CustomListItem*>(List->GetItemAt(i));
		if (!Item) continue;
		Item->Selected(Item == Ctrl);
	}
	return true;
}
bool MainWindow::DeviceListAddItem(DWORD iIndex) {
	auto* List = GetControl<ListBox>(_DeviceList);
	if (!List) return false;
	DWORD ipaddr = 0;
	{
		std::lock_guard<std::mutex> lock(DeviceInfodata_mtx);
		if (iIndex >= DeviceInfodata.size()) return false; // 上一次扫描残留的消息
		ipaddr = DeviceInfodata[iIndex].ipaddr;
	}
	std::wstring text;
	win32::MBCSToUnicode(InetNumberToString(ipaddr), text);
	CustomListItem* item = new CustomListItem;
	// 插到末尾的“添加设备”项之前；列表为空时直接追加
	std::size_t InsertAt = List->GetCount() > 0 ? (std::size_t)List->GetCount() - 1 : 0;
	if (!List->AddAt(item, InsertAt)) {
		delete item;
		return false;
	}
	item->SetCheckIconVisible(true);
	item->SetFixedHeight(26);
	item->SetTitleText(text);
	item->SetFlag(iIndex); // 显示项关联 DeviceInfodata 的索引
	item->AttachSelect(EVENT(HandleAdvanceItemClick_DeviceList, EventArgs*));
	item->AttachUnSelect(EVENT(HandleAdvanceItemClick_DeviceList, EventArgs*));
	item->SetEditCommitCallback(EVENT(HandleAdvanceItemClick_DeviceList, CtrlEventArgs&));
	item->SetDeleteCallback(EVENT(HandleAdvanceItemClick_DeviceList, CtrlEventArgs&));
	return true;
}
bool MainWindow::DeviceListAddNewItem() {
	std::size_t Index;
	{
		std::lock_guard<std::mutex> lock(DeviceInfodata_mtx);
		DeviceInfodata.push_back({ 0, L"" });   // 手动添加：先补一条空数据，IP 由编辑提交时写入
		Index = DeviceInfodata.size() - 1;
	}
	return DeviceListAddItem((DWORD)Index);
}
bool MainWindow::DeviceListRemoveItem(DWORD iIndex) {
	auto* List = GetControl<ListBox>(_DeviceList);
	if (!List) return false;
	// 末尾是“添加设备”项，它不对应 DeviceInfodata，越界直接失败（避免数据删了、显示项还在）
	if ((int)iIndex < 0 || (int)iIndex >= List->GetCount() - 1) return false;
	{
		std::lock_guard<std::mutex> lock(DeviceInfodata_mtx);
		if (iIndex >= DeviceInfodata.size()) return false;
		DeviceInfodata.erase(DeviceInfodata.begin() + iIndex);
	}
	if (!List->RemoveAt(iIndex)) return false;
	// 删除后，后面的显示项位置与 DeviceInfodata 索引都整体 -1，重新关联（末尾的“添加设备”项不是列表项，跳过）
	for (DWORD i = iIndex; i < (DWORD)List->GetCount(); ++i) {
		if (auto* Item = dynamic_cast<CustomListItem*>(List->GetItemAt(i)))
			Item->SetFlag(i);
	}
	return true;
}
bool MainWindow::CheckInputIPValid(const std::wstring& wszip) {
	std::string szip;
	win32::UnicodeToMBCS(wszip, szip);
	if (!IsIPv4Valid(szip)) {
		MessageBoxW(Main::hWnd, L"IP地址格式不正确。", L"参数错误", MB_OK | MB_ICONERROR);
		return false;
	}
	return true;
}
bool MainWindow::HandleAdvanceItemClick_RemoteFuncTab(EventArgs* args) {
	if (!args || !args->pSender) return false;
	auto* PowerTab = GetControl<CheckBox>(_RemotePowerTab);
	auto* MessageTab = GetControl<CheckBox>(_RemoteMessageTab);
	auto* CommandTab = GetControl<CheckBox>(_RemoteCommandTab);
	auto* PowerPage = GetControl<VBox>(_RemotePowerPage);
	auto* MessagePage = GetControl<VBox>(_RemoteMessagePage);
	auto* CommandPage = GetControl<VBox>(_RemoteCommandPage);
	if (!PowerTab || !MessageTab || !CommandTab || !PowerPage || !MessagePage || !CommandPage) return false;
	std::wstring Tag = args->pSender->GetName();
	// 被点中的选项卡由 duilib 自己选中，这里只同步另外两个
	if (args->pSender != PowerTab) PowerTab->Selected(Tag == _RemotePowerTab);
	if (args->pSender != MessageTab) MessageTab->Selected(Tag == _RemoteMessageTab);
	if (args->pSender != CommandTab) CommandTab->Selected(Tag == _RemoteCommandTab);
	PowerPage->SetVisible(Tag == _RemotePowerTab);
	MessagePage->SetVisible(Tag == _RemoteMessageTab);
	CommandPage->SetVisible(Tag == _RemoteCommandTab);
	return true; 
}
bool MainWindow::HandleAdvanceItemClick_RemotePower(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	if (Tag == _RemotePowerFriendly) {
		auto* FriendlyCheck = GetControl<CheckBox>(_RemotePowerFriendly);
		auto* TimeGroup = GetControl<HBox>(_RemotePowerTimeGroup);
		auto* TipGroup = GetControl<HBox>(_RemotePowerTipGroup);
		if (!FriendlyCheck || !TimeGroup || !TipGroup) return false;
		IsUseFriendlymode = FriendlyCheck->IsSelected();
		TimeGroup->SetVisible(IsUseFriendlymode);
		TipGroup->SetVisible(IsUseFriendlymode);
	}
	else if (Tag == _RemotePowerTimeEdit) {
		if (args->Type != kEventKillFocus) return false;
		auto* TimeEdit = GetControl<RichEdit>(_RemotePowerTimeEdit);
		if (!TimeEdit) return false;
		std::wstring szVal = TimeEdit->GetText();
		RemoveZero(szVal);
		if (szVal.empty()) szVal = L"0";
		TimeEdit->SetText(szVal);
		DWORD num = 0;
		try {
			num = std::stoul(szVal);
			if (num > UINT_MAX)
				throw std::out_of_range("port out of range");
		}
		catch (const std::invalid_argument&) {
			goto __InvalidVal;
		}
		catch (const std::out_of_range&) {
			goto __OutOfRange;
		}
		rpftime = num;
		return true;
	__InvalidVal:
		TimeEdit->SetText(L"0");
		MessageBoxW(Main::hWnd, L"您只能在此项输入数字。", L"参数错误", MB_OK | MB_ICONERROR);
		return false;
	__OutOfRange:
		TimeEdit->SetText(L"0");
		MessageBoxW(Main::hWnd, L"此项只能取0~2,147,483,647之间的任意一个值。", L"参数错误", MB_OK | MB_ICONERROR);
		return false;
	}
	return false;
}
bool MainWindow::HandleAdvanceItemClick_RemoteMsg(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	// 预留
	return false;
}
bool MainWindow::HandleAdvanceItemClick_RemotePack(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	if (Tag.compare(0, 7, L"REMOTE_") == 0) {
		auto* List = GetControl<ListBox>(_DeviceList);
		auto* TipEdit = GetControl<RichEdit>(_RemotePowerTipEdit);
		auto* MsgEdit = GetControl<RichEdit>(_RemoteMsgEdit);
		auto* CmdEdit = GetControl<RichEdit>(_RemoteCmdEdit);
		if (!List || !TipEdit || !MsgEdit || !CmdEdit)
			return true;
		if (List->GetCount() != DeviceInfodata.size() + 1)
			return true;
		for (DWORD i = 0; i < (DWORD)List->GetCount() - 1; ++i) {
			CustomListItem* item = dynamic_cast<CustomListItem*>(List->GetItemAt(i));
			if (!item) continue;
			if (!item->GetCheckIconStatus()) continue;
			{
				std::lock_guard<std::mutex> filterLock(DeviceInfodata_mtx);
				DWORD ip = DeviceInfodata[i].ipaddr;
				if (Tag == _RemoteShutdown) {
					IsUseFriendlymode
						? Main::SendRemoteShutdown(ip, Main::Mythware::ShutDown, TipEdit->GetText(), rpftime)
						: Main::SendRemoteShutdown(ip, Main::Mythware::ShutDown);
				}
				else if (Tag == _RemoteReboot) {
					IsUseFriendlymode
						? Main::SendRemoteShutdown(ip, Main::Mythware::Reboot, TipEdit->GetText(), rpftime)
						: Main::SendRemoteShutdown(ip, Main::Mythware::Reboot);
				}
				else if (Tag == _RemoteCloseProgram) {
					IsUseFriendlymode
						? Main::SendRemoteShutdown(ip, Main::Mythware::CloseWindow, TipEdit->GetText(), rpftime)
						: Main::SendRemoteShutdown(ip, Main::Mythware::CloseWindow);
				}
				else if (Tag == _RemoteLockInput) {
					DeviceInfodata[i].IsLockedInput = !DeviceInfodata[i].IsLockedInput;
					if (DeviceInfodata[i].IsLockedInput) {
						// 黑屏走两条路径（与教师端一致，见 Core/temp/README.md）：
						//   MESS 0x20 → 黑屏窗口 + bit 0x20 状态位（发到频道会话组播端点）
						//   COMD case 6 → 实际锁定键鼠（单播到学生端口）
						Main::SendRemoteBlackscreen(ip, TRUE, 10);
						Main::SendCOMDLockInput(ip, true, true, 0);
					}
					else {
						// 解除：MESS 停止包（start_flag 0x90000000）。
						// COMD case 6 的 lock_input=0 不是解锁（学生端反编译确认）。
						Main::SendRemoteUnlockBlackscreen(ip);
					}
					if (Button* btn = dynamic_cast<Button*>(args->pSender))
						btn->SetText(DeviceInfodata[i].IsLockedInput ? L"解除" : L"黑屏");
				}
				else if (Tag == _RemoteSendMsg) {
					Main::SendCOMDChat(ip, MsgEdit->GetText());
				}
				else if (Tag == _RemoteSendCmd) {
					std::wstring program;
					std::wstring szargs;
					SplitCmdLine(CmdEdit->GetText(), &program, &szargs);
					Main::SendCOMDOpenProgram(ip, program, szargs, 1, FALSE);
				}
				else continue;
				return true;
			}
		}
	}
	return true;
}
void MainWindow::InitDefaultSettings() {
	Main::SetSelfAllowTop(ALLOWTOP);
	Main::SetDontCapture(DONTCAPTURE);
	Main::UseDifferenthKey = true;
	// 绑定期取用（InitElements 尚未登记控件）
	if (auto* ShowPanel = Find<CustomhKeyPanel>(_hKeyShowPanel))
		ShowPanel->SetVisible(USEDIFFERENTHKEY);
}
bool MainWindow::ShowOpenVideoDialog() {
	size_t length = MAX_PATH * sizeof(WCHAR) * 4;
	PWCH szBuffer = (PWCH)malloc(length);
	if (!szBuffer) return false;
	ZeroMemory(szBuffer, length);
	OPENFILENAME ofn = { 0 };
	std::wstring lpstrInitialDir = win32::GetCurrentModuleDirectory();
	ofn.hInstance = g_hInstance;
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = Main::hWnd;
	ofn.lpstrFilter = L"所有文件 (*.*)\0*.*\0媒体文件\0*.bmp;*.gif;*.jpg;*.jpeg;*.jpe;*.jfif;*.png;*.tif;*.tiff;*.wmf;*.emf;*.ico;*.webp;*.mp4;*.mov;*.m4v;*.avi;*.mkv;*.flv;*.ts;*.webm;*.wmv;*.asf;*.rm;*.rmvb;*.mpg;*.mpeg\0";
	ofn.lpstrFile = szBuffer;
	ofn.nMaxFile = length / sizeof(*szBuffer);
	ofn.lpstrInitialDir = lpstrInitialDir.c_str();
	ofn.nFilterIndex = 2;
	ofn.Flags = OFN_FORCESHOWHIDDEN | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_EXPLORER | OFN_ENABLESIZING | OFN_HIDEREADONLY;
	if (!GetOpenFileNameW(&ofn)) {
		free(szBuffer);
		return false;
	}
	bool ret = HostBridge::OpenVideo(szBuffer);
	free(szBuffer);
	if (!ret) goto l1;
	if (!Main::pShareProps) goto l1;
	if (auto* Player = GetControl<VideoPlayerControl>(_VideoPlayerView)) {
		Player->SetVideoSize(Main::EnableModifyVideoStream ? Main::pShareProps->Width : 0, Main::EnableModifyVideoStream ? Main::pShareProps->Height : 0);
		Player->SetVideoDC(Main::EnableModifyVideoStream ? Main::hVideoFrameDC : 0);
	}
	return true;
l1:
	std::wstring ErrMsg = GetErrorMessage(Main::Lasterr);
	if (Main::Lasterr == CORE_FFMPEG_ERROR) ErrMsg += Main::GetFFmpegErrorW();
	MessageBoxW(Main::hWnd, ErrMsg.c_str(), L"提示", MB_OK | MB_ICONERROR);
	return false;
}
bool MainWindow::SelProcAddItem(CustomCheckVBox* Item, CustomCommonItem* ItemContent, ProcessInfo* ProcessInfo) {
	if (!Item || !ItemContent || !ProcessInfo) return false;
	Item->SetFlag((ULONG_PTR)ProcessInfo->ProcessID);
	ItemContent->SetContentText(ProcessInfo->ProcessName + L"  进程ID：" + std::to_wstring(ProcessInfo->ProcessID));
	auto* DescriptionInfo = ProcessInfo->DescriptionInfo;
	if (!DescriptionInfo) {
		ItemContent->SetTitleText(ProcessInfo->ProcessName);
		return false;
	}
	ItemContent->SetTitleText(ProcessInfo->DescriptionInfo->ProcessDescription);
	ItemContent->SetIcon(ProcessInfo->DescriptionInfo->ProcessIconText);
	return true;
}
bool MainWindow::FetchProcess() {
	std::lock_guard<std::mutex> lock(Processes_mtx);
	win32::GetProcessList(Processes);
	std::wstring FilterText;
	{
		std::lock_guard<std::mutex> filterLock(SearchProc_mtx);
		FilterText = SearchProc;
	}

	auto* pinfos = new std::vector<ProcessInfo>;
	for (auto* Process : Processes) {
		DWORD ProcessID = (DWORD)Process->UniqueProcessId;
		if (ProcessID <= 4) continue;
		auto* DescriptionInfo = GetFileDisplayInfo(ProcessID);
		std::wstring ProcessName = L"（未知）";
		if (Process->ImageName.Buffer)
			ProcessName.assign(Process->ImageName.Buffer, Process->ImageName.Length / sizeof(wchar_t));
		if (!FilterText.empty()) {
			if (std::to_wstring(ProcessID).find(FilterText) == std::wstring::npos &&
				MakeLowerString(ProcessName).find(FilterText) == std::wstring::npos &&
				(DescriptionInfo && MakeLowerString(DescriptionInfo->ProcessDescription).find(FilterText) == std::wstring::npos))
				continue;
		}
		ProcDescInfo* OwnedInfo = nullptr;
		if (DescriptionInfo) {
			OwnedInfo = new ProcDescInfo(
				DescriptionInfo->ProcessIcon,
				DescriptionInfo->ProcessDescription,
				DescriptionInfo->ProcessIconText
			);
		}
		// 每条记录带一份独立的描述副本，随消息在 UI 线程释放（缓存里那份继续复用）
		pinfos->push_back({ ProcessID, OwnedInfo, ProcessName });
	}
	if (!PostMessageW(WM_ADDPROCESSITEM, (WPARAM)pinfos, (LPARAM)this)) {
		FreeProcessInfoList(pinfos);
		return false;
	}
	return true;
}
spImageInfo MainWindow::AddCachedIcon(const std::wstring& path, HBITMAP hbm) {
	if (!hbm || path.empty()) return nullptr;

	BITMAP bm = { 0 };
	if (!::GetObject(hbm, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) {
		::DeleteObject(hbm);
		return nullptr;
	}

	BITMAPINFO bmi = { 0 };
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = bm.bmWidth;
	bmi.bmiHeader.biHeight = -bm.bmHeight;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	std::vector<BYTE> pixels(static_cast<size_t>(bm.bmWidth) * bm.bmHeight * 4);
	HDC screen = ::GetDC(NULL);
	const int lines = ::GetDIBits(screen, hbm, 0, static_cast<UINT>(bm.bmHeight),
		pixels.data(), &bmi, DIB_RGB_COLORS);
	::ReleaseDC(NULL, screen);
	::DeleteObject(hbm);
	if (lines == 0)
		return nullptr;

	spImageInfo imageInfo = std::make_shared<ImageInfo>();
	imageInfo->sImageFullPath = path;
	imageInfo->nX = bm.bmWidth;
	imageInfo->nY = bm.bmHeight;
	imageInfo->SetAlpha(true);
	imageInfo->AddFramePixels(bm.bmWidth, bm.bmHeight, pixels.data(), bm.bmWidth * 4);
	GlobalManager::AddImageCached(imageInfo);
	return imageInfo;
}
ProcDescInfo* MainWindow::GetFileDisplayInfo(DWORD ProcessID) {
	if (!ProcessID) return nullptr;
	std::wstring Arg_ProcessPath = win32::GetProcessPath(ProcessID);
	if (Arg_ProcessPath.empty())
		return nullptr;
	if (auto it = ProcessDescriptionInfo_.find(Arg_ProcessPath);
		it != ProcessDescriptionInfo_.end())
		return it->second;
	std::wstring processDescription = win32::GetFileDescription(Arg_ProcessPath);
	if (processDescription.empty())
		FilePathApartFileName(Arg_ProcessPath, processDescription);
	HBITMAP hProcessIcon = NULL;
	if (HICON hIconProcessIcon = win32::GetIconFromProcessPath(Arg_ProcessPath); !hIconProcessIcon) return false;
	else hProcessIcon = win32::HIconToHBitmap(hIconProcessIcon);
	if (!hProcessIcon) return nullptr;
	const std::wstring processIconText = MakeHash(Arg_ProcessPath, L"ProcessIcon\\%zx");
	auto imageInfo = AddCachedIcon(L"themes\\default\\" + processIconText, hProcessIcon);
	if (auto it = ProcessDescriptionInfo_.find(Arg_ProcessPath);
		it != ProcessDescriptionInfo_.end())
		return it->second;
	auto* ret = new ProcDescInfo(imageInfo, processDescription, processIconText);
	ProcessDescriptionInfo_.emplace(Arg_ProcessPath, ret);
	return ret;
}
void MainWindow::RefushDeviceList() {
	auto* List = GetControl<ListBox>(_DeviceList);
	auto* RefushBtn = GetControl<Button>(_DeviceListRefushBtn);
	if (!List || !RefushBtn) return;
	std::vector<IpAddressMask> ipaddr;
	if (!GetIpAddressListWithMask(ipaddr)) return;
	{
		std::lock_guard<std::mutex> lock(DeviceInfodata_mtx);   // 与扫描线程的 push_back 互斥
		DeviceInfodata.clear();
	}
	// 移除上次扫描留下的设备项，保留末尾的“添加设备”项
	DWORD count = List->GetCount();
	for (DWORD i = 0; i < count; ++i) {
		auto* First = List->GetItemAt(0);
		if (!First || First->GetName() == _ItemAddDeviceItem) continue;
		List->RemoveAt(0);
	}
	RefushBtn->SetClass(L"Button ButtonText IconCancel");
	cancelFlag->store(false, std::memory_order_release);   // 每次扫描用一份干净的取消标志
	DeviceListScanning = true;
	ScanSubnet(ipaddr[0].ip, ipaddr[0].netmask, EVENT(OnHostAlive, uint32_t), EVENT(OnComplete, bool), 0, cancelFlag);
}
void MainWindow::OnHostAlive(uint32_t ip) {
	std::wstring hostname;
	win32::MBCSToUnicode(GetHostname(ip), hostname);
	std::size_t Index;
	{
		std::lock_guard<std::mutex> lock(DeviceInfodata_mtx);
		DeviceInfodata.push_back({ ip , hostname });
		Index = DeviceInfodata.size() - 1;
	}
	// 索引在入队时确定：UI 线程可能批量处理消息，那时 size()-1 已经不是本条消息的索引
	PostMessageW(WM_ONFETCHDEVICE, (WPARAM)Index, (LPARAM)this);
}
void MainWindow::OnComplete(bool ok) {
	PostMessageW(WM_ONFETCHDEVICE, (WPARAM)this, (LPARAM)1);
}
void MainWindow::FilterDevices() {
	auto* List = GetControl<ListBox>(_DeviceList);
	if (!List) return;
	std::lock_guard<std::mutex> lock(SearchProc_mtx); // 与抓取线程读取 SearchProc 互斥
	for (int i = 0; i < List->GetCount(); ++i) {
		auto* item = dynamic_cast<CustomListItem*>(List->GetItemAt(i));
		if (!item) continue;   // 末尾的“添加设备”按钮不是列表项
		if (SearchDevice.empty()) {
			item->SetVisible(true);
			continue;
		}
		std::wstring text = item->GetText();
		LowerString(text);
		item->SetVisible(text.find(SearchDevice) != std::wstring::npos);
	}
}
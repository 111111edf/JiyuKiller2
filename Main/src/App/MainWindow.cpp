#include "MainWindow.h"

#include "Script/UserScript.h"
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
#include "Common/UiHelper.h"
#include "Pages/Pages.h"
#include "Bootstrap/AppGlobal.h"

namespace {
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
MainWindow::ProcessList_t MainWindow::Processes;
std::mutex MainWindow::Processes_mtx;
MainWindow::pProcDescInfoCache_t MainWindow::ProcessDescriptionInfo_;
std::mutex MainWindow::DeviceInfodata_mtx;
MainWindow::DeviceInfo_t MainWindow::DeviceInfodata;
ProcDescInfo::ProcDescInfo(
	spImageInfo icon,
	std::wstring description,
	std::wstring icontext)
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
	UserScriptBridge::UninitGlobalObjects();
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
	UserScriptBridge::InitGlobalObjects();
	UserScriptBridge::AutoLoadControlerProcess();
	Main::hWnd = m_hWnd;
	pTab = Find<ListBox>(L"Tab");
	title = Find<HBox>(L"title");
	Winver = win32::GetWindowsVer();
	if (Winver <= 9908) {
		if (title) title->SetBkColor(L"");
		if (Control* titlebkg = FindControl(L"titlebkg"))
			titlebkg->SetBkColor(L"");
	}
	InitDefaultSettings();
	InitElements();
	InitIcon();
	win32::DwmSetMargin(m_hWnd, 1, 1, 32, 1);
	hWindowdc = GetWindowDC(m_hWnd);
	hBrush = CreateSolidBrush(0x000000);
	oldBrush = (HBRUSH)SelectObject(hWindowdc, hBrush);

	Main::InitSocket();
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
			if (Main::pShareProps && Main::EnableModifyVideoStream)
				videoplayer->SetVideoSize(Main::EnableModifyVideoStream ? Main::pShareProps->Width : 0, Main::EnableModifyVideoStream ? Main::pShareProps->Height : 0);
			break;
		}
		case WM_SIZE: {
			if (videoplayer && ModifyVideo_Priview && ModifyVideo_Priview->IsVisible()) {
				const int width = ModifyVideo_Priview->GetWidth();   // 容器宽
				const int height = ModifyVideo_Priview->GetHeight();  // 容器高
				DWORD scrw = 0, scrh = 0;
				win32::GetScreenSizeByEnum(&scrw, &scrh);             // 内容宽高
				if (!width || !height || !scrh || !scrw) break;

				const double containerAspect = static_cast<double>(width) / height;
				const double contentAspect = static_cast<double>(scrw) / scrh;

				LONG marginLeft = 0, marginTop = 0, marginRight = 0, marginBottom = 0;

				if (contentAspect > containerAspect) {
					// 内容更宽：按容器宽度铺满 → 上下留黑边 (letterbox)
					LONG scaledHeight = static_cast<LONG>(width / contentAspect);
					LONG marginV = (height - scaledHeight) / 2;
					marginTop = marginBottom = marginV;
				}
				else {
					// 内容更高/更窄：按容器高度铺满 → 左右留黑边 (pillarbox)
					LONG scaledWidth = static_cast<LONG>(height * contentAspect);
					LONG marginH = (width - scaledWidth) / 2;
					marginLeft = marginRight = marginH;
				}

				videoplayer->SetMargin({ marginLeft, marginTop, marginRight, marginBottom });
			}
			break;
		}
		case WM_SHOWWINDOW: {
			win32::SetWindowDisplayAffinityEx(m_hWnd, false);
			win32::SetWindowDisplayAffinityEx(m_hWnd, Main::DontCapture);
			break;
		}
		case WM_DESTROY: {
			::PostQuitMessage(0);
			break;
		}
		case WM_NCCALCSIZE: {
			if (wParam != TRUE) break;
			if (IsZoomed(m_hWnd)) break;
			NCCALCSIZE_PARAMS* pParams = (NCCALCSIZE_PARAMS*)lParam;
			pParams->rgrc[0].left += (7 + ((Winver <= 9908) ? 1 : 0));
			pParams->rgrc[0].top += 1;
			pParams->rgrc[0].right -= (7 + ((Winver <= 9908) ? 1 : 0));
			pParams->rgrc[0].bottom -= (7 + ((Winver <= 9908) ? 1 : 0));
			break;
		}
		case WM_NCHITTEST: {
			if (IsZoomed(m_hWnd)) break;
			POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) }; // 鼠标坐标（屏幕坐标，含负值：左侧/上方副屏）
			RECT rc;
			GetWindowRect(m_hWnd, &rc);
			if (!PtInRect(&rc, pt)) break; // 鼠标不在窗口内部

			const int iSizingWidth = 7; // “调节区”的厚度（单位：像素）
			const bool bLeft = pt.x < rc.left + iSizingWidth, bRight = pt.x >= rc.right - iSizingWidth;
			const bool bTop = pt.y < rc.top + iSizingWidth, bBottom = pt.y >= rc.bottom - iSizingWidth;

			// 落在左右调节区时，再按上下区分四角（角优先于边）
			if (bLeft || bRight) {
				return bLeft ? (bTop ? HTTOPLEFT : bBottom ? HTBOTTOMLEFT : HTLEFT)
							 : (bTop ? HTTOPRIGHT : bBottom ? HTBOTTOMRIGHT : HTRIGHT);
			}
			if (bTop) return HTTOP;
			if (bBottom) return HTBOTTOM;
			break;
		}
		case WM_TIMER: {
			break;
		}
		case WM_NCPAINT: {
			if (Winver > 9908) break;
			RECT rc{ 0 };
			GetWindowRect(m_hWnd, &rc); // 整个窗口的矩形（窗口 DC 的原点就在窗口左上角）
			const int width = rc.right - rc.left;
			const int height = rc.bottom - rc.top;
			PatBlt(hWindowdc, 0, 0, width, 7, PATCOPY);          // 上边框 1px
			PatBlt(hWindowdc, 0, height - 8, width, 8, PATCOPY); // 下边框 7px
			PatBlt(hWindowdc, 0, 0, 8, height, PATCOPY);         // 左边框 7px
			PatBlt(hWindowdc, width - 8, 0, 8, height, PATCOPY); // 右边框 7px
			return 0;
		}
		case WM_ADDPROCESSITEM: {
			if (!wParam) return 1;
			auto* ProcessInfo_ = (std::vector<ProcessInfo>*)wParam;
			if (lParam != (LPARAM)this || !BasicPage_SelProc) {
				FreeProcessInfoList(ProcessInfo_); // 消息无人接管也要释放，含每条 DescriptionInfo
				return 1;
			}
			while (ProcessInfo_->size() < (std::size_t)BasicPage_SelProc->GetCount())
				BasicPage_SelProc->RemoveAt(BasicPage_SelProc->GetCount() - 1);
			while (ProcessInfo_->size() > (std::size_t)BasicPage_SelProc->GetCount()) {
				auto* Item = AddCustomItem<CustomCheckVBox>(BasicPage_SelProc, EVENT(HandleBasicItemClick_SelProc, CtrlEventArgs&));
				Item->SetDataID(L"PROCESS_ITEM");
				Item->SetFixedHeight(48);
				Item->SetClass(L"ListItem");
				auto* ItemContent = AddCustomItem<CustomCommonItem>(Item, nullptr);
				ItemContent->SetMargin({ 8, 4, 8, 4 });
			}
			for (std::size_t i = 0; i < ProcessInfo_->size(); ++i) {
				auto* Item = dynamic_cast<CustomCheckVBox*>(BasicPage_SelProc->GetItemAt(i));
				if (!Item || Item->GetCount() < 1) continue;
				auto* ItemContent = dynamic_cast<CustomCommonItem*>(Item->GetItemAt(0));
				SelProcAddItem(Item, ItemContent, &ProcessInfo_->at(i));
			}
			FreeProcessInfoList(ProcessInfo_); // 连同每条 DescriptionInfo 一起释放
   			return 0;
   		}
		case WM_CLOSE: {
			break;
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
			if (!videoplayer->GetVideoDC()) break;
			videoplayer->Invalidate();
			break;
		}
		case WM_ONFETCHDEVICE: {
			if (lParam == 1 && wParam == (WPARAM)this) {
				DeviceListScanning = false;
				if (DeviceList_Refushbtn) DeviceList_Refushbtn->SetClass(L"Button ButtonText Iconreflush");
				break;
			}
			if (lParam != (LPARAM)this) break;
			if (!DeviceList) break;
			std::wstring text;
			win32::MBCSToUnicode(InetNumberToString(wParam), text);
			CheckHBox* item = new CheckHBox;
			DeviceList->AddAt(item, DeviceList->GetCount() - 1);
			item->SetTextStyle(DT_LEFT | DT_VCENTER | DT_SINGLELINE);
			item->SetClass(L"ListItem Content");
			item->SetFixedHeight(26);
			item->SetText(text);
			DeviceList_Data* itemdata = new DeviceList_Data;
			itemdata->SetParent(item);
			itemdata->SetIndex(DeviceList->GetCount() - 1 /* 添加IP地址按钮 */ - 1 /* 从0开始计数 */);
			itemdata->SetEvent(EVENT(HandleAdvanceItemClick_DeviceList, EventArgs*));
			item->SetUserDataBase(itemdata);
			item->AttachMouseEnter(EVENT(HandleAdvanceItemClick_DeviceList, EventArgs*));
			item->AttachMouseLeave(EVENT(HandleAdvanceItemClick_DeviceList, EventArgs*));
		}
	}
	return WindowImplBase::HandleMessage(uMsg, wParam, lParam);
}
LRESULT MainWindow::OnNcActivate(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled) {
	if (Winver > 9908 && title)
		title->SetBkColor(wParam == TRUE ? L"ThemeTransparent14" : L"ThemeTransparent10");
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
	pPageManager = new PageManager(pTab);
	if (!pPageManager) return false;
	/* 页面：控件全部由 Main.xml 声明，这里只做绑定 */
	SettingPage = pPageManager->GetPage(StrSettingPage, Find<ListContainerElement>(L"TAB_SETTING_PAGE"));
	BasicPage = pPageManager->GetPage(StrBasicPage, Find<ListContainerElement>(L"TAB_BASICFEATURE_PAGE"));
	HackerPage = pPageManager->GetPage(StrAdvacePage, Find<ListContainerElement>(L"TAB_HACKFEATURE_PAGE"));
	if (!SettingPage || !BasicPage || !HackerPage) return false;

	SettingPage->AddChild(Find<Control>(L"TitleSetting"), Find<Control>(L"ContentSetting"));
	BasicPage->AddChild(Find<Control>(L"TitleBasic"), Find<Control>(L"ContentBasic"));
	BasicPage->AddChild(Find<Control>(L"TitleSelectProcess"), Find<Control>(L"SelProcList"));
	HackerPage->AddChild(Find<Control>(L"TitleHacker"), Find<Control>(L"ContentHacker"));
	
	/* 需要在运行期改属性/取值的控件 */
	BasicPage_SelProc = Find<ListBox>(L"SelProcList");
	SearchBoxProcess = Find<RichEdit>(L"EDIT_SEARCHBOX");
	pFilterCheckedProcesses = Find<CustomCombo>(L"cbFilterCheckedProcesses");
	pFilterCheckedProcstitle = Find<Label>(L"FilterCheckedProcesses_title");
	FiltedProcesses_group = Find<VBox>(L"FilterCheckedProcesses_group");
	FilterProcesses_list = Find<ListBox>(L"FilterCheckedProcesses_Filter");
	pOpenProcessButton = Find<CustomButton>(L"BtnSelectProcess");
	pOpenVideoFileButton = Find<CustomButton>(L"BtnOpenVideoFile");
	pHidehKey = Find<CustomhKeyPanel>(L"hKeyHide");
	pShowhKey = Find<CustomhKeyPanel>(L"hKeyShow");
	ModifyVideo_Priview = Find<VBox>(L"ModifyVideoPriview");
	videoplayer = Find<VideoPlayerControl>(L"VideoPlayerView");
	DeviceList = Find<ListBox>(L"DEVICELIST");
	DeviceList_Refushbtn = Find<Button>(L"DEVICELIST_REFUSHBTN");
	DeviceList_searchbox = Find<RichEdit>(L"DEVICELIST_SEARCHEDIT");
	DeviceList_addipbtn = Find<Button>(L"AddItemControl");

	rppagetab = Find<CheckBox>(L"remote_power_tab");
	rppage = Find<VBox>(L"remote_power_page");
	rpfgroup_time = Find<HBox>(L"remote_power_friendly_group_time");
	rpfgroup_time_edit = Find<RichEdit>(L"EDIT_REMOTE_POWERTIME");
	rpfgroup_tip = Find<HBox>(L"remote_power_friendly_group_tip");
	rpfgroup_tip_edit = Find<RichEdit>(L"EDIT_REMOTE_POWERTIP");
	rpfgroup_check = Find<CheckBox>(L"remote_power_friendly");

	rmpagetab = Find<CheckBox>(L"remote_message_tab");
	rmpage = Find<VBox>(L"remote_message_page");
	rmmsgedit = Find<RichEdit>(L"remote_msg_edit");

	rcpagetab = Find<CheckBox>(L"remote_command_tab");
	rcpage = Find<VBox>(L"remote_command_page");
	rccmdedit = Find<RichEdit>(L"remote_cmd_edit");

	if (!BasicPage_SelProc			||
		!SearchBoxProcess			||
		!pFilterCheckedProcesses	||
		!pFilterCheckedProcstitle	||
		!FiltedProcesses_group		||
		!FilterProcesses_list		||
		!pHidehKey					||
		!pShowhKey					||
		!videoplayer				||
		!ModifyVideo_Priview		||
		!rpfgroup_time				||
		!rpfgroup_tip				||
		!rpfgroup_check				||
		!rpfgroup_time_edit			||
		!rpfgroup_tip_edit			||
		!rppagetab					||
		!rppage						||
		!rmpagetab					||
		!rmpage						||
		!rmmsgedit					||
		!rcpagetab					||
		!rcpage						||
		!rccmdedit					//||
		)
		return false;
	/* 热键项绑定的目标热键对象 */
	pHidehKey->SetDesthKey(&Main::HidehKey);
	pShowhKey->SetDesthKey(&Main::ShowhKey);

	/* 复合项事件：同一页内的复合项共用一个回调，用自身 dataid 区分具体功能 */
	AttachItemEvent(Find<Box>(L"ContentSetting"), EVENT(HandleSettingItemClick, CtrlEventArgs&));
	AttachItemEvent(Find<Box>(L"ContentBasic"), EVENT(HandleBasicItemClick, CtrlEventArgs&));
	AttachItemEvent(Find<Box>(L"ContentHacker"), EVENT(HandleAdvanceItemClick, CtrlEventArgs&));

	/* 标题栏事件（返回按钮） */
	if (auto* TitleSelectProcess = Find<CustomTitleBar>(L"TitleSelectProcess"))
		TitleSelectProcess->SetEvent(EVENT(HandleBasicItemClick, CtrlEventArgs&));
	
	/* 普通 duilib 控件事件 */
	if (auto* BtnAutoSelect = Find<Button>(L"BTN_AUTOSELECT"))
		BtnAutoSelect->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
	if (SearchBoxProcess)
		SearchBoxProcess->AttachTextChange(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
	if (DeviceList_Refushbtn)
		DeviceList_Refushbtn->AttachClick(EVENT(HandleAdvanceItemClick_RightView, EventArgs*));
	if (DeviceList_searchbox)
		DeviceList_searchbox->AttachTextChange(EVENT(HandleAdvanceItemClick_RightView, EventArgs*));
	if (rpfgroup_time_edit)
		rpfgroup_time_edit->AttachKillFocus(EVENT(HandleAdvanceItemClick_RemotePower, EventArgs*));
	if (DeviceList_addipbtn)
		DeviceList_addipbtn->AttachClick(EVENT(HandleAdvanceItemClick_DeviceList, EventArgs*));
	if (rpfgroup_check) {
		rpfgroup_check->AttachSelect(EVENT(HandleAdvanceItemClick_RemotePower, EventArgs*));
		rpfgroup_check->AttachUnSelect(EVENT(HandleAdvanceItemClick_RemotePower, EventArgs*));
	}

	if (rppagetab) {
		rppagetab->AttachSelect(EVENT(HandleAdvanceItemClick_RemoteFuncTab, EventArgs*));
		rppagetab->AttachUnSelect(EVENT(HandleAdvanceItemClick_RemoteFuncTab, EventArgs*));
	}
	if (rmpagetab) {
		rmpagetab->AttachSelect(EVENT(HandleAdvanceItemClick_RemoteFuncTab, EventArgs*));
		rmpagetab->AttachUnSelect(EVENT(HandleAdvanceItemClick_RemoteFuncTab, EventArgs*));
	}
	if (rcpagetab) {
		rcpagetab->AttachSelect(EVENT(HandleAdvanceItemClick_RemoteFuncTab, EventArgs*));
		rcpagetab->AttachUnSelect(EVENT(HandleAdvanceItemClick_RemoteFuncTab, EventArgs*));
	}

	for (const wchar_t* Name : { L"REMOTE_SHUTDOWN", L"REMOTE_REBOOT", L"REMOTE_CLOSEPROGRAM", L"REMOTE_LOCKINPUT", L"REMOTE_SENDMSG", L"REMOTE_SENDCMD" }) {
		if (auto* Button_ = Find<Button>(Name))
			Button_->AttachClick(EVENT(HandleAdvanceItemClick_RemotePack, EventArgs*));
	}
	
	/* 先隐藏所有页面，避免多个页面同时显示；再显示默认页面 */
	for (Page* Page_ : { SettingPage, BasicPage, HackerPage }) Page_->SetVisible(false);
	
	RefushDisplayPID();
	pPageManager->SelectPage(StrBasicPage);
	BasicPage->SelectChildPage(0);
	return true;
}
void MainWindow::RefushDisplayPID() {
	if (!pOpenProcessButton) return;
	std::wstring BtnText = _TT(Main::TargetPID ? L"TITLE_UNSELECT" : L"TITLE_SELECT");
	std::wstring Title = _TT(L"FEATURE_SELECTPROCESS_CONTENT");
	std::wstring ProcessName = win32::GetProcessName(Main::TargetPID);
	if (ProcessName.empty()) ProcessName = L"无";
	StringReplaceAll(L"%Process", ProcessName, Title);
	pOpenProcessButton->SetContentText(Title);
	pOpenProcessButton->SetButtonText(BtnText);
}
bool MainWindow::HandleSettingItemClick(CtrlEventArgs& args) {
	Control* Ctrl = args.GetControl();
	if (!Ctrl) return false;
	const std::wstring DataID = Ctrl->GetDataID();
	if (DataID == _DontCaptureScreen) {
		return WithSwitch(args, [](bool v) { Main::SetDontCapture(v); return true; });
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
		if (!Switch || !pShowhKey) return false;
		Main::UseDifferenthKey = Switch->Check();
		pShowhKey->SetVisible(Main::UseDifferenthKey);
		return true;
	}
	else if (DataID == _hKeyHide) {
		if (!AsCtrl<CustomhKeyPanel>(args, TypeCustomhKeyPanel)) return false;
		if (pShowhKey) pShowhKey->KillFocus();
		return true;
	}
	else if (DataID == _hKeyShow) {
		if (!AsCtrl<CustomhKeyPanel>(args, TypeCustomhKeyPanel)) return false;
		if (pHidehKey) pHidehKey->KillFocus();
		return true;
	}
	return false;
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
		if (pOpenVideoFileButton) pOpenVideoFileButton->SetVisible(c->Check());
		if (ModifyVideo_Priview) ModifyVideo_Priview->SetVisible(c->Check());
		if (!Main::Injected || !Main::pShareProps || !Main::hVideoFrameDC || !Main::hVideoFrame) {
			MessageBoxW(m_hWnd, L"没有注入控制端，该功能无法使用", _TT(L"TITLE_MBINFO").c_str(), MB_ICONWARNING);
			return false;
		}
		videoplayer->SetVideoDC(Main::hVideoFrameDC);
		videoplayer->SetVideoSize(Main::pShareProps->Width, Main::pShareProps->Height);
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
		fcpsmode cursel = (fcpsmode)c->GetComboCurSel();
		bool ret = Main::SetFilterCheckedProcessesMode(cursel);
		FiltedProcesses_group->SetVisible(cursel == fcpsmode::HideAll || cursel == fcpsmode::ShowAll);
		if (cursel == fcpsmode::HideList)
			pFilterCheckedProcstitle->SetText(L"教师端将不显示下列进程。");
		else if (cursel == fcpsmode::ShowList)
			pFilterCheckedProcstitle->SetText(L"教师端将只显示下列进程。");
		return ret;
	}
	else if (DataID == L"FEATURE_SELECTPROCESS_BACK") {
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
		if (!BasicPage_SelProc) return false;
		const int Count = BasicPage_SelProc->GetCount();
		for (int i = 0; i < Count; ++i) {
			auto* Item = dynamic_cast<CustomCheckVBox*>(BasicPage_SelProc->GetItemAt(i));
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
bool MainWindow::HandleBasicItemClick_SelProc(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	if (Tag == L"BTN_AUTOSELECT") {
		bool ret = UserScriptBridge::AutoLoadControlerProcess();
		delete ThreadFetchProcess;
		ThreadFetchProcess = nullptr;
		if (ret) {
			BasicPage->SelectChildPage(0);
			RefushDisplayPID();
		}
		return ret;
	}
	else if (Tag == L"EDIT_SEARCHBOX") {
		if (!SearchBoxProcess) return false;
		std::lock_guard<std::mutex> lock(SearchProc_mtx); // 与抓取线程读取 SearchProc 互斥
		SearchProc = SearchBoxProcess->GetText();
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
	if (Tag == L"DEVICELIST_REFUSHBTN") {
		// 扫描期间按钮显示为“取消”：只请求停止，按钮与状态由完成消息恢复
		if (DeviceListScanning)
			cancelFlag->store(true, std::memory_order_release);
		else
			RefushDeviceList();
	}
	else if (Tag == L"DEVICELIST_SEARCHEDIT") {
		if (!DeviceList_searchbox) return false;
		std::lock_guard<std::mutex> lock(SearchDevice_mtx); // 与抓取线程读取 SearchDevice 互斥
		SearchDevice = DeviceList_searchbox->GetText();
		LowerString(SearchDevice);
		FilterDevices();
		return true;
	}
	return false;
}
bool MainWindow::HandleAdvanceItemClick_DeviceList(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	if (DeviceList_Data* itemdata = dynamic_cast<DeviceList_Data*>(args->pSender->GetUserDataBase())) {
		if (args->Type == kEventMouseEnter)
			itemdata->SetVisible(true);
		else if (args->Type == kEventMouseLeave) {
			if (*itemdata != FindControl(args->ptMouse))
				itemdata->SetVisible(false);
		}
		else if (args->Type == kEventClick) {
			if (args->lParam == DeviceList_Data::BtnDelete) {
				DeviceInfodata.erase(DeviceInfodata.begin() + itemdata->GetIndex());
				args->pSender->GetParent()->Remove(args->pSender);
			}
			else if (args->lParam == DeviceList_Data::BtnEdit) {
				if (itemdata->IsDoingEdit())
					itemdata->RemoveEdit();
				else
					itemdata->DoEdit();
			}
		}
		else if (args->Type == kEventKillFocus) {
			if (args->lParam == DeviceList_Data::EditEdit) {
				std::string szip;
				win32::UnicodeToMBCS(itemdata->GetEditText(), szip);
				if (!IsIPv4Valid(szip)) {
					MessageBoxW(Main::hWnd, L"IP地址格式不正确。", L"参数错误", MB_OK | MB_ICONERROR);
					itemdata->FocusEdit();
					return true;
				}
				DWORD dwip = InetStringToNumber(szip);
				DeviceInfodata[itemdata->GetIndex()].ipaddr = dwip;
				itemdata->ApplyEdit();
			}
		}
		return true;
	}
	else if (Tag == L"AddItemControl") {
		OnHostAlive(NULL);
	}
	return true;
}
bool MainWindow::HandleAdvanceItemClick_RemoteFuncTab(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	if (args->pSender != rppagetab) rppagetab->Selected(Tag == L"remote_power_tab");
	if (args->pSender != rmpagetab) rmpagetab->Selected(Tag == L"remote_message_tab");
	if (args->pSender != rcpagetab) rcpagetab->Selected(Tag == L"remote_command_tab");
	rppage->SetVisible(Tag == L"remote_power_tab");
	rmpage->SetVisible(Tag == L"remote_message_tab");
	rcpage->SetVisible(Tag == L"remote_command_tab");
	return true; 
}
bool MainWindow::HandleAdvanceItemClick_RemotePower(EventArgs* args) {
	if (!args || !args->pSender) return false;
	std::wstring Tag = args->pSender->GetName();
	if (Tag == L"remote_power_friendly") {
		IsUseFriendlymode = rpfgroup_check->IsSelected();
		rpfgroup_time->SetVisible(IsUseFriendlymode);
		rpfgroup_tip->SetVisible(IsUseFriendlymode);
	}
	else if (Tag == L"EDIT_REMOTE_POWERTIME") {
		if (args->Type != kEventKillFocus) return false;
		std::wstring szVal = rpfgroup_time_edit->GetText();
		RemoveZero(szVal);
		if (szVal.empty()) szVal = L"0";
		rpfgroup_time_edit->SetText(szVal);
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
		rpfgroup_time_edit->SetText(L"0");
		MessageBoxW(Main::hWnd, L"您只能在此项输入数字。", L"参数错误", MB_OK | MB_ICONERROR);
		return false;
	__OutOfRange:
		rpfgroup_time_edit->SetText(L"0");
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
		if (!DeviceList || DeviceList->GetCount() != DeviceInfodata.size() + 1)
			return true;
		for (int i = 0; i < DeviceList->GetCount() - 1; ++i) {
			CheckHBox* item = (CheckHBox*)DeviceList->GetItemAt(i);
			if (!item) continue;
			if (!item->IsSelected()) continue;
			{
				std::lock_guard<std::mutex> filterLock(DeviceInfodata_mtx);
				DWORD ip = DeviceInfodata[i].ipaddr;
				if (Tag == L"REMOTE_SHUTDOWN") {
					IsUseFriendlymode
						? Main::SendRemoteShutdown(ip, Main::Mythware::ShutDown, rpfgroup_tip_edit->GetText(), rpftime)
						: Main::SendRemoteShutdown(ip, Main::Mythware::ShutDown);
				}
				else if (Tag == L"REMOTE_REBOOT") {
					IsUseFriendlymode
						? Main::SendRemoteShutdown(ip, Main::Mythware::Reboot, rpfgroup_tip_edit->GetText(), rpftime)
						: Main::SendRemoteShutdown(ip, Main::Mythware::Reboot);
				}
				else if (Tag == L"REMOTE_CLOSEPROGRAM") {
					IsUseFriendlymode
						? Main::SendRemoteShutdown(ip, Main::Mythware::CloseWindow, rpfgroup_tip_edit->GetText(), rpftime)
						: Main::SendRemoteShutdown(ip, Main::Mythware::CloseWindow);
				}
				else if (Tag == L"REMOTE_LOCKINPUT") {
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
				else if (Tag == L"REMOTE_SENDMSG") {
					Main::SendCOMDChat(ip, rmmsgedit->GetText());
				}
				else if (Tag == L"REMOTE_SENDCMD") {
					std::wstring program;
					std::wstring szargs;
					SplitCmdLine(rccmdedit->GetText(), &program, &szargs);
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
	if (pShowhKey) pShowhKey->SetVisible(USEDIFFERENTHKEY);
}
bool MainWindow::ShowOpenVideoDialog() {
	size_t length = MAX_PATH * sizeof(WCHAR) * 4;
	PWCH szBuffer = (PWCH)malloc(length);
	if (!szBuffer) return false;
	szBuffer[0] = L'\0';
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
	bool ret = UserScriptBridge::OpenVideo(szBuffer);
	free(szBuffer);
	if (ret) {
		if (!Main::pShareProps) goto l1;
		videoplayer->SetVideoSize(Main::EnableModifyVideoStream ? Main::pShareProps->Width : 0, Main::EnableModifyVideoStream ? Main::pShareProps->Height : 0);
		videoplayer->SetVideoDC(Main::EnableModifyVideoStream ? Main::hVideoFrameDC : 0);
		return true;
	}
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
	spImageInfo imageInfo = std::make_shared<ImageInfo>();
	imageInfo->sImageFullPath = path;
	imageInfo->nX = GetSystemMetrics(SM_CXICON);
	imageInfo->nY = imageInfo->nX;
	imageInfo->SetAlpha(true);
	imageInfo->PushBackHBitmap(hbm);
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
	if (!DeviceList || !DeviceList_Refushbtn) return;
	std::vector<IpAddressMask> ipaddr;
	if (!GetIpAddressListWithMask(ipaddr)) return;
	DeviceInfodata.clear();
	for (DWORD i = 0; i < DeviceList->GetCount(); ++i) {
		if (DeviceList->GetItemAt(0)->GetName() != L"AddItemControl")
			DeviceList->RemoveAt(0);
	}
	DeviceList_Refushbtn->SetClass(L"Button ButtonText IconCancel");
	cancelFlag->store(false, std::memory_order_release);   // 每次扫描用一份干净的取消标志
	DeviceListScanning = true;
	ScanSubnet(ipaddr[0].ip, ipaddr[0].netmask, EVENT(OnHostAlive, uint32_t), EVENT(OnComplete, bool), 0, cancelFlag);
}
void MainWindow::OnHostAlive(uint32_t ip) {
	std::lock_guard<std::mutex> lock(DeviceInfodata_mtx);
	std::wstring hostname;
	win32::MBCSToUnicode(GetHostname(ip), hostname);
	DeviceInfodata.push_back({ ip , hostname });
	PostMessageW(WM_ONFETCHDEVICE, (WPARAM)ip, (LPARAM)this);
}
void MainWindow::OnComplete(bool ok) {
	PostMessageW(WM_ONFETCHDEVICE, (WPARAM)this, (LPARAM)1);
}
void MainWindow::FilterDevices() {
	if (!DeviceList) return;
	std::lock_guard<std::mutex> lock(SearchProc_mtx); // 与抓取线程读取 SearchProc 互斥
	for (int i = 0; i < DeviceList->GetCount(); ++i) {
		CheckBox* item = (CheckBox*)DeviceList->GetItemAt(i);
		if (!item) continue;
		if (SearchDevice.empty()) {
			item->SetVisible(true);
			continue;
		}
		std::wstring text = item->GetText();
		LowerString(text);
		item->SetVisible(text.find(SearchDevice) != std::wstring::npos);
	}
}

DeviceList_Data::DeviceList_Data(DWORD index)
	: DeleteBtn(new Button), EditBtn(new Button), Parent(nullptr), Index(0)
	, space(new Control), Edit(nullptr){ };
void DeviceList_Data::SetEvent(EventCallback callback) {
	callback_ = std::move(callback);
}
void DeviceList_Data::SetIndex(DWORD index) {
	Index = index;
}
bool DeviceList_Data::SetParent(CheckHBox* c) {
	if (!c) return false;
	if (c->Add(space) && c->Add(EditBtn) && c->Add(DeleteBtn))
		Parent = c;
	else return false;
	space->SetMinWidth(DUI_LENGTH_STRETCH);
	DeleteBtn->SetClass(L"Button IconClear");
	DeleteBtn->SetFixedWidth(26);
	DeleteBtn->SetFixedHeight(26);
	DeleteBtn->AttachClick(EVENT(OnEvent, EventArgs*));
	DeleteBtn->AttachMouseEnter(EVENT(OnEvent, EventArgs*));
	DeleteBtn->AttachMouseLeave(EVENT(OnEvent, EventArgs*));
	EditBtn->SetClass(L"Button IconEdit");
	EditBtn->SetFixedWidth(26);
	EditBtn->SetFixedHeight(26);
	EditBtn->AttachClick(EVENT(OnEvent, EventArgs*));
	EditBtn->AttachMouseEnter(EVENT(OnEvent, EventArgs*));
	EditBtn->AttachMouseLeave(EVENT(OnEvent, EventArgs*));
	space->AttachMouseEnter(EVENT(OnEvent, EventArgs*));
	space->AttachMouseLeave(EVENT(OnEvent, EventArgs*));
	SetVisible(false);
	return true;
}
void DeviceList_Data::SetVisible(bool v) {
	DeleteBtn->SetVisible(v);
	EditBtn->SetVisible(v);
}
void DeviceList_Data::DoEdit() {
	if (Edit) return;
	Edit = new RichEdit;
	Parent->AddAt(Edit, 0);
	Edit->SetBkColor(0xFFFFFFFF);
	Edit->SetText(Parent->GetText());
	Edit->SetVerAlignType(kVerAlignCenter);
	Edit->AttachKillFocus(EVENT(OnEvent, EventArgs*));
	Edit->AttachMouseEnter(EVENT(OnEvent, EventArgs*));
	Edit->AttachMouseLeave(EVENT(OnEvent, EventArgs*));
	Edit->SetFocus();
	EditBtn->SetClass(L"Button IconCancel");
	space->SetVisible(false);
}
bool DeviceList_Data::IsDoingEdit() {
	return Edit;
}
void DeviceList_Data::FocusEdit() {
	Edit->SetFocus();
}
void DeviceList_Data::ApplyEdit() {
	Parent->SetText(Edit->GetText());
	RemoveEdit();
}
void DeviceList_Data::RemoveEdit() {
	Edit->GetParent()->Remove(Edit);
	space->SetVisible(true);
	Edit = nullptr;
	EditBtn->SetClass(L"Button IconEdit");
}
bool DeviceList_Data::OnEvent(EventArgs* args) {
	args->wParam = Index;
	if (args->pSender == DeleteBtn)
		args->lParam = BtnDelete;
	else if (args->pSender == EditBtn)
		args->lParam = BtnEdit;
	else if (args->pSender == space)
		args->lParam = Controlspace;
	else if (args->pSender == Edit)
		args->lParam = EditEdit;
	else return true;
	args->pSender = Parent;
	if (callback_) return callback_(args);
}
DWORD DeviceList_Data::GetIndex() const {
	return Index;
}
std::wstring DeviceList_Data::GetEditText() const {
	return Edit->GetText();
}
bool DeviceList_Data::operator==(Control* c) {
	return c == DeleteBtn || c == EditBtn || c == space || c == Edit;
}
bool DeviceList_Data::operator!=(Control* c) {
	return c != DeleteBtn && c != EditBtn && c != space && c != Edit;
}

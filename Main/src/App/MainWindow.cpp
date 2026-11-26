#include "MainWindow.h"

#include "Script/UserScript.h"
#include "resources/resource.h"
#include "Core/utils/Tool.h"
#include "Core/main/main.h"
#include "Core/main/custom_util.h"
#include "Base/win32/dwm_util.h"
#include "Base/win32/process_util.h"
#include "Base/win32/path_util.h"
#include "Base/win32/picture_util.h"
#include "Base/win32/Shell_util.h"
#include "Base/win32/display_util.h"
#include "Base/win32/win_util.h"
#include "Base/file/file_util.h"
#include "Base/util/string_util.h"
#include "Pages/Pages.h"
#include "Bootstrap/AppGlobal.h"
#include "Common/UiHelper.h"

std::vector<PSYSTEM_PROCESS_INFORMATION> MainWindow::Processes;
std::mutex MainWindow::Processes_mtx;
std::map<std::wstring, ProcessDescriptionInfo*> MainWindow::ProcessDescriptionInfo_;
ProcessDescriptionInfo::ProcessDescriptionInfo(
	spImageInfo icon,
	std::wstring description,
	std::wstring icontext)
	: ProcessIcon(std::move(icon))
	, ProcessDescription(description)
	, ProcessIconText(icontext) {
}
ProcessDescriptionInfo::~ProcessDescriptionInfo() {
	ProcessIcon.reset();
}

MainWindow::MainWindow()
	: ClassName(GetRandomStringW(4))
{ }
MainWindow::~MainWindow() {
	delete ThreadFetchProcess; // 先停掉并 join 抓取线程，回调不会再访问本对象
	ThreadFetchProcess = nullptr;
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
void MainWindow::InitWindow() {
	UserScriptBridge::InitGlobalObjects();
	UserScriptBridge::AutoLoadControlerProcess();
	Main::hWnd = m_hWnd;
	pTab = (ListBox*)FindControl(L"Tab");
	pRightView = (VBox*)FindControl(L"RightView");
	title = (HBox*)FindControl(L"title");
	Winver = win32::GetWindowsVer();
	if (Winver <= 9908) {
		title->SetBkColor(L"");
		FindControl(L"titlebkg")->SetBkColor(L"");
	}
	InitDefaultSettings();
	InitElements();
	InitIcon();
	win32::DwmSetMargin(m_hWnd, 1, 1, 32, 1);
	hWindowdc = GetWindowDC(m_hWnd);
	hBrush = CreateSolidBrush(0x000000);
	oldBrush = (HBRUSH)SelectObject(hWindowdc, hBrush);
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
			while (ProcessInfo_->size() < BasicPage_SelProc->GetChildControlCount())
				BasicPage_SelProc->RemoveEndChildControl();
			while (ProcessInfo_->size() > BasicPage_SelProc->GetChildControlCount()) {
				auto* Item = MakeControl<CustomBaseItem>(L"", EVENT(HandleBasicItemClick_SelProc, CtrlEventArgs&), BoxType::TypeVBoxCheck);
				BasicPage_SelProc->AddChildControl(Item);
				Item->SetHeight(48);
				Item->SetClass(L"ListItem");
				auto* ItemContent = MakeControl<CustomCommonItem>(L"", nullptr, BoxType::TypeHBox, L"");
				Item->AddChildControl(ItemContent);
				ItemContent->SetMargin({ 8, 4, 8, 4 });
			}
			for (DWORD i = 0; i < ProcessInfo_->size(); ++i) {
				auto* Item = BasicPage_SelProc->GetChildControl(i);
				if (!Item || Item->GetChildControlCount() < 1) continue;
				auto* ItemContent = (CustomCommonItem*)Item->GetChildControl(0);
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

void MainWindow::InitSettingPage(Page* page) {
	CustomBaseItem* Child = nullptr;
	AddChildPage(page, L"TAB_SETTING_PAGE", false, &Child);
	AddItems<CustomSwitch>(Child, EVENT(HandleSettingItemClick, CtrlEventArgs&), { _DontCaptureScreen, _AllowOnTop, _UseDifferentKey }, BoxType::None, true);
	pHidehKey = AddItem<CustomhKeyPanel>(Child, _hKeyHide, EVENT(HandleSettingItemClick, CtrlEventArgs&), BoxType::None, _hKeyHide, &Main::HidehKey);
	pShowhKey = AddItem<CustomhKeyPanel>(Child, _hKeyShow, EVENT(HandleSettingItemClick, CtrlEventArgs&), BoxType::None, _hKeyShow, &Main::ShowhKey);
	AddItem<CustomButton>(Child, _StartBySYSTEM, EVENT(HandleSettingItemClick, CtrlEventArgs&), BoxType::None, _StartBySYSTEM, L"TITLE_RUN");
}
void MainWindow::InitBasicFeaturePage(Page* page) {
	/* 基本功能 - 主页面 */
	CustomBaseItem* Child = nullptr;
	AddChildPage(page, L"TAB_BASICFEATURE_PAGE", false, &Child);
	pOpenProcessButton = MakeControl<CustomButton>(_FeatureOpenProcess, EVENT(HandleBasicItemClick, CtrlEventArgs&), BoxType::None, _FeatureOpenProcess, L"TITLE_SELECT");
	Child->AddChildControl(pOpenProcessButton);
	auto* space = new Control;
	space->SetFixedHeight(16);
	Child->GetContainerControl()->Add(space);
	auto* Combo = AddItem<CustomCombo>(Child, _OnFulScreenWindowShow, EVENT(HandleBasicItemClick, CtrlEventArgs&), BoxType::None, _OnFulScreenWindowShow, L"TITLE_RUN");
	std::vector<std::wstring> ComboItems;
	StringTokenize(_TT(L"FEATURE_ONFULSCREENWINDOWSHOW_CONTENT_COMBO"), L" ", ComboItems);
	Combo->SetComboList(ComboItems);
	Combo->SetComboCurSel(0);
	AddItems<CustomSwitch>(Child, EVENT(HandleBasicItemClick, CtrlEventArgs&), {
		_DisableRemoteControl, _DisableBlockInput, _DisableRemoteRun, _DisableRemoteShutdown,
		_DisableControlerTopmost, _DisableCloseProgram, _DisableCheckProcesses, _ModifyVideoStream }, BoxType::None, false);
	pOpenVideoFileButton = MakeControl<CustomButton>(_OpenModifyVideoStreamFile, EVENT(HandleBasicItemClick, CtrlEventArgs&), BoxType::None, _OpenModifyVideoStreamFile, L"TITLE_OPEN");
	Child->AddChildControl(pOpenVideoFileButton);
	pOpenVideoFileButton->SetVisible(false);
	ModifyVideo_Priview = MakeControl<CustomBaseItem>(_ModifyVideoStreamPriview, EVENT(HandleBasicItemClick, CtrlEventArgs&), BoxType::TypeHBox);
	Child->AddChildControl(ModifyVideo_Priview);
	videoplayer = new VideoPlayerControl;
	ModifyVideo_Priview->GetContainerControl()->Add(videoplayer);
	videoplayer->SetName(L"VideoPlayerView");
	videoplayer->SetBkColor(L"TextDefault");
	ModifyVideo_Priview->SetHeight(MAX_VIDEOPRIVIEW_HEIGHT);
	ModifyVideo_Priview->SetVisible(false);
	AddItem<CustomSwitch>(Child, _PauseControler, EVENT(HandleBasicItemClick, CtrlEventArgs&), BoxType::None, _PauseControler, false);
	AddItem<CustomButton>(Child, _StopControlerService, EVENT(HandleBasicItemClick, CtrlEventArgs&), BoxType::None, _StopControlerService, L"TITLE_RUN");
	RefushDisplayPID();

	/* 基本功能 - 选择进程页面 */
	CustomTitleBar* Title = nullptr;
	Child = nullptr;
	AddChildPage(BasicPage, L"FEATURE_SELECTPROCESS", true, &Child, &Title);
	BasicPage_SelProc = Child;
	Title->SetEvent(EVENT(HandleBasicItemClick, CtrlEventArgs&));
	Title->SetTag(L"FEATURE_SELECTPROCESS_BACK");
	space = new Control;
	space->SetFixedWidth(8);
	Title->GetContainerControl()->Add(space);
	auto* button = new Button;
	button->SetFixedWidth(80);
	button->SetFixedHeight(26);
	button->SetClass(L"Button ButtonText");
	button->SetTextId(L"TITLE_AUTOSELECT");
	button->SetName(L"BTN_AUTOSELECT");
	button->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
	Title->GetContainerControl()->Add(button);
	Title->GetContainerControl()->Add(new Control);
	auto* searchbox = new RichEdit;
	searchbox->SetFixedWidth(200);
	searchbox->SetFixedHeight(26);
	searchbox->SetClass(L"Edit EditText");
	searchbox->SetWinStyle(ES_AUTOHSCROLL);
	searchbox->SetTextVerAlignType(kVerAlignCenter);
	searchbox->AttachTextChange(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
	searchbox->SetName(L"EDIT_SEARCHBOX");
	Title->GetContainerControl()->Add(searchbox);
	SearchBoxProcess = searchbox;
}
void MainWindow::InitHackerFeaturePage(Page* page) {
	CustomBaseItem* Child = nullptr;
	AddChildPage(page, L"TAB_HACKFEATURE_PAGE", false, &Child);
	auto* PortEdit = MakeControl<CustomEdit>(_SetPort, EVENT(HandleAdvanceItemClick, CtrlEventArgs&), BoxType::None, _SetPort, L"");
	Child->AddChildControl(PortEdit);
	PortEdit->SetInputType((EditBoxInputType)(EditBoxInputType::NoLetter | EditBoxInputType::NoOtherChar));
	PortEdit->SetEditContentText(L"4705");
	auto* workspace = MakeControl<CustomBaseItem>(_WorkSpace, EVENT(HandleAdvanceItemClick, CtrlEventArgs&), BoxType::TypeHBox);
	Child->AddChildControl(workspace);
	workspace->SetMargin({ 0, 0, 0, 0 });

	VBox* LeftView = new VBox;
	workspace->GetContainerControl()->Add(LeftView);
	VBox* RightView = new VBox;
	workspace->GetContainerControl()->Add(RightView);
	RightView->SetFixedWidth(160);
	HBox* DeviceList_toolbar = new HBox;
	RightView->Add(DeviceList_toolbar);
	DeviceList_toolbar->SetFixedHeight(32);
	ListBox* DeviceList = new ListBox;
	RightView->Add(DeviceList);
	DeviceList->SetClass(L"Group");
	DeviceList->SetName(L"DEVICELIST");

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

bool MainWindow::InitElements() {
	pPageManager = new PageManager(pTab, pRightView);
	/* 程序设置 */
	SettingPage = pPageManager->GetPage(StrSettingPage);
	SettingPage->SetTabItemTextId(L"TAB_SETTING_PAGE");
	InitSettingPage(SettingPage);
	/* 基本功能 */
	BasicPage = pPageManager->GetPage(StrBasicPage);
	BasicPage->SetTabItemTextId(L"TAB_BASICFEATURE_PAGE");
	InitBasicFeaturePage(BasicPage);	
	/* 高级功能 */
	HackerPage = pPageManager->GetPage(StrAdvacePage);
	HackerPage->SetTabItemTextId(L"TAB_HACKFEATURE_PAGE");
	InitHackerFeaturePage(HackerPage);
	
	{
		//	// 高级功能 - 主页面
		//	
		//	
		//	/* 高级功能 - 主页面 */ {
		//		// 高级功能 - 主页面 - 初始化
		//		ChildPage* Child = HackerPage->GetChildPage(ChildPageMain);
		//		if (!Child) return false;
		//		Child->SetTitleTextId(L"TAB_HACKFEATURE_PAGE");
		//		Child->SetEvent(OnFeatureClick);
		//		Child->SetBackButtonVisible(false);
		//		// 高级功能 - 主页面 - 其他功能
		//		CustomEdit* PortEdit = AppendItem(Child, CustomEdit, StrSetPort, EditSettingItem, L"FEATURE_SETPORT", L"");
		//		PortEdit->SetInputType((EditBoxInputType)(EditBoxInputType::NoLetter | EditBoxInputType::NoOtherChar));
		//		PortEdit->SetEditContentText(L"0");
		//		
		//		CustomBaseItem* HackFeatureView = AppendItemWithBoxType(Child, CustomBaseItem, StrMainWorkSpace, CardViewItem, L"", L"", BoxType::TypeHBox);
		//		HackFeatureView->SetClass(ItemStyle::Card);
		//		VBox* LeftView = (VBox*)HackFeatureView->AddChildControl((int)HackFeatureControlIDs::IDLeftView, new VBox);
		//		LeftView;
		//		{
		//			
		//			Button* BtnRemoteShutdown = new Button;
		//			LeftView->Add(BtnRemoteShutdown);
		//			BtnRemoteShutdown->SetClass(L"Button ButtonText");
		//			BtnRemoteShutdown->SetMargin(UiRect(0, 8, 0, 0));
		//			BtnRemoteShutdown->SetText(L"远程关机");
		//			BtnRemoteShutdown->SetFixedHeight(24);
		//			BtnRemoteShutdown->SetFixedWidth(DUI_LENGTH_STRETCH);
		//			Button* BtnRemoteReboot = new Button;
		//			LeftView->Add(BtnRemoteReboot);
		//			BtnRemoteReboot->SetClass(L"Button ButtonText");
		//			BtnRemoteReboot->SetMargin(UiRect(0, 8, 0, 0));
		//			BtnRemoteReboot->SetText(L"远程重启");
		//			BtnRemoteReboot->SetFixedHeight(24);
		//			BtnRemoteReboot->SetFixedWidth(DUI_LENGTH_STRETCH);
		//			Button* BtnRemoteCloseProgram = new Button;
		//			LeftView->Add(BtnRemoteCloseProgram);
		//			BtnRemoteCloseProgram->SetClass(L"Button ButtonText");
		//			BtnRemoteCloseProgram->SetMargin(UiRect(0, 8, 0, 0));
		//			BtnRemoteCloseProgram->SetText(L"远程关闭程序");
		//			BtnRemoteCloseProgram->SetFixedHeight(24);
		//			BtnRemoteCloseProgram->SetFixedWidth(DUI_LENGTH_STRETCH);
		//		}
		//		Box* RightView = (Box*)HackFeatureView->AddChildControl((int)HackFeatureControlIDs::IDRightView, new VBox);
		//		RightView->SetFixedWidth(128);
		//		
		//		HBox* Toolbar = new HBox;
		//		Toolbar->SetFixedHeight(24);
		//		RightView->Add(Toolbar);


		//		// 调用HackFeatureView->AddChildControl(pControl)；然后对返回值操作，并设置宏/工具函数设置样式、初始化设置

		//		Child->AddSplitSpaceControl();
		//	}
	}

	pPageManager->SelectPage(1);
	BasicPage->SelectChildPage(0);
	return true;
}
bool MainWindow::HandleSettingItemClick(CtrlEventArgs& args) {
	std::wstring Tag = args.EventCtrl->GetTag();
	if (Tag == _DontCaptureScreen) {
		return WithSwitch(args, [](bool v) { Main::SetDontCapture(v); return true; });
	}
	else if (Tag == _AllowOnTop) {
		return WithSwitch(args, [](bool v) { Main::SetSelfAllowTop(v); return true; });
	}
	else if (Tag == _StartBySYSTEM) {
		if (!AsCtrl<CustomButton>(args, TypeCustomButton)) return false;
		bool ret = Main::StartBySystem();
		if (ret) ::SendMessageW(m_hWnd, WM_CLOSE, NULL, NULL);
		else MessageBoxW(m_hWnd, (L"提权没有成功，原因：" + win32::GetLastErrorStringW()).c_str(), _TT(L"TITLE_ERROR").c_str(), MB_ICONERROR);
		return ret;
	}
	else if (Tag == _UseDifferentKey) {
		if (!AsCtrl<CustomSwitch>(args, TypeCustomSwitch)) return false;
		if (!pShowhKey) return false;
		Main::UseDifferenthKey = ((CustomSwitch*)args.EventCtrl)->Check();
		pShowhKey->SetVisible(Main::UseDifferenthKey);
		return true;
	}
	else if (Tag == _hKeyHide) {
		if (!AsCtrl<CustomhKeyPanel>(args, TypeCustomhKeyPanel)) return false;
		pShowhKey->KillFocus();
		return true;
	}
	else if (Tag == _hKeyShow) {
		if (!AsCtrl<CustomhKeyPanel>(args, TypeCustomhKeyPanel)) return false;
		pHidehKey->KillFocus();
		return true;
	}
	return false;
}
bool MainWindow::HandleBasicItemClick(CtrlEventArgs& args) {
	std::wstring Tag = args.EventCtrl->GetTag();
	if (Tag == _FeatureOpenProcess) {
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
	else if (Tag == _OnFulScreenWindowShow) {
		auto* c = AsCtrl<CustomCombo>(args, TypeCustomCombo);
		if (!c) return false;
		Main::SetOnFullScreenWindowShow(c->GetComboCurSel());
		return true;
	}
	else if (Tag == _OpenModifyVideoStreamFile) {
		ShowOpenVideoDialog();
		return true;
	}
	else if (Tag == _DisableRemoteControl) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetFeatureofControler(Main::FeatureType::DisableRemoteControl, c->Check());
		return true;
	}
	else if (Tag == _DisableBlockInput) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetFeatureofControler(Main::FeatureType::DisableBlockInput, c->Check());
		return true;
	}
	else if (Tag == _DisableRemoteRun) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetFeatureofControler(Main::FeatureType::DisableRemoteRun, c->Check());
		return true;
	}
	else if (Tag == _DisableRemoteShutdown) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetFeatureofControler(Main::FeatureType::DisableRemoteShutdown, c->Check());
		return true;
	}
	else if (Tag == _DisableControlerTopmost) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetFeatureofControler(Main::FeatureType::DisableControlerTopmost, c->Check());
		return true;
	}
	else if (Tag == _DisableCloseProgram) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetFeatureofControler(Main::FeatureType::DisableCloseProgram, c->Check());
		return true;
	}
	else if (Tag == _DisableCheckProcesses) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetFeatureofControler(Main::FeatureType::DisableCheckProcesses, c->Check());
		return true;
	}
	else if (Tag == _ModifyVideoStream) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetEnableModifyVideoStream(c->Check());
		pOpenVideoFileButton->SetVisible(c->Check());
		ModifyVideo_Priview->SetVisible(c->Check());
		if (!Main::Injected || !Main::pShareProps || !Main::hVideoFrameDC || !Main::hVideoFrame) {
			MessageBoxW(m_hWnd, L"没有注入控制端，该功能无法使用", _TT(L"TITLE_MBINFO").c_str(), MB_ICONWARNING);
			return false;
		}
		videoplayer->SetVideoDC(Main::hVideoFrameDC);
		videoplayer->SetVideoSize(Main::pShareProps->Width, Main::pShareProps->Height);
		return true;
	}
	else if (Tag == _PauseControler) {
		auto* c = AsCtrl<CustomSwitch>(args, TypeCustomSwitch);
		if (!c) return false;
		Main::SetPauseControler(c->Check());
		return true;
	}
	else if (Tag == _StopControlerService) {
		auto* c = AsCtrl<CustomButton>(args, TypeCustomButton);
		if (!c) return false;
		Main::StopControlerService();
		return true;
	}
	else if (Tag == L"FEATURE_SELECTPROCESS_BACK") {
		if (args.EventFrom != TypeCustomTitleBar) return false;
		if (args.Msg->pSender->GetName() != L"BackButton") return false;
		if (BasicPage->GetChildPageCount() < 1) return false;
		delete ThreadFetchProcess;
		ThreadFetchProcess = nullptr;
		BasicPage->SelectChildPage(0);
	}
	//switch (childPageId) {
	//	case ChildPageMain: {
	//		if (args.EventFrom != EventFromType::Item) break;
	//		static const SwitchBinding kBasicSwitchBindings[] = {
	//			{ StrDisableRemoteControl,    Type::DisableRemoteControl    },
	//			{ StrDisableBlockInput,       Type::DisableBlockInput       },
	//			{ StrDisableRemoteRun,        Type::DisableRemoteRun        },
	//			{ StrDisableRemoteShutdown,   Type::DisableRemoteShutdown   },
	//			{ StrDisableControlerTopmost, Type::DisableControlerTopmost },
	//			{ StrDisableCloseProgram,     Type::DisableCloseProgram     },
	//			{ StrDisableCheckProcesses,   Type::DisableCheckProcesses   },
	//		};
	//		for (const auto& binding : kBasicSwitchBindings) {
	//			if (itemId != binding.itemId) continue;
	//			ret = WithSwitch(args, [&](bool checked) {
	//				return Main::SetFeatureofControler(binding.setter, checked);
	//			});
	//		}
	//		switch (itemId) {
	//			case StrOnFulScreenWindowShow: {
	//				if (!AsCtrl<CustomCombo>(args, TypeCustomCombo)) return false;
	//				return Main::SetOnFullScreenWindowShow(((CustomCombo*)args.EventCtrl)->GetComboCurSel());
	//			}
	//			case StrModifyVideoStream: {
	//				return WithSwitch(args, [&](bool checked) {
	//					if (!Main::SetEnableModifyVideoStream(checked)) return false;
	//					page->GetItemObject(StrOpenModifyVideoStreamFile)->SetVisible(Main::EnableModifyVideoStream);
	//					page->GetItemObject(StrModifyVideoPriview)->SetVisible(Main::EnableModifyVideoStream);
	//					videoplayer->SetVideoSize(Main::EnableModifyVideoStream ? Main::pShareProps->Width : 0, Main::EnableModifyVideoStream ? Main::pShareProps->Height : 0);
	//					videoplayer->SetVideoDC(Main::EnableModifyVideoStream ? Main::hVideoFrameDC : 0);
	//					return true;
	//				});
	//			}
	//			case StrOpenModifyVideoStreamFile: {
	//				if (!AsCtrl<CustomButton>(args, TypeCustomButton)) return false;
	//				return ShowOpenModifyVideoStreamSourceDialog();
	//			}
	//			case StrOpenProcess: {
	//				
	//				return ret;
	//			}
	//			case StrStopControlerService: {
	//				return Main::StopControlerService();
	//			}
	//			case StrPauseControler: {
	//				return WithSwitch(args, [&](bool checked) {
	//					return Main::SetPauseControler(checked);
	//				});
	//			}
	//		}
	//		break;
	//	}
	//	case ChildPage2: {
	//		switch (args.EventFrom) {
	//			case EventFromType::TitleBar: {
	//				if (args.Msg->pSender->GetName() == L"BackButton") {
	//				BasicPageBackToHome:
	//					page->GetParentPage()->SelectChildPage(ChildPageMain);
	//					if (ProcessListInfo::ThreadFetchProcess) {
	//						delete ProcessListInfo::ThreadFetchProcess;
	//						ProcessListInfo::ThreadFetchProcess = nullptr;
	//					}
	//					return true;
	//				}
	//				break;
	//			}
	//			case EventFromType::ToolBar: {
	//				if (args.Msg->pSender == ProcessListInfo::ButtonAutoSelect) {
	//					if (AutoLoadControlerProcess()) goto BasicPageBackToHome;
	//				}
	//				else if (args.Msg->pSender == ProcessListInfo::SearchBoxProcess) {
	//					ProcessListInfo::SearchText = ProcessListInfo::SearchBoxProcess->GetText();
	//				}
	//			}
	//		}
	//		if (args.EventFrom != EventFromType::Item) break;
	//		Main::SetTargetPID((DWORD)((CustomBaseItem*)args.EventCtrl)->GetFlag());
	//		RefushDisplayPID();
	//		goto BasicPageBackToHome;
	//		break;
	//	}
	//}
	return false;
}
bool MainWindow::HandleBasicItemClick_SelProc(CtrlEventArgs& args) {
	static DWORD lastselect = 0;
	std::wstring Tag = args.EventCtrl->GetTag();
	if (Tag == L"PROCESS_ITEM") {
		const DWORD Count = BasicPage_SelProc ? BasicPage_SelProc->GetChildControlCount() : 0;
		for (DWORD i = 0; i < Count; ++i) {
			auto* Item = BasicPage_SelProc->GetChildControl(i);
			if (!Item) continue;
			if (Item != args.EventCtrl) {
				if (Item->GetChildControlCount() == 2)
					Item->RemoveChildControl(1);
				Item->SetHeight(48);
				((CheckVBox*)Item->GetContainerControl())->Selected(false);
				continue;
			}
			((CheckVBox*)Item->GetContainerControl())->Selected(true);
			bool Selectstatus = ((CheckVBox*)Item->GetContainerControl())->IsSelected();
			if (Item->GetChildControlCount() == 2)
				continue;
			CurrentProc = Item->GetFlag();
			Item->SetHeight(88);

			CustomBaseItem* ItemButtons = MakeControl<CustomBaseItem>(L"", EVENT(HandleBasicItemClick_SelProc, CtrlEventArgs&), BoxType::TypeHBox);

			auto* ButtonSelect = new Button;
			ButtonSelect->SetMargin({ 8, 0, 0, 0 });
			ButtonSelect->SetFixedWidth(80);
			ButtonSelect->SetFixedHeight(24);
			ButtonSelect->SetClass(L"Button ButtonText");
			ButtonSelect->SetText(L"选择");
			ButtonSelect->SetName(L"BUTTONSELECT");
			ButtonSelect->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
			auto* ButtonKill = new Button;
			ButtonKill->SetMargin({ 8, 0, 0, 0 });
			ButtonKill->SetFixedWidth(80);
			ButtonKill->SetFixedHeight(24);
			ButtonKill->SetClass(L"Button ButtonText");
			ButtonKill->SetText(L"结束进程");
			ButtonKill->SetName(L"BUTTONKILL");
			ButtonKill->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
			auto* ButtonOpenFolder = new Button;
			ButtonOpenFolder->SetMargin({ 8, 0, 0, 0 });
			ButtonOpenFolder->SetFixedWidth(80);
			ButtonOpenFolder->SetFixedHeight(24);
			ButtonOpenFolder->SetClass(L"Button ButtonText");
			ButtonOpenFolder->SetText(L"定位进程");
			ButtonOpenFolder->SetName(L"BUTTONOPENFOLDER");
			ButtonOpenFolder->AttachClick(EVENT(HandleBasicItemClick_SelProc, EventArgs*));
			ItemButtons->GetContainerControl()->Add(new Control);
			ItemButtons->GetContainerControl()->Add(ButtonOpenFolder);
			ItemButtons->GetContainerControl()->Add(ButtonKill);
			ItemButtons->GetContainerControl()->Add(ButtonSelect);

			Item->AddChildControl(ItemButtons);

		}
		return true;
	}
	return false;
}
bool MainWindow::HandleBasicItemClick_SelProc(EventArgs* args) {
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
		std::lock_guard<std::mutex> lock(SearchText_mtx); // 与抓取线程读取 SearchText 互斥
		SearchText = SearchBoxProcess->GetText();
		LowerString(SearchText);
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
	std::wstring Tag = args.EventCtrl->GetTag();
	if (Tag == _SetPort) {
		if (args.Msg->Type != kEventKillFocus) return false;
		if (!AsCtrl<CustomEdit>(args, TypeCustomEdit)) return false;
		if (args.Msg->Type != EventType::kEventKillFocus) return false;
		std::wstring szPort = ((CustomEdit*)args.EventCtrl)->GetEditContentText();
		size_t pos = szPort.find_first_not_of(L'0');
		if (pos == std::wstring::npos) szPort.clear();
		else if (pos > 0) szPort.erase(0, pos);
		if (szPort.empty()) szPort = L"0";
		((CustomEdit*)args.EventCtrl)->SetEditContentText(szPort);
		if (szPort.length() > 5) goto __Out_Of_Range;
		ULONG64 port = 0;
		try {
							
			if (port = std::stoul(szPort);
				port > 65535)
				throw std::out_of_range("port out of range");
		}
		catch (const std::invalid_argument&) {
			goto __Invalid_Port;
		}
		catch (const std::out_of_range&) {
			goto __Out_Of_Range;
		}
		Main::Port = port;
		goto __Finally;
	__Invalid_Port:
		MessageBoxW(Main::hWnd, L"端口号只能是数字。", L"参数错误", MB_OK | MB_ICONERROR);
		goto __Finally;
	__Out_Of_Range:
		((CustomEdit*)args.EventCtrl)->SetEditContentText(L"65535");
		MessageBoxW(Main::hWnd, L"端口号只能取0~65535之间的任意一个值。", L"参数错误", MB_OK | MB_ICONERROR);
	__Finally:
		return true;
	}
	else if (Tag == L"") {

	}
	return false;
}
bool MainWindow::HandleAdvanceItemClick(EventArgs* args) {
	std::wstring Tag = args->pSender->GetName();

	return false;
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
bool MainWindow::SelProcAddItem(CustomBaseItem* Item, CustomCommonItem* ItemContent, ProcessInfo* ProcessInfo) {
	if (!Item || !ItemContent || !ProcessInfo) return false;
	Item->SetFlag((ULONG_PTR)ProcessInfo->ProcessID);
	Item->SetTag(L"PROCESS_ITEM");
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

	// 过滤词由 UI 线程改写，这里先加锁取一份快照，后续循环只用快照
	std::wstring FilterText;
	{
		std::lock_guard<std::mutex> filterLock(SearchText_mtx);
		FilterText = SearchText;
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
		ProcessDescriptionInfo* OwnedInfo = nullptr;
		if (DescriptionInfo) {
			OwnedInfo = new ProcessDescriptionInfo(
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
std::shared_ptr<ImageInfo> MainWindow::AddCachedIcon(const std::wstring& path, HBITMAP hbm) {
	if (!hbm || path.empty()) return nullptr;
	std::shared_ptr<ImageInfo> imageInfo = std::make_shared<ImageInfo>();
	imageInfo->sImageFullPath = path;
	imageInfo->nX = GetSystemMetrics(SM_CXICON);
	imageInfo->nY = imageInfo->nX;
	imageInfo->SetAlpha(true);
	imageInfo->PushBackHBitmap(hbm);
	GlobalManager::AddImageCached(imageInfo);
	return imageInfo;
}
ProcessDescriptionInfo* MainWindow::GetFileDisplayInfo(DWORD ProcessID) {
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
	auto* ret = new ProcessDescriptionInfo(imageInfo, processDescription, processIconText);
	ProcessDescriptionInfo_.emplace(Arg_ProcessPath, ret);
	return ret;
}

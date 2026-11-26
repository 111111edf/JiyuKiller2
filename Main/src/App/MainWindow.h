#pragma once

#include <mutex>
#include <vector>

#include "Duilib/UIlib.h"
#include "windows.h"
#include <winternl.h> // PSYSTEM_PROCESS_INFORMATION（依赖 windows.h，须放在 UIlib.h 之后）
#include "Controls/CustomVideoPlayer.h"
#include "Core/utils/ThreadTimer.h"
#include "Pages/Pages.h"
#define DONTCAPTURE      false
#define ALLOWTOP         true
#define USEDIFFERENTHKEY true
#define MAX_VIDEOPRIVIEW_HEIGHT 240
using namespace ui;

struct ProcessDescriptionInfo {
	using spImageInfo = std::shared_ptr<ImageInfo>;
	ProcessDescriptionInfo(
		spImageInfo icon = nullptr,
		std::wstring description = L"",
		std::wstring icontext = L""
	);
	~ProcessDescriptionInfo();
	spImageInfo ProcessIcon;
	std::wstring ProcessDescription;
	std::wstring ProcessIconText;
};
struct ProcessInfo {
	DWORD ProcessID;
	ProcessDescriptionInfo* DescriptionInfo; // 每条抓取消息独占一份，随消息在 UI 线程释放
	std::wstring ProcessName;
};
class MainWindow : public WindowImplBase {
public:
	MainWindow();
	~MainWindow();
	virtual std::wstring GetWindowClassName() const override;
	virtual UINT GetClassStyle() const override;
	virtual void InitWindow() override;
	virtual std::wstring GetSkinFolder() override;
	virtual std::wstring GetSkinFile() override;
	virtual LRESULT HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam) override;
	virtual LRESULT OnNcActivate(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL& bHandled) override;
	void InitIcon();

	bool InitElements();
	void InitSettingPage(Page* page);
	void InitBasicFeaturePage(Page* page);
	void InitHackerFeaturePage(Page* page);

	void RefushDisplayPID();

	bool HandleSettingItemClick(CtrlEventArgs& args);
	bool HandleBasicItemClick(CtrlEventArgs& args);
	bool HandleBasicItemClick_SelProc(CtrlEventArgs& args);
	bool HandleBasicItemClick_SelProc(EventArgs* args);
	bool HandleAdvanceItemClick(CtrlEventArgs& args);
	bool HandleAdvanceItemClick(EventArgs* args);

	void InitDefaultSettings();

	bool ShowOpenVideoDialog();

	bool SelProcAddItem(CustomBaseItem* Item, CustomCommonItem* ItemContent, ProcessInfo* ProcessInfo);
	bool FetchProcess();
	static void FreeProcessInfoList(std::vector<ProcessInfo>* List);
	std::shared_ptr<ImageInfo> AddCachedIcon(const std::wstring& path, HBITMAP hbm);
	ProcessDescriptionInfo* GetFileDisplayInfo(DWORD ProcessID);

	PageManager*		pPageManager			= nullptr;
	Page*				SettingPage				= nullptr;
	Page*				BasicPage				= nullptr;
	Page*				HackerPage				= nullptr;
	CustomBaseItem*		BasicPage_SelProc		= nullptr;
	CustomButton*		pOpenProcessButton		= nullptr;
	CustomButton*		pOpenVideoFileButton	= nullptr;
	CustomhKeyPanel*	pShowhKey				= nullptr;
	CustomhKeyPanel*	pHidehKey				= nullptr;
	VideoPlayerControl*	videoplayer				= nullptr;
	CustomBaseItem*		ModifyVideo_Priview		= nullptr;
	RichEdit*			SearchBoxProcess		= nullptr;
	ThreadTimer*		ThreadFetchProcess		= nullptr;
	DWORD				LastProcCount			= (DWORD)-1;
	DWORD				CurrentProc				= (DWORD)-1;
	DWORD				Winver					= 0;
	std::wstring		SearchText;
	std::mutex			SearchText_mtx;

	using ProcessList_t = std::vector<PSYSTEM_PROCESS_INFORMATION>;
	static ProcessList_t Processes;
	static std::mutex Processes_mtx;
	static std::map<std::wstring, ProcessDescriptionInfo*> ProcessDescriptionInfo_;
	HDC hWindowdc = NULL;
	HBRUSH hBrush = NULL;
	HBRUSH oldBrush = NULL;
	ListBox* pTab							= nullptr;
	VBox* pRightView						= nullptr;
	HBox* title								= nullptr;
	std::wstring ClassName;
};
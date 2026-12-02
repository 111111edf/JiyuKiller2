#pragma once
#include "build.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include "Duilib/UIlib.h"
#include "windows.h"
#include <winternl.h> // PSYSTEM_PROCESS_INFORMATION（依赖 windows.h，须放在 UIlib.h 之后）
#include "Controls/CustomItems.h"
#include "Controls/CustomVideoPlayer.h"
#include "Core/utils/ThreadTimer.h"
#include "Pages/Pages.h"
#ifdef _DEBUG
#define DONTCAPTURE      false
#else
#define DONTCAPTURE      true
#endif // _DEBUG
#define ALLOWTOP         true
#define USEDIFFERENTHKEY true
using namespace ui;
using spImageInfo = std::shared_ptr<ImageInfo>;
struct ProcDescInfo {
	ProcDescInfo(
		spImageInfo icon = nullptr,
		std::wstring description = L"",
		std::wstring icontext = L""
	);
	~ProcDescInfo();
	spImageInfo ProcessIcon;
	std::wstring ProcessDescription;
	std::wstring ProcessIconText;
};
struct ProcessInfo {
	DWORD ProcessID;
	ProcDescInfo* DescriptionInfo; // 每条抓取消息独占一份，随消息在 UI 线程释放
	std::wstring ProcessName;
};
struct DeviceInfo {
	UINT32 ipaddr;
	std::wstring name;
	bool IsLockedInput;
};
class DeviceList_Data : public UserDataBase {
	Control*      space;
	CheckHBox*    Parent;
	DWORD         Index;
	Button*       DeleteBtn;
	Button*       EditBtn;
	RichEdit*     Edit;
	EventCallback callback_;
public:
	enum {
		BtnDelete,
		BtnEdit,
		Controlspace,
		EditEdit,
	};
	DeviceList_Data(DWORD index = 0);
	~DeviceList_Data() = default;
	void SetEvent(EventCallback callback);
	void SetIndex(DWORD index);
	bool SetParent(CheckHBox* c);
	void SetVisible(bool v);
	void DoEdit();
	bool IsDoingEdit();
	void FocusEdit();
	void ApplyEdit();
	void RemoveEdit();
	bool OnEvent(EventArgs* args);
	DWORD GetIndex() const;
	std::wstring GetEditText() const;
	bool operator==(Control* c);
	bool operator!=(Control* c);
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

	/// <summary>
	/// 自定义控件工厂：把 XML 标签映射成复合项/自定义控件
	/// </summary>
	/// <param name="pstrClass">XML 标签名</param>
	/// <returns>控件指针，未登记的标签交给 duilib 处理</returns>
	virtual Control* CreateControl(const std::wstring& pstrClass) override;

	void InitIcon();

	bool InitElements();

	void RefushDisplayPID();

	bool HandleSettingItemClick(CtrlEventArgs& args);
	bool HandleBasicItemClick(CtrlEventArgs& args);
	bool HandleBasicItemClick_SelProc(CtrlEventArgs& args);
	bool HandleBasicItemClick_SelProc(EventArgs* args);
	bool HandleAdvanceItemClick(CtrlEventArgs& args);
	bool HandleAdvanceItemClick_RightView(EventArgs* args);
	bool HandleAdvanceItemClick_DeviceList(EventArgs* args);
	bool HandleAdvanceItemClick_RemoteFuncTab(EventArgs* args);
	bool HandleAdvanceItemClick_RemotePower(EventArgs* args);
	bool HandleAdvanceItemClick_RemoteMsg(EventArgs* args);
	bool HandleAdvanceItemClick_RemotePack(EventArgs* args);

	void InitDefaultSettings();

	bool ShowOpenVideoDialog();

	// ==============	 基本功能 - 选择进程页面	==============

	bool SelProcAddItem(CustomCheckVBox* Item, CustomCommonItem* ItemContent, ProcessInfo* ProcessInfo);
	bool FetchProcess();
	static void FreeProcessInfoList(std::vector<ProcessInfo>* List);
	spImageInfo AddCachedIcon(const std::wstring& path, HBITMAP hbm);
	ProcDescInfo* GetFileDisplayInfo(DWORD ProcessID);
	// ==============			高级功能			==============

	void RefushDeviceList();
	void OnHostAlive(uint32_t ip);
	void OnComplete(bool ok);
	void FilterDevices();

	/// <summary>
	/// 按名字取 XML 中声明的控件
	/// </summary>
	/// <param name="Name">控件名</param>
	/// <returns>控件指针，找不到或类型不符时为 nullptr</returns>
	template <class T>
	T* Find(const std::wstring& Name) const {
		return dynamic_cast<T*>(FindControl(Name));
	}
	/* 若要在运行过程中修改控件属性，则在本类添加需要修改属性的控件
	 * 
	 */
	// 所有需要被修改属性的控件
	PageManager*		pPageManager				= nullptr; // 页面管理器
	Page*				SettingPage					= nullptr; // 设置页面
	Page*				BasicPage					= nullptr; // 基本功能页面
	Page*				HackerPage					= nullptr; // 高级功能页面
	ListBox*			BasicPage_SelProc			= nullptr; // 基本功能 - 选择进程页面 - 进程列表
	CustomCombo*		pFilterCheckedProcesses		= nullptr; // 基本功能 - 主页面 - 进程过滤模式
	Label*				pFilterCheckedProcstitle	= nullptr; // 基本功能 - 主页面 - 进程过滤列表标题
	VBox*				FiltedProcesses_group		= nullptr; // 基本功能 - 主页面 - 被阻止显示的进程分组
	ListBox*			FilterProcesses_list		= nullptr; // 基本功能 - 主页面 - 被阻止显示的进程列表
	CustomButton*		pOpenProcessButton			= nullptr; // 基本功能 - 主页面 - 打开进程按钮
	CustomButton*		pOpenVideoFileButton		= nullptr; // 基本功能 - 主页面 - 打开视频文件按钮
	CustomhKeyPanel*	pShowhKey					= nullptr; // 基本功能 - 主页面 - 隐藏快捷键
	CustomhKeyPanel*	pHidehKey					= nullptr; // 基本功能 - 主页面 - 显示快捷键
	VideoPlayerControl*	videoplayer					= nullptr; // 基本功能 - 主页面 - 修改的画面视频预览
	VBox*				ModifyVideo_Priview			= nullptr; // 基本功能 - 主页面 - 修改的画面视频预览容器
	RichEdit*			SearchBoxProcess			= nullptr; // 基本功能 - 选择进程页面 - 搜索框
	ThreadTimer*		ThreadFetchProcess			= nullptr;
	DWORD				LastProcCount				= (DWORD)-1;
	DWORD				CurrentProc					= (DWORD)-1;
	DWORD				Winver						= 0;
	std::wstring		SearchProc;							   // 基本功能 - 选择进程页面 - 搜索关键词
	std::mutex			SearchProc_mtx;

	ListBox*			DeviceList					= nullptr; // 高级功能 - 设备列表
	Button*				DeviceList_Refushbtn		= nullptr; // 高级功能 - 设备列表刷新按钮
	RichEdit*			DeviceList_searchbox		= nullptr; // 高级功能 - 设备列表搜索框
	Button*				DeviceList_addipbtn			= nullptr; // 高级功能 - 添加设备按钮

	VBox*				rppage						= nullptr; // 高级功能 - 远程电源操作页面
	CheckBox*			rppagetab					= nullptr; // 高级功能 - 远程电源操作页面选项卡
	HBox*				rpfgroup_tip				= nullptr; // 高级功能 - 远程电源操作 - 提示分组
	RichEdit*			rpfgroup_tip_edit			= nullptr; // 高级功能 - 远程电源操作 - 提示
	HBox*				rpfgroup_time				= nullptr; // 高级功能 - 远程电源操作 - 倒计时分组
	RichEdit*			rpfgroup_time_edit			= nullptr; // 高级功能 - 远程电源操作 - 倒计时
	CheckBox*			rpfgroup_check				= nullptr; // 高级功能 - 远程电源操作 - 友好模式复选框
	bool				IsUseFriendlymode			= false;   // 高级功能 - 远程电源操作 - 启用友好模式
	DWORD				rpftime						= 0;       // 高级功能 - 远程电源操作 - 倒计时数据

	VBox*				rmpage						= nullptr; // 高级功能 - 远程消息页面
	CheckBox*			rmpagetab					= nullptr; // 高级功能 - 远程消息页面选项卡
	RichEdit*			rmmsgedit					= nullptr; // 高级功能 - 远程消息 - 消息

	VBox*				rcpage						= nullptr; // 高级功能 - 远程命令页面
	CheckBox*			rcpagetab					= nullptr; // 高级功能 - 远程命令页面选项卡
	RichEdit*			rccmdedit					= nullptr; // 高级功能 - 远程命令 - 命令

	std::wstring		SearchDevice;						   // 高级功能 - 设备列表 - 搜索关键词
	std::mutex			SearchDevice_mtx;

	// 高级功能 - 设备列表扫描的取消标志。扫描线程持有同一份 shared_ptr，
	// 因此本对象先销毁时标志仍然有效（不会悬空），线程也能读到取消请求。
	std::shared_ptr<std::atomic<bool>>	cancelFlag	= std::make_shared<std::atomic<bool>>(false);
	bool								DeviceListScanning	= false; // 高级功能 - 设备列表扫描中（仅 UI 线程访问）
	using ProcessList_t = std::vector<PSYSTEM_PROCESS_INFORMATION>;
	using DeviceInfo_t = std::vector<DeviceInfo>;
	using pProcDescInfoCache_t = std::map<std::wstring, ProcDescInfo*>;
	static ProcessList_t Processes;						   // 进程列表数据
	static std::mutex Processes_mtx;
	static pProcDescInfoCache_t ProcessDescriptionInfo_; // 进程描述信息缓存，Key 为进程路径，Value 为描述信息指针（每条抓取消息独占一份，随消息在 UI 线程释放）
	
	static std::mutex   DeviceInfodata_mtx;
	static DeviceInfo_t DeviceInfodata;
	HDC hWindowdc = NULL;
	HBRUSH hBrush = NULL;
	HBRUSH oldBrush = NULL;
	ListBox* pTab							= nullptr;
	HBox* title								= nullptr;
	std::wstring ClassName;
};

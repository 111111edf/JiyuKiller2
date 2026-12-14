#pragma once
#include "build.h"

#include <atomic>
#include <cassert>
#include <cstdint>
#include <map>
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
/// 控件登记项：登记时就必须有控件，因此表里不存在空项
struct ControlInfo {
	explicit ControlInfo(Control* control)
		: Control_(control)
		, type(control ? control->GetType() : std::wstring())
	{
		assert(control);
	}
	Control*     Control_;
	std::wstring type; // 登记时的控件类型（Control::GetType()），排查用
	/// <summary>
	/// 取指定类型的控件
	/// </summary>
	/// <returns>控件指针，类型不符时为 nullptr</returns>
	template <class T>
	T* Get() const {
		return dynamic_cast<T*>(Control_);
	}
};
/// 运行期需要改属性/取值的控件表，Key 为控件名（Common/CustomDefines.h 的控件名宏）
using ControlMap = std::map<std::wstring, ControlInfo>;
using ProcessList_t = std::vector<PSYSTEM_PROCESS_INFORMATION>;
using DeviceInfoList_t = std::vector<DeviceInfo>;
using pProcDescInfoCache_t = std::map<std::wstring, ProcDescInfo*>;

namespace script {
class ScriptConfirmOverlay;
class ScriptDispatcher;
} // namespace script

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
	virtual Control* CreateControl(const std::wstring& pstrClass) override;
	void InitIcon();
	bool InitElements();
	void RefushDisplayPID();
	bool FilterProcListAddItem(DWORD iIndex);
	bool FilterProcListAddNewItem();
	bool FilterProcListRemoveItem(DWORD iIndex);
	bool DeviceListAddItem(DWORD iIndex);
	bool DeviceListAddNewItem();
	bool DeviceListRemoveItem(DWORD iIndex);
	bool CheckInputIPValid(const std::wstring& wszip);

	/*				控件事件				*/
	/* 设置页事件 */
	//  +-设置 - 主页面
	bool HandleSettingItemClick(CtrlEventArgs& args);
	bool HandleSettingItemClick_ScriptList(CtrlEventArgs& args);
	bool HandleSettingItemClick(EventArgs* args);
	/// 刷新插件列表（脚本根目录顶层 *.lua；仅在列表可见时工作；由定时器与打开插件页触发）
	void RefreshScriptList();
	/* 基本功能页事件 */
	//    基本功能页 - 主页面
	bool HandleBasicItemClick(CtrlEventArgs& args);
	//    基本功能页 - 选择进程子页 - 进程列表
	bool HandleBasicItemClick_SelProc(CtrlEventArgs& args);
	//    基本功能页 - 选择进程子页 - 工具按钮
	bool HandleBasicItemClick_FilterProcList(CtrlEventArgs& args);
	//    基本功能页 - 选择进程子页 - 控制列表选择状态
	bool HandleBasicItemClick_FilterProcList(EventArgs* args);
	//    基本功能页 - 选择进程子页 - 进程列表项工具按钮
	bool HandleBasicItemClick_SelProc(EventArgs* args);

	bool HandleAdvanceItemClick(CtrlEventArgs& args);
	bool HandleAdvanceItemClick_RightView(EventArgs* args);
	bool HandleAdvanceItemClick_DeviceList(CtrlEventArgs& args);
	bool HandleAdvanceItemClick_DeviceList(EventArgs* args);
	bool HandleAdvanceItemClick_RemoteFuncTab(EventArgs* args);
	bool HandleAdvanceItemClick_RemotePower(EventArgs* args);
	bool HandleAdvanceItemClick_RemoteMsg(EventArgs* args);
	bool HandleAdvanceItemClick_RemotePack(EventArgs* args);

	void InitDefaultSettings();

	bool ShowOpenVideoDialog();

	/// 执行脚本后台线程投递到 UI 线程的任务（WM_SCRIPT_TASK）
	void HandleScriptTasks();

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
	/// 按名字取 XML 中声明的控件（绑定期一次性取用；运行期反复使用请先登记到 Controls）
	/// </summary>
	/// <param name="Name">控件名（Common/CustomDefines.h 的控件名宏）</param>
	/// <returns>控件指针，找不到或类型不符时为 nullptr</returns>
	template <class T = Control>
	T* Find(const std::wstring& Name) const {
		return dynamic_cast<T*>(FindControl(Name));
	}

	/// <summary>
	/// 把 XML 中声明的控件登记到 Controls，并校验控件类型
	/// </summary>
	/// <param name="Name">控件名（Common/CustomDefines.h 的控件名宏）</param>
	/// <returns>true：登记成功；false：XML 中无此控件或类型不符（不登记空项）</returns>
	template <class T = Control>
	bool AddControl(const std::wstring& Name) {
		T* Ctrl = Find<T>(Name);
		if (!Ctrl) {
			assert(false && "XML 中没有该控件，或控件类型与预期不符");
			return false;
		}
		Controls.insert_or_assign(Name, ControlInfo(Ctrl));
		return true;
	}

	/// <summary>
	/// 取已登记的控件（运行期使用）
	/// </summary>
	/// <param name="Name">控件名（Common/CustomDefines.h 的控件名宏）</param>
	/// <returns>控件指针，未登记或类型不符时为 nullptr</returns>
	template <class T = Control>
	T* GetControl(const std::wstring& Name) const {
		auto it = Controls.find(Name);
		if (it == Controls.end()) {
			//assert(false && "控件没有在 InitElements 里登记");
			return nullptr;
		}
		return it->second.Get<T>();
	}
	
	ControlMap			Controls;							   // 运行期需要修改属性/取值的控件全部登记在这里，不再为每个控件单独留成员

	PageManager*		pPageManager				= nullptr; // 页面管理器
	Page*				SettingPage					= nullptr; // 设置页面
	Page*				BasicPage					= nullptr; // 基本功能页面
	Page*				HackerPage					= nullptr; // 高级功能页面
	Page*				LogPage						= nullptr; // 运行日志页面
	RichEdit*			Log							= nullptr; // 运行日志输入框
	ThreadTimer*		ThreadFetchProcess			= nullptr; // 拉取进程
	DWORD				LastProcCount				= (DWORD)-1;
	DWORD				CurrentProc					= (DWORD)-1;
	DWORD				Winver						= 0;
	std::wstring		SearchProc;							   // 基本功能 - 选择进程页面 - 搜索关键词
	std::mutex			SearchProc_mtx;

	bool				IsUseFriendlymode			= false;   // 高级功能 - 远程电源操作 - 启用友好模式
	DWORD				rpftime						= 0;       // 高级功能 - 远程电源操作 - 倒计时数据

	std::wstring		SearchDevice;						   // 高级功能 - 设备列表 - 搜索关键词
	std::mutex			SearchDevice_mtx;

	std::wstring		SearchPlugin;						   // 插件管理 - 脚本搜索关键词（小写）

	// 高级功能 - 设备列表扫描的取消标志。扫描线程持有同一份 shared_ptr，
	// 因此本对象先销毁时标志仍然有效（不会悬空），线程也能读到取消请求。
	std::shared_ptr<std::atomic<bool>>	cancelFlag	= std::make_shared<std::atomic<bool>>(false);
	bool DeviceListScanning	= false; // 高级功能 - 设备列表扫描中（仅 UI 线程访问）
	static pProcDescInfoCache_t ProcessDescriptionInfo_; // 进程描述信息缓存，Key 为进程路径，Value 为描述信息指针（每条抓取消息独占一份，随消息在 UI 线程释放）

	static ProcessList_t Processes;						   // 进程列表数据
	static std::mutex Processes_mtx;
	
	static DeviceInfoList_t DeviceInfodata;
	static std::mutex   DeviceInfodata_mtx;

	static std::mutex   FiltedProcInfoData_mtx;
	std::wstring ClassName;

	// 脚本运行时：确认层与任务投递器由窗口持有，生命周期与窗口一致
	std::unique_ptr<script::ScriptConfirmOverlay> ConfirmOverlay;
	std::shared_ptr<script::ScriptDispatcher> ScriptDispatcher_;

	// 插件列表：项由代码动态创建（CustomSwitch），按脚本文件名索引
	struct ScriptListItem {
		CustomSwitch* Item = nullptr; // 控件由列表持有，本结构不负责释放
		std::wstring FullPath;
		uint64_t WriteTime = 0;
		uint64_t Size = 0;
		std::wstring Title;
		std::wstring Comment;
	};
	std::map<std::wstring, ScriptListItem> ScriptListItems;      // 文件名 -> 项数据
	std::map<CustomSwitch*, std::wstring> ScriptListItemFiles;   // 项控件 -> 文件名
	bool ScriptListRefreshing = false;                            // 防止刷新重入
	bool ScriptOperationInProgress = false;                       // 启用/禁用脚本期间跳过列表刷新
};

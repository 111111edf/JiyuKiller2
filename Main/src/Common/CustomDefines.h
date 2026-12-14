#pragma once

// 页面ID
enum PageID {
	StrSettingPage,
	StrBasicPage,
	StrAdvacePage,
	StrLogPage
};

/* 控件名宏
 *
 * 与 themes/default/MainWindow/Main.xml 的 name 属性一一对应：代码里取控件只用这里的宏，
 * 不写字符串字面量；改 XML 的 name 时同步改这里。
 * 与下方 dataid 宏（FEATURE_*）分属两套职责：name 只用于取控件，dataid 只用于判定功能。
 * 个别控件名与 dataid 宏同名（hKeyHide、hKeyShow、WorkSpace），这类控件名宏带控件类型后缀。
 */

// —— 主窗口 / 标题栏 ——
#define _Root						L"root"
#define _TitleBkg					L"titlebkg"
#define _Title						L"title"
#define _MinBtn						L"minbtn"
#define _MaxBtn						L"maxbtn"
#define _RestoreBtn					L"restorebtn"
#define _CloseBtn					L"closebtn"

// —— 左侧选项卡 / 右侧内容区 ——
#define _Tab						L"Tab"
#define _TabSettingPage				L"TAB_SETTING_PAGE"
#define _TabBasicFeaturePage		L"TAB_BASICFEATURE_PAGE"
#define _TabHackFeaturePage			L"TAB_HACKFEATURE_PAGE"
#define _TabLogPage					L"TAB_LOG_PAGE"
#define _RightView					L"RightView"

// —— 设置页 ——
#define _TitleSetting				L"TitleSetting"
#define _ContentSetting				L"ContentSetting"
#define _SwDontCapture				L"SwDontCapture"
#define _SwAllowTop					L"SwAllowTop"
#define _SwUseDifferentKey			L"SwUseDifferentKey"
#define _hKeyHidePanel				L"hKeyHide"
#define _hKeyShowPanel				L"hKeyShow"
#define _BtnStartBySystem			L"BtnStartBySystem"

// -- 插件管理页 --
#define _TitlePluginManage			L"TitlePluginManage"
#define _OpenPluginFolderBtn		L"BTN_OPENFOLDER"
#define _EditSearchPluginBox		L"EDIT_SEARCHPLUGINBOX"
#define _PluginList					L"PluginList"
#define _PluginListBack				L"FEATURE_PLUGINMANAGE_BACK"
#define _PluginListItem				L"PluginListItem"

// —— 基本功能页 ——
#define _TitleBasic					L"TitleBasic"
#define _ContentBasic				L"ContentBasic"
#define _BtnSelectProcess			L"BTN_SELECTPROCESS"
#define _ComboFullScreen			L"ComboFullScreen"
#define _SwDisableRemoteControl		L"SwDisableRemoteControl"
#define _SwDisableBlockInput		L"SwDisableBlockInput"
#define _SwDisableRemoteRun			L"SwDisableRemoteRun"
#define _SwDisableRemoteShutdown	L"SwDisableRemoteShutdown"
#define _SwDisableControlerTopmost	L"SwDisableControlerTopmost"
#define _SwDisableCloseProgram		L"SwDisableCloseProgram"
#define _CbFilterCheckedProcesses	L"cbFilterCheckedProcesses"
#define _FilterCheckedProcessesGroup	L"FilterCheckedProcesses_group"
#define _FilterCheckedProcessesTitle	L"FilterCheckedProcesses_title"
#define _FilterCheckedProcessesList	L"FilterCheckedProcesses_Filter"
#define _ItemAddFilterProcItem		L"ITEM_ADDFILTERPROCITEM"
#define _SwModifyVideoStream		L"SwModifyVideoStream"
#define _BtnOpenVideoFile			L"BTN_OPENVIDEOFILE"
#define _ModifyVideoPriviewGroup	L"GROUP_MODIFYVIDEOPRIVIEW"
#define _ModifyVideoPriviewFrame	L"ModifyVideoPriview_frame"
#define _VideoPlayerView			L"VideoPlayerView"
#define _ModifyVideoPriviewControl	L"ModifyVideoPriview_Control"
#define _SwPauseControler			L"SwPauseControler"
#define _BtnStopService				L"BtnStopService"

// —— 基本功能页 - 选择进程子页 ——
#define _TitleSelectProcess			L"TitleSelectProcess"
#define _BtnAutoSelect				L"BTN_AUTOSELECT"
#define _SearchProcessBox			L"EDIT_SEARCHPROCESSBOX"
#define _SelProcList				L"SelectProcessList"
#define _SelProcListBack			L"FEATURE_SELECTPROCESS_BACK"
#define _ProcessItem				L"PROCESS_ITEM"

// —— 高级功能页 ——
#define _TitleHacker				L"TitleHacker"
#define _ContentHacker				L"ContentHacker"
#define _EditPort					L"EditPort"
#define _EditChannel				L"EditChannel"
#define _WorkSpaceBox				L"WorkSpace"
#define _LeftView					L"LeftView"
#define _LeftTab					L"LeftTab"

// —— 高级功能页 - 远程操作 ——
#define _RemotePowerTab				L"remote_power_tab"
#define _RemoteMessageTab			L"remote_message_tab"
#define _RemoteCommandTab			L"remote_command_tab"
#define _RemotePowerPage			L"remote_power_page"
#define _RemotePowerFriendly		L"remote_power_friendly"
#define _RemotePowerTimeGroup		L"remote_power_friendly_group_time"
#define _RemotePowerTimeEdit		L"EDIT_REMOTE_POWERTIME"
#define _RemotePowerTipGroup		L"remote_power_friendly_group_tip"
#define _RemotePowerTipEdit			L"EDIT_REMOTE_POWERTIP"
#define _RemotePowerBtnGroup		L"remote_power_friendly_group_btn"
#define _RemoteShutdown				L"REMOTE_SHUTDOWN"
#define _RemoteReboot				L"REMOTE_REBOOT"
#define _RemoteCloseProgram			L"REMOTE_CLOSEPROGRAM"
#define _RemoteLockInput			L"REMOTE_LOCKINPUT"
#define _RemoteMessagePage			L"remote_message_page"
#define _RemoteMsgEdit				L"remote_msg_edit"
#define _RemoteMessageBtnGroup		L"remote_message_btngroup"
#define _RemoteSendMsg				L"REMOTE_SENDMSG"
#define _RemoteCommandPage			L"remote_command_page"
#define _RemoteCmdEdit				L"remote_cmd_edit"
#define _RemoteCommandBtnGroup		L"remote_command_btngroup"
#define _RemoteSendCmd				L"REMOTE_SENDCMD"

// —— 高级功能页 - 设备列表 ——
#define _HackerRightView			L"HackerRightView"
#define _DeviceToolbar				L"DeviceToolbar"
#define _DeviceListSearchEdit		L"DEVICELIST_SEARCHEDIT"
#define _DeviceListRefushBtn		L"DEVICELIST_REFUSHBTN"
#define _DeviceList					L"DEVICELIST"
#define _ItemAddDeviceItem			L"ITEM_ADDDEVICEITEM"

// —— 运行日志页 ——
#define _TitleLog					L"TitleLog"
#define _ContentLog					L"ContentLog"
/* dataid 宏
 *
 * 与 Main.xml 的 dataid 属性一一对应，事件回调里靠它判定是哪一项功能。
 */

#define _DontCaptureScreen			L"FEATURE_DONTCAPTURE"
#define _AllowOnTop					L"FEATURE_ALLOWTOP"
#define _UseDifferentKey			L"FEATURE_USEDIFFERENTHKEY"
#define _hKeyHide					L"FEATURE_HKEYHIDE"
#define _hKeyShow					L"FEATURE_HKEYSHOW"
#define _StartBySYSTEM				L"FEATURE_STARTBYSYSTEM"
#define _PluginListBtn				L"FEATURE_PLUGINLIST"

#define _FeatureOpenProcess			L"FEATURE_SELECTPROCESS"
#define _OnFulScreenWindowShow		L"FEATURE_ONFULSCREENWINDOWSHOW"
#define _DisableRemoteControl		L"FEATURE_DISABLEREMOTECONTROL"
#define _DisableBlockInput			L"FEATURE_DISABLEBLOCKINPUT"
#define _DisableRemoteRun			L"FEATURE_DISABLEREMOTERUN"
#define _DisableRemoteShutdown		L"FEATURE_DISABLEREMOTESHUTDOWN"
#define _DisableControlerTopmost	L"FEATURE_DISABLECONTROLERTOPMOST"
#define _DisableCloseProgram		L"FEATURE_DISABLECLOSEPROGRAM"
#define _FilterCheckedProcesses		L"FEATURE_FILTERCHECKEDPROCESSES"
#define _ModifyVideoStream			L"FEATURE_MODIFYVIDEOSTREAM"
#define _OpenModifyVideoStreamFile	L"FEATURE_OPENMODIFYVIDEOSTREAMFILE"
#define _ModifyVideoStreamPriview	L"FEATURE_MODIFYVIDEOSTREAM_PRIVIEW"
#define _PauseControler				L"FEATURE_PAUSECONTROLER"
#define _StopControlerService		L"FEATURE_STOPCONTROLERSERVICE"

#define _SetPort					L"FEATURE_SETPORT"
#define _SetChannel					L"FEATURE_SETCHANNEL"
#define _WorkSpace					L"FEATURE_WORKSPACE"

enum FeaturesHacker {
	StrSetPort,
	StrMainWorkSpace
};

#define WM_ADDPROCESSITEM (WM_USER + 1)
#define WM_REMOVEPROCESSITEM (WM_USER + 2)
// WM_ONVIDEOFRAME 由 Core 的“修改画面”功能投递，定义在 Core/build/defines.h
// （随 Core/main/main.h 一并引入），这里不再重复定义，避免两处维护。

// ——— 脚本高风险操作确认层（Main.xml 中预置，由 ScriptConfirmOverlay 显示） ———
#define _ScriptConfirmLayer			L"ScriptConfirmLayer"
#define _ScriptConfirmTitle			L"ScriptConfirmTitle"
#define _ScriptConfirmMessage		L"ScriptConfirmMessage"
#define _ScriptConfirmTarget		L"ScriptConfirmTarget"
#define _ScriptConfirmAlways		L"ScriptConfirmAlways"
#define _ScriptConfirmAllow			L"ScriptConfirmAllow"
#define _ScriptConfirmDeny			L"ScriptConfirmDeny"

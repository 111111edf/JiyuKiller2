#pragma once

// 页面ID
enum PageID {
	StrSettingPage,
	StrBasicPage,
	StrAdvacePage
};

// 控件ID
enum FeaturesSettings {
	StrDontCapture,
	StrAllowTop,
	StrStartBySYSTEM,
	StrUseDifferenthKey,
	StrhKeyHide,
	StrhKeyShow,
};
#define _DontCaptureScreen			L"FEATURE_DONTCAPTURE"
#define _AllowOnTop					L"FEATURE_ALLOWTOP"
#define _UseDifferentKey			L"FEATURE_USEDIFFERENTHKEY"
#define _hKeyHide					L"FEATURE_HKEYHIDE"
#define _hKeyShow					L"FEATURE_HKEYSHOW"
#define _StartBySYSTEM				L"FEATURE_STARTBYSYSTEM"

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
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
//#define 
enum FeaturesHacker {
	StrSetPort,
	StrMainWorkSpace
};

#define WM_ADDPROCESSITEM (WM_USER + 1)
#define WM_REMOVEPROCESSITEM (WM_USER + 2)
// WM_ONVIDEOFRAME 由 Core 的“修改画面”功能投递，定义在 Core/build/defines.h
// （随 Core/main/main.h 一并引入），这里不再重复定义，避免两处维护。

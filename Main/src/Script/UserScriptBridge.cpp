#include "UserScript.h"
#include "Common/CustomDefines.h"
#include "Base/util/string_util.h"
#include "Base/win32/process_util.h"
#include "Base/win32/path_util.h"
#include "Base/win32/picture_util.h"
#include "Bootstrap/AppGlobal.h"
#include "Core/main/custom_util.h"
using namespace nbase;

bool UserScriptBridge::InitGlobalObjects() {
	return Main::Init();
}
void UserScriptBridge::UninitGlobalObjects() {
	Main::UnInit();
	Main::hWnd = NULL;
}
bool UserScriptBridge::LoadPlugin() {

	return true;
}
bool UserScriptBridge::AutoLoadControlerProcess() {
	std::vector<DWORD> ProcessID = win32::GetProcessIdByName(L"StudentMain.exe");
	if (ProcessID.empty()) return false;
	return Main::SetTargetPID(ProcessID.at(0));
}
bool UserScriptBridge::OpenVideo(const std::wstring& src) {
	return Main::SetModifyVideoStreamVideoFromFile(src);
}
#include "HostBridge.h"

#include "Core/main/main.h"

#include "Base/win32/process_util.h"

using namespace nbase;

bool HostBridge::Initialize() {
	return Main::Init();
}

void HostBridge::Shutdown() {
	Main::UnInit();
	Main::hWnd = NULL;
}

bool HostBridge::AttachControlerProcess() {
	const std::vector<DWORD> processIds = win32::GetProcessIdByName(L"StudentMain.exe");
	if (processIds.empty()) return false;
	for (auto& processId : processIds) {
		if (!processId || processId == GetCurrentProcessId())
			continue;
		return Main::SetTargetPID(processId);
	}
	return false;
}

bool HostBridge::OpenVideo(const std::wstring& source) {
	return Main::SetModifyVideoStreamVideoFromFile(source);
}

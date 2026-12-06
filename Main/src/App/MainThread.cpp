#include "MainThread.h"

#include "MainWindow.h"
#include "resources/resource.h"
#include "Bootstrap/AppGlobal.h"
#include "Script/ScriptRuntime.h"
#include "Logger/LiteLog.hpp"

void MainThread::Init() {
	GlobalManager::OpenResZip(MAKEINTRESOURCE(IDR_THEME), L"THEME", "", g_hInstance);
	GlobalManager::Startup(L"", CreateControlCallback(), false);
	MutiLanSupport::GetInstance()->LoadStringTable(GlobalManager::GetZipData(L"lang/zh_CN.ini"));
	MainWindow* pFrame = new MainWindow;
	if (!pFrame) return;
	pFrame->Create(NULL, _T(""), WS_SYSMENU | WS_POPUP | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_CAPTION, WS_EX_APPWINDOW | WS_EX_TOPMOST, false, UiRect(0, 0, 0, 0));
	pFrame->CenterWindow();
	pFrame->ShowWindow();
}

void MainThread::Cleanup() {
	GlobalManager::Shutdown();
}
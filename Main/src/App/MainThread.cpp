#include "MainThread.h"

#include "MainWindow.h"
#include "resources/resource.h"
#include "Bootstrap/AppGlobal.h"

// 本工程内部头文件
#include "Common/Logger.h"
#include "Script/ScriptRuntime.h"

// 外部依赖工程头文件
#include "logger/LiteLog.hpp"

void MainThread::Init() {
    LOG_INFO("MainThread::Init begin");

    const bool opened = GlobalManager::OpenResZip(MAKEINTRESOURCE(IDR_THEME), L"THEME", "", g_hInstance);
    LOG_INFO("OpenResZip = %d", opened ? 1 : 0);

    // 分层窗口开关：打开时优先使用 GPU 合成（系统支持时）；不支持逐像素
    // 合成的系统只有分层弹出窗口（菜单/阴影）回退旧呈现路径，主窗口、按钮、
    // 普通控件与缩放路径仍走 GPU 直接后缓冲。关闭后不再请求逐像素透明。
    constexpr bool kEnableLayeredWindows = true;
    ui::RenderOptions renderOptions;
    renderOptions.enableLayeredWindows = kEnableLayeredWindows;
    GlobalManager::SetRenderOptions(renderOptions);

    GlobalManager::Startup(L"", CreateControlCallback(), false);
    LOG_INFO("GlobalManager::Startup done");

    MutiLanSupport::GetInstance()->LoadStringTable(GlobalManager::GetZipData(L"lang/zh_CN.ini"));
    LOG_INFO("LoadStringTable done");

    MainWindow* pFrame = new MainWindow;
    if (!pFrame) {
        LOG_ERROR("new MainWindow failed");
        return;
    }

    const bool created = pFrame->Create(NULL, _T(""), WS_SYSMENU | WS_POPUP | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_CAPTION, WS_EX_APPWINDOW, false, UiRect(0, 0, 0, 0));
    LOG_INFO("MainWindow::Create = %d", created ? 1 : 0);

    if (!created) {
        LOG_ERROR("MainWindow create failed (skin/resource problem)");
        MessageBoxW(nullptr, L"主窗口创建失败：请检查 main.xml 皮肤与资源。", L"启动失败", MB_OK | MB_ICONERROR);
        return;
    }
    //auto* engine = script::ScriptRuntime::Get().Engine();
    //engine->LoadScript();
    pFrame->CenterWindow();
    pFrame->ShowWindow();
    LOG_INFO("MainThread::Init end");
}

void MainThread::Cleanup() {
    LOG_INFO("MainThread::Cleanup");
    GlobalManager::Shutdown();
}

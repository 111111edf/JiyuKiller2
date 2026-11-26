// 临时验证程序（不属于解决方案）：验证 modifyvideostream 的静态图片绘制、裁剪、
// 缩放、居中，以及屏幕尺寸变化后的重绘逻辑。
#include <windows.h>
#include <gdiplus.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>
#include "Core/main/main.h"
#include "Core/main/ErrorText.h"
#include "Core/utils/System.h"
#include "Base/util/string_util.h"
#include "Base/win32/picture_util.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

static int g_pass = 0;
static int g_fail = 0;

static void Check(bool cond, const char* what) {
    if (cond) {
        ++g_pass;
    }
    else {
        ++g_fail;
        printf("[FAIL] %s\n", what);
    }
}

static ShareMain g_props;
static std::vector<BYTE> g_frame;
static HBITMAP g_src = nullptr;

// 目标缓冲：宽 w、高 h、行距 4 字节对齐；填充 0xCC 以便发现未写入/越界
static void SetupTarget(int w, int h) {
    const int stride = (w * 3 + 3) & ~3;
    g_frame.assign((size_t)stride * (size_t)h + 64, 0x7E); // 末尾 64 字节为越界哨兵
    for (size_t i = 0; i < (size_t)stride * (size_t)h; ++i) g_frame[i] = 0xCC;
    g_props.Width = (WORD)w;
    g_props.Height = (WORD)h;
    g_props.Stride = stride;
    Main::pShareProps = &g_props;
    Main::bits = g_frame.data();
    Main::TargetPID = 1;
}

// 缓冲区之后 64 字节是否仍为哨兵值（检测越界写）
static bool CanaryOk() {
    const size_t frame_bytes = (size_t)Main::pShareProps->Stride * (size_t)Main::pShareProps->Height;
    for (size_t i = frame_bytes; i < g_frame.size(); ++i) {
        if (g_frame[i] != 0x7E) return false;
    }
    return true;
}

static BYTE* Pix(int x, int y) {
    return (BYTE*)Main::bits + (size_t)y * (size_t)Main::pShareProps->Stride + (size_t)x * 3;
}
static bool IsRed(int x, int y) {
    const BYTE* p = Pix(x, y);
    return p[2] > 200 && p[0] < 60 && p[1] < 60;
}
static bool IsBlue(int x, int y) {
    const BYTE* p = Pix(x, y);
    return p[0] > 200 && p[2] < 60 && p[1] < 60;
}
static bool IsBlack(int x, int y) {
    const BYTE* p = Pix(x, y);
    return p[0] == 0 && p[1] == 0 && p[2] == 0;
}
static void DumpPixel(const char* tag, int x, int y) {
    const BYTE* p = Pix(x, y);
    printf("  %s (%d,%d) = B:%u G:%u R:%u\n", tag, x, y, (unsigned)p[0], (unsigned)p[1], (unsigned)p[2]);
}

// 64x32、左半红右半蓝的 32bpp 位图
static HBITMAP MakeSourceBitmap(int w, int h) {
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) {
        if (bitmap) DeleteObject(bitmap);
        return nullptr;
    }
    BYTE* p = (BYTE*)bits;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            BYTE* px = p + (size_t)y * w * 4 + (size_t)x * 4;
            if (x < w / 2) {
                px[0] = 0; px[1] = 0; px[2] = 255;
            }
            else {
                px[0] = 255; px[1] = 0; px[2] = 0;
            }
            px[3] = 255;
        }
    }
    return bitmap;
}

// 32x64、上半红下半蓝的 32bpp 位图（竖向渐变用于检验缩放取样行）
static HBITMAP MakeBandedBitmap(int w, int h) {
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) {
        if (bitmap) DeleteObject(bitmap);
        return nullptr;
    }
    BYTE* p = (BYTE*)bits;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            BYTE* px = p + (size_t)y * w * 4 + (size_t)x * 4;
            if (y < h / 2) {
                px[0] = 0; px[1] = 0; px[2] = 255;
            }
            else {
                px[0] = 255; px[1] = 0; px[2] = 0;
            }
            px[3] = 255;
        }
    }
    return bitmap;
}

static bool WriteTestBmp(const wchar_t* path, int w, int h) {
    const int row = (w * 3 + 3) & ~3;
    const DWORD pixel_bytes = (DWORD)row * (DWORD)h;

    BITMAPFILEHEADER file_header = {};
    file_header.bfType = 0x4D42;
    file_header.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    file_header.bfSize = file_header.bfOffBits + pixel_bytes;

    BITMAPINFOHEADER info = {};
    info.biSize = sizeof(BITMAPINFOHEADER);
    info.biWidth = w;
    info.biHeight = h;
    info.biPlanes = 1;
    info.biBitCount = 24;
    info.biCompression = BI_RGB;
    info.biSizeImage = pixel_bytes;

    std::vector<BYTE> pixels(pixel_bytes, 0);
    for (int y = 0; y < h; ++y) {
        BYTE* dst = pixels.data() + (size_t)(h - 1 - y) * (size_t)row; // BMP 自下而上
        for (int x = 0; x < w; ++x) {
            BYTE* p = dst + (size_t)x * 3;
            if (x < w / 2) {
                p[0] = 0; p[1] = 0; p[2] = 255;
            }
            else {
                p[0] = 255; p[1] = 0; p[2] = 0;
            }
        }
    }

    FILE* f = _wfopen(path, L"wb");
    if (!f) return false;
    fwrite(&file_header, sizeof(file_header), 1, f);
    fwrite(&info, sizeof(info), 1, f);
    fwrite(pixels.data(), pixels.size(), 1, f);
    fclose(f);
    return true;
}

static std::string ToUtf8(const std::wstring& text) {
    if (text.empty()) return std::string();
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    std::string result((size_t)size, 0);
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &result[0], size, nullptr, nullptr);
    return result;
}

// 竖向图（32x64，上红下蓝）缩放到 128x128：检验缩放取样行没有越界/取错行
static void RunPortraitScaleTest() {
    HBITMAP banded = MakeBandedBitmap(32, 64);
    if (!banded) {
        printf("[FAIL] 创建竖向测试位图失败\n");
        ++g_fail;
        return;
    }
    RECT none = { 0, 0, 0, 0 };
    SetupTarget(128, 128);
    Check(Main::SetModifyVideoStreamFromBitmap(banded, none, none, 2), "竖向图绘制返回 true");
    Check(IsRed(60, 10), "竖向图上部为红");
    Check(IsBlue(60, 120), "竖向图下部为蓝");
    Check(IsBlack(10, 60) && IsBlack(120, 60), "竖向图左右为黑边");
    Check(CanaryOk(), "竖向图未越界写");
    DeleteObject(banded);
}

static LRESULT CALLBACK TestWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps = {};
        HDC dc = BeginPaint(hWnd, &ps);
        EndPaint(hWnd, &ps);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// 窗口截图路径：SetModifyVideoStreamFromhWnd -> CaptureWindow
static void RunWindowCaptureTest() {
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = TestWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hbrBackground = CreateSolidBrush(RGB(0, 255, 0));
    wc.lpszClassName = L"JK2ModifyVideoStreamTestWnd";
    if (!RegisterClassExW(&wc)) {
        printf("[FAIL] 注册测试窗口类失败\n");
        ++g_fail;
        return;
    }
    HWND wnd = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"t", WS_POPUP | WS_VISIBLE,
                               20, 20, 200, 100, nullptr, nullptr, wc.hInstance, nullptr);
    if (!wnd) {
        printf("[FAIL] 创建测试窗口失败\n");
        ++g_fail;
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        DeleteObject(wc.hbrBackground);
        return;
    }
    ShowWindow(wnd, SW_SHOW);
    UpdateWindow(wnd);
    Sleep(100);

    HBITMAP captured = win32::CaptureWindow(wnd, true);
    Check(captured != nullptr, "CaptureWindow 返回位图");
    if (captured) {
        const win32::PixelData pixels = win32::GetBitmapPixels(captured);
        Check(pixels.Width() == 200 && pixels.Height() == 100, "窗口截图尺寸为 200x100");
        DeleteObject(captured);
    }

    RECT none = { 0, 0, 0, 0 };
    SetupTarget(128, 64);
    Check(Main::SetModifyVideoStreamFromhWnd(wnd, none, none, 2), "窗口截图绘制返回 true");
    size_t green = 0;
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 128; ++x) {
            const BYTE* p = Pix(x, y);
            if (p[1] > 200 && p[0] < 60 && p[2] < 60) ++green;
        }
    }
    printf("  [info] 窗口截图绿色像素占比 %.1f%%\n", 100.0 * (double)green / (128.0 * 64.0));
    Check(CanaryOk(), "窗口截图未越界写");

    DestroyWindow(wnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    DeleteObject(wc.hbrBackground);
}

// 1) 位图直接绘制：缩放、居中、裁剪、模式校验、非 4 对齐行距
static void RunBitmapTests() {
    RECT none = { 0, 0, 0, 0 };

    // 128x64：宽高比一致，铺满
    SetupTarget(128, 64);
    Check(Main::SetModifyVideoStreamFromBitmap(g_src, none, none, 2), "128x64 绘制返回 true");
    if (!(IsRed(8, 8) && IsRed(48, 8))) {
        DumpPixel("128x64", 8, 8);
        DumpPixel("128x64", 48, 8);
        DumpPixel("128x64", 64, 8);
        DumpPixel("128x64", 120, 8);
    }
    Check(IsRed(8, 8) && IsRed(48, 8), "128x64 左半为红");
    Check(IsBlue(64, 8) && IsBlue(120, 8), "128x64 右半为蓝");
    Check(CanaryOk(), "128x64 未越界写");

    // 128x128：上下留黑边，图像居中
    SetupTarget(128, 128);
    Check(Main::SetModifyVideoStreamFromBitmap(g_src, none, none, 2), "128x128 绘制返回 true");
    Check(IsBlack(10, 10) && IsBlack(120, 10), "128x128 顶部黑边");
    Check(IsBlack(10, 120) && IsBlack(120, 120), "128x128 底部黑边");
    Check(IsRed(10, 64), "128x128 中部左侧为红");
    Check(IsBlue(120, 64), "128x128 中部右侧为蓝");
    Check(CanaryOk(), "128x128 未越界写");

    // 裁剪：cutrc.left/top 为偏移，right/bottom 为宽高
    const RECT cut = { 16, 8, 32, 16 };
    SetupTarget(128, 128);
    Check(Main::SetModifyVideoStreamFromBitmap(g_src, none, cut, 2), "裁剪绘制返回 true");
    Check(IsRed(10, 64), "裁剪后左侧为红");
    Check(IsBlue(120, 64), "裁剪后右侧为蓝");
    Check(IsBlack(10, 31) && IsBlack(10, 96), "裁剪后上下为黑边");
    Check(CanaryOk(), "裁剪后未越界写");

    // 拉伸模式
    SetupTarget(100, 30);
    Check(Main::SetModifyVideoStreamFromBitmap(g_src, none, none, 1), "拉伸模式返回 true");
    Check(IsRed(10, 15), "拉伸左侧为红");
    Check(IsBlue(90, 15), "拉伸右侧为蓝");
    Check(CanaryOk(), "拉伸后未越界写");

    // 不支持的模式必须拒绝，且不能写坏缓冲
    SetupTarget(128, 128);
    Check(!Main::SetModifyVideoStreamFromBitmap(g_src, none, none, 3), "模式 3 被拒绝");
    Check(Pix(0, 0)[0] == 0xCC, "模式 3 未写入缓冲");

    // 行距非 4 字节对齐（101*3=303 -> 304）
    SetupTarget(101, 64);
    Check(Main::SetModifyVideoStreamFromBitmap(g_src, none, none, 2), "101x64 绘制返回 true");
    Check(IsRed(10, 30), "101x64 左侧为红");
    Check(IsBlue(100, 30), "101x64 最右列为蓝");
    Check(IsBlack(100, 60) && IsBlack(100, 3), "101x64 上下为黑边");
    bool padding_clean = true;
    for (int y = 0; y < 64; ++y) {
        if (g_frame[(size_t)y * 304 + 303] != 0) padding_clean = false;
    }
    Check(padding_clean, "101x64 行尾填充字节已被清零");
    Check(CanaryOk(), "101x64 未越界写");
}

// 2) 文件载入 + 屏幕尺寸变化后重绘
static void RunFileAndResizeTests() {
    wchar_t temp_path[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, temp_path)) {
        printf("[FAIL] 无法取得临时目录\n");
        ++g_fail;
        return;
    }
    const std::wstring bmp_path = std::wstring(temp_path) + L"jk2_modifyvideostream_test.bmp";
    if (!WriteTestBmp(bmp_path.c_str(), 64, 32)) {
        printf("[FAIL] 无法写入测试图片\n");
        ++g_fail;
        return;
    }

    // 用真实共享内存 + DIB 模拟运行环境（重载尺寸会重新创建 DIB）
    const wchar_t* kName = L"JK2ModifyVideoStreamTest";
    if (!Main::Shm.Create(kName, sizeof(ShareMain) + SHMSIZE) && !Main::Shm.Open(kName)) {
        printf("[FAIL] 创建共享内存失败\n");
        ++g_fail;
        return;
    }
    if (!Main::ShmView.OpenView(&Main::Shm, true)) {
        printf("[FAIL] 映射共享内存失败\n");
        ++g_fail;
        return;
    }
    ShareMain* props = new (Main::ShmView.get()) ShareMain;
    props->Width = 128;
    props->Height = 64;
    props->Stride = (128 * 3 + 3) & ~3;
    Main::pShareProps = props;
    Main::TargetPID = 1;
    if (!Main::InitDC() || !Main::InitBitmap()) {
        printf("[FAIL] 初始化 DIB 失败\n");
        ++g_fail;
        return;
    }
    Main::Injected = true;

    const std::string utf8_path = ToUtf8(bmp_path);
    RECT none = { 0, 0, 0, 0 };
    Check(Main::SetModifyVideoStreamFromFile(utf8_path, none, none, 2), "载入图片返回 true");
    Check(IsRed(8, 8) && IsBlue(120, 8), "载入图片按 128x64 铺满");

    // 屏幕变大：静态图片应按新尺寸重绘（等比、居中），而不是留下空白
    Check(Main::ReLoadModifyVideoStreamTargetSize(MAKELONG(300, 200)), "重载为 300x200 返回 true");
    Check(props->Width == 300 && props->Height == 200, "共享内存尺寸已更新为 300x200");
    Check(props->Stride == 900, "共享内存行距已更新为 900");
    Check(IsBlack(150, 10), "300x200 顶部黑边");
    Check(IsBlack(150, 190), "300x200 底部黑边");
    Check(IsRed(10, 90), "300x200 左侧为红");
    Check(IsBlue(290, 90), "300x200 右侧为蓝");

    // 宽度非 4 对齐：行距变为 904
    Check(Main::ReLoadModifyVideoStreamTargetSize(MAKELONG(301, 200)), "重载为 301x200 返回 true");
    Check(props->Stride == 904, "行距已更新为 904");
    Check(IsRed(0, 90), "301x200 第 0 列为红");
    Check(IsBlue(300, 90), "301x200 最后一列为蓝");
    Check(IsBlack(300, 10) && IsBlack(0, 10), "301x200 顶部黑边");

    // Size 为 0：退回当前屏幕尺寸
    Check(Main::ReLoadModifyVideoStreamTargetSize(0), "Size=0 时按屏幕尺寸重载");
    Check(props->Width == (WORD)GetSystemMetrics(SM_CXSCREEN) &&
          props->Height == (WORD)GetSystemMetrics(SM_CYSCREEN), "尺寸已退回屏幕尺寸");

    // 视频播放中（VideoInfo->loaded）重载尺寸时不应重绘静态图片
    static Main::Video video_state;
    video_state.loaded = true;
    Main::VideoInfo = &video_state;
    Check(Main::ReLoadModifyVideoStreamTargetSize(MAKELONG(200, 100)), "视频播放中重载返回 true");
    bool all_black = true;
    for (int y = 0; y < 100 && all_black; ++y) {
        for (int x = 0; x < 200; ++x) {
            const BYTE* p = Pix(x, y);
            if (p[0] != 0 || p[1] != 0 || p[2] != 0) {
                all_black = false;
                break;
            }
        }
    }
    Check(all_black, "视频播放中不重绘静态图片");
    Main::VideoInfo = nullptr;

    Main::UnInitBitmap();
    Main::UnInitDC();
    Main::ShmView.CloseView();
    Main::Shm.Close();
    Main::bits = nullptr;
    Main::pShareProps = nullptr;
    Main::Injected = false;
    DeleteFileW(bmp_path.c_str());
}

// 3) 功能开关：FeatureType 必须映射到正确的共享内存字段与本地状态
static void RunFeatureSwitchTests() {
    ShareMain props;
    Main::pShareProps = &props;
    Main::TargetPID = 1;
    Main::Lasterr = CORE_SUCCESS;

    struct FeatureCase {
        Main::FeatureType type;
        bool ShareMain::* share_field;
        bool* local_state;
        const char* name;
    };
    const FeatureCase cases[] = {
        { Main::FeatureType::DisableRemoteControl,    &ShareMain::DisableRemoteControl,          &Main::DisableRemoteControl,    "DisableRemoteControl" },
        { Main::FeatureType::DisableBlockInput,       &ShareMain::DisableBlockInput,             &Main::DisableBlockInput,       "DisableBlockInput" },
        { Main::FeatureType::DisableControlerTopmost, &ShareMain::DisableControlerWindowTopmost, &Main::DisableControlerTopmost, "DisableControlerTopmost" },
        { Main::FeatureType::DisableRemoteShutdown,   &ShareMain::DisableRemoteShutdown,         &Main::DisableRemoteShutdown,   "DisableRemoteShutdown" },
        { Main::FeatureType::DisableRemoteRun,        &ShareMain::DisableRemoteRun,              &Main::DisableRemoteRun,        "DisableRemoteRun" },
        { Main::FeatureType::DisableCloseProgram,     &ShareMain::DisableCloseProgram,           &Main::DisableCloseProgram,     "DisableCloseProgram" },
        { Main::FeatureType::DisableCheckProcesses,   &ShareMain::DisableCheckProcesses,         &Main::DisableCheckProcesses,   "DisableCheckProcesses" },
    };

    char what[256] = {};
    for (const auto& c : cases) {
        snprintf(what, sizeof(what), "%s 置 true 返回 true", c.name);
        Check(Main::SetFeatureofControler(c.type, true), what);
        snprintf(what, sizeof(what), "%s 置 true 后共享内存与本地状态同步", c.name);
        Check(props.*(c.share_field) == true && *(c.local_state) == true, what);

        snprintf(what, sizeof(what), "%s 置 false 返回 true", c.name);
        Check(Main::SetFeatureofControler(c.type, false), what);
        snprintf(what, sizeof(what), "%s 置 false 后共享内存与本地状态同步", c.name);
        Check(props.*(c.share_field) == false && *(c.local_state) == false, what);
    }

    // DWORD 重载走同一条映射
    Check(Main::SetFeatureofControler(Main::FeatureType::DisableRemoteShutdown, static_cast<DWORD>(1)),
          "DWORD 重载置 true 返回 true");
    Check(props.DisableRemoteShutdown == true && Main::DisableRemoteShutdown == true,
          "DWORD 重载双端同步为 true");

    // ResumeSettings：本地状态 -> 共享内存，全部成功时返回 true
    for (const auto& c : cases) {
        props.*(c.share_field) = false;
        *(c.local_state) = true;
    }
    Main::EnableModifyVideoStream = false;
    Check(Main::ResumeSettings(), "ResumeSettings 全部成功返回 true");
    bool all_restored = true;
    for (const auto& c : cases)
        if (!(props.*(c.share_field)) || !(*(c.local_state))) all_restored = false;
    Check(all_restored, "ResumeSettings 把全部开关恢复到共享内存");

    // 恢复全局状态，避免影响其他用例
    Main::pShareProps = nullptr;
    Main::TargetPID = 0;
    Main::Lasterr = CORE_SUCCESS;
    for (const auto& c : cases) *(c.local_state) = false;
}

// 4) 已下沉 / 已归位的公共工具：C_StringReplaceAll、IsFullScreenWindow、错误文案映射
static void RunMovedHelperTests() {
    {
        char* r = nbase::C_StringReplaceAll("a-b-c", "-", "_");
        Check(r != nullptr && strcmp(r, "a_b_c") == 0, "C_StringReplaceAll 窄字符全部替换");
        free(r);
    }
    {
        char* r = nbase::C_StringReplaceAll("x.y", ".", "::");
        Check(r != nullptr && strcmp(r, "x::y") == 0, "C_StringReplaceAll 替换为更长的子串");
        free(r);
    }
    {
        char* r = nbase::C_StringReplaceAll("keep", "", "X");
        Check(r != nullptr && strcmp(r, "keep") == 0, "C_StringReplaceAll 空查找串时原样复制");
        free(r);
    }
    {
        char* r = nbase::C_StringReplaceAll("no-match", "zz", "x");
        Check(r != nullptr && strcmp(r, "no-match") == 0, "C_StringReplaceAll 无匹配时原样复制");
        free(r);
    }
    Check(nbase::C_StringReplaceAll(nullptr, "a", "b") == nullptr, "C_StringReplaceAll 空源返回 nullptr");
    Check(nbase::C_StringReplaceAll("a", nullptr, "b") == nullptr, "C_StringReplaceAll 空查找参数返回 nullptr");
    {
        wchar_t* r = nbase::C_StringReplaceAll(L"甲-乙-丙", L"-", L"+");
        Check(r != nullptr && wcscmp(r, L"甲+乙+丙") == 0, "C_StringReplaceAll 宽字符全部替换");
        free(r);
    }

    Check(wcscmp(GetErrorMessage(CORE_CONTROLER_NOT_OPENED), L"控制端未被打开，重新选择电子教室进程后重试。") == 0,
          "GetErrorMessage 映射 CORE_CONTROLER_NOT_OPENED");
    Check(wcscmp(GetErrorMessage(0x7FFFFFFF), L"") == 0, "GetErrorMessage 未知码返回空串");
    Check(wcscmp(GetExceptionReason(0xC0000005), L"访问违例（内存读写错误）") == 0, "GetExceptionReason 映射访问违例");

    const int screen_w = GetSystemMetrics(SM_CXSCREEN);
    const int screen_h = GetSystemMetrics(SM_CYSCREEN);
    HWND full = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP | WS_VISIBLE,
                                0, 0, screen_w, screen_h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (full) {
        Check(IsFullScreenWindow(full), "IsFullScreenWindow 识别整屏窗口");
        DestroyWindow(full);
    }
    else {
        Check(false, "创建整屏测试窗口");
    }
    // 注意：不能用 small 作变量名，Windows SDK 的 rpcndr.h 里 #define small char
    HWND tiny = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP | WS_VISIBLE,
                                10, 10, 100, 50, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (tiny) {
        Check(!IsFullScreenWindow(tiny), "IsFullScreenWindow 拒绝小窗口");
        DestroyWindow(tiny);
    }
    else {
        Check(false, "创建小测试窗口");
    }
}

int main() {
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        printf("GDI+ 初始化失败\n");
        return 2;
    }

    g_src = MakeSourceBitmap(64, 32);
    if (!g_src) {
        printf("创建测试位图失败\n");
        return 2;
    }

    RunBitmapTests();
    RunPortraitScaleTest();
    RunWindowCaptureTest();
    RunFileAndResizeTests();
    RunFeatureSwitchTests();
    RunMovedHelperTests();

    DeleteObject(g_src);
    Gdiplus::GdiplusShutdown(token);

    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}

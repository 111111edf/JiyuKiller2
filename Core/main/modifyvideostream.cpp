#include "Core/main/main.h"
#include "Base/win32/dwm_util.h"
#include "Base/win32/picture_util.h"
#include "Base/win32/platform_string_util.h"
#include "Base/win32/path_util.h"
#include "Core/image/picture_util.h"
#include "logger/LiteLog.hpp"
#include <gdiplus.h>
#include <mutex>
#include <vector>
using namespace Gdiplus;
using namespace nbase;
namespace Main {

namespace {

// 把像素数据裁剪、缩放并居中写入共享内存帧缓冲（24bpp）。
// 位图 -> 像素统一由 Base/win32/picture_util 的 PixelData 表示（32bpp BGRA、自上而下），
// 裁剪、缩放、居中复用 Core/image/picture_util 的 CropImage / ScaleImage（24bpp BGR）。
// 行距统一由 Main::ShareFrameStride 计算（见 main.h），不在各调用点重算。
bool WriteFrameToShare(const win32::PixelData& pixels, const RECT& cutrc, int type) {
    if (TargetPID == 0) return false;
    if (!pShareProps) return false;
    if (!bits || pShareProps->Width <= 0 || pShareProps->Height <= 0) {
        LOG_ERROR("绘制视频帧失败：共享内存位图无效（bits=%p，宽=%d，高=%d）",
                  (void*)bits,
                  pShareProps ? (int)pShareProps->Width : 0,
                  pShareProps ? (int)pShareProps->Height : 0);
        return false;
    }
    if (pixels.Empty()) {
        LOG_ERROR("绘制视频帧失败：输入位图没有像素数据");
        return false;
    }
    // CalcRect 的模式 3 与未知模式可能把画面写到目标矩形之外，这里只接受 1 / 2
    if (type != 1 && type != 2) {
        LOG_ERROR("绘制视频帧失败：不支持的缩放模式 %d", type);
        return false;
    }

    const int imgW = pixels.Width();
    const int imgH = pixels.Height();

    // 防御：超大图片会让下面的 24bpp 临时缓冲耗尽内存（共享缓冲最大 64MB，
    // 远超任何屏幕的图片都没有意义）
    if ((size_t)imgW * (size_t)imgH > 20u * 1024u * 1024u) {
        LOG_ERROR("绘制视频帧失败：图片尺寸过大（%dx%d）", imgW, imgH);
        return false;
    }

    // 1. 裁剪区域：cutrc.right / cutrc.bottom 表示宽 / 高，越界部分收缩到图像内
    int left = 0;
    int top = 0;
    int width = imgW;
    int height = imgH;
    if (cutrc.right > 0 && cutrc.bottom > 0) {
        left = cutrc.left;
        top = cutrc.top;
        width = cutrc.right;
        height = cutrc.bottom;

        if (left < 0) left = 0;
        if (top < 0) top = 0;
        if (left + width > imgW) width = imgW - left;
        if (top + height > imgH) height = imgH - top;
        if (width <= 0 || height <= 0) {
            LOG_ERROR("绘制视频帧失败：裁剪区域无效（原始 cutrc=%d,%d %dx%d，修正后 left=%d top=%d width=%d height=%d）",
                      cutrc.left, cutrc.top, cutrc.right, cutrc.bottom,
                      left, top, width, height);
            return false;
        }
    }

    // 2. 统一转成 24bpp BGR：共享内存里的帧、CropImage / ScaleImage 都是 24bpp
    std::vector<BYTE> source((size_t)imgW * (size_t)imgH * 3, 0);
    for (int y = 0; y < imgH; ++y) {
        const BYTE* src_row = pixels.Row(y);
        BYTE* dst_row = source.data() + (size_t)y * (size_t)imgW * 3;
        for (int x = 0; x < imgW; ++x) {
            dst_row[x * 3 + 0] = src_row[x * 4 + 0];
            dst_row[x * 3 + 1] = src_row[x * 4 + 1];
            dst_row[x * 3 + 2] = src_row[x * 4 + 2];
        }
    }

    // 3. 裁剪：指针前移并更新尺寸
    void* pCrop = source.data();
    POINT crop_size = { imgW, imgH };
    const RECT crop_rect = { left, top, left + width, top + height };
    if (!CropImage(pCrop, crop_size, crop_rect)) {
        LOG_ERROR("绘制视频帧失败：裁剪失败（区域=%d,%d %dx%d）", left, top, width, height);
        return false;
    }

    // 4. 缩放 + 居中写入目标 24bpp 缓冲
    const int dstW = (int)pShareProps->Width;
    const int dstH = (int)pShareProps->Height;
    const int stride = ShareFrameStride(dstW);

    // 先把整帧清成黑色：留白（letterbox）部分和不属于画面的像素都归零，
    // 避免留下上一帧的内容
    ZeroMemory(bits, (size_t)stride * (size_t)dstH);

    // ScaleImage 只能按 dstW * 3 的行距写，共享内存 DIB 的行距可能是 4 字节对齐后的值，
    // 因此先把画面写进紧凑缓冲，再按真实行距拷进共享内存
    std::vector<BYTE> frame;
    BYTE* pFrame = (BYTE*)bits;
    if (stride != dstW * 3) {
        frame.assign((size_t)dstW * (size_t)dstH * 3, 0);
        pFrame = frame.data();
    }

    const RECT src_rect = { 0, 0, crop_size.x, crop_size.y };
    const RECT dst_rect = { 0, 0, dstW, dstH };
    if (!ScaleImage(pCrop, src_rect, pFrame, dst_rect, type)) {
        LOG_ERROR("绘制视频帧失败：缩放失败（源=%dx%d，目标=%dx%d）", crop_size.x, crop_size.y, dstW, dstH);
        return false;
    }
    if (!frame.empty()) {
        for (int y = 0; y < dstH; ++y) {
            memcpy((BYTE*)bits + (size_t)y * (size_t)stride,
                   frame.data() + (size_t)y * (size_t)dstW * 3,
                   (size_t)dstW * 3);
        }
    }
    return true;
}

// SetModifyVideoStreamFromFile 载入的静态图片缓存。
// 屏幕尺寸变化时用它按新尺寸重绘，所以保存解码后的原始像素，而不是已缩放的帧。
struct StaticImageCache {
    win32::PixelData pixels;
    RECT cutrc = { 0 };
    int type = 2;
    bool valid = false;
};

StaticImageCache g_static_image;
std::mutex g_static_image_mtx;

// 调用方必须持有 g_static_image_mtx
bool RenderCachedStaticImage() {
    if (!g_static_image.valid || g_static_image.pixels.Empty())
        return false;
    return WriteFrameToShare(g_static_image.pixels, g_static_image.cutrc, g_static_image.type);
}

void ReleaseStaticImage() {
    std::lock_guard<std::mutex> lock(g_static_image_mtx);
    g_static_image.pixels.Clear();
    g_static_image.valid = false;
}

// GDI+ 只用来解码图片文件，像素统一交给 PixelData 处理
win32::PixelData LoadPixelDataFromFile(const std::wstring& path) {
    win32::PixelData pixels;
    Bitmap bitmap(path.c_str());
    if (bitmap.GetLastStatus() != Ok)
        return pixels;

    const int width = (int)bitmap.GetWidth();
    const int height = (int)bitmap.GetHeight();
    if (width <= 0 || height <= 0)
        return pixels;

    Rect rect(0, 0, width, height);
    BitmapData data = {};
    if (bitmap.LockBits(&rect, ImageLockModeRead, PixelFormat32bppARGB, &data) != Ok)
        return pixels;

    pixels.CopyFrom(data.Scan0, width, height, (int)data.Stride);
    bitmap.UnlockBits(&data);
    return pixels;
}

} // namespace

// 视频信息结构体
bool SetEnableModifyVideoStream(bool val) {
    Lasterr = CORE_SUCCESS;
    if (TargetPID == 0) {
        LOG_ERROR("尚未选择控制端，此功能不可用");
        Lasterr = CORE_CONTROLER_NOT_OPENED;
        return false;
    }
    if (!pShareProps) {
        LOG_ERROR("共享内存尚未初始化，此功能不可用");
        Lasterr = CORE_CONTROLER_NOT_INJECTED;
        return false;
    }
    if (val) {
        // 重复启用时复用已有状态：重新 new 会丢掉 loaded 标记并泄漏上一份 Video
        if (!VideoInfo) VideoInfo = new Video;
        // 只探测解码插件是否随程序分发，探测完立即释放，不长期持有句柄
        HMODULE hDecoder = LoadLibraryW((win32::GetCurrentModuleDirectory() + std::wstring(L"avcodec-61.dll")).c_str());
        bDecoderAllExist = hDecoder != NULL;
        if (hDecoder) FreeLibrary(hDecoder);
        if (!bDecoderAllExist) {
            LOG_WARN("未安装解码插件！视频、GIF动画将无法被载入");
        }
    }
    else {
        DestroyModifyVideoStreamVideo();
        delete VideoInfo;
        VideoInfo = nullptr;
    }
    pShareProps->EnableModifyVideoStream = val;
    EnableModifyVideoStream = pShareProps->EnableModifyVideoStream;
    EnableModifyVideoStream ? LOG_INFO("‘阻止受控端软件监控屏幕’已启用") : LOG_INFO("‘阻止受控端软件监控屏幕’已关闭");
    return true;
}
bool SetModifyVideoStreamVideoTogglePause(bool state) {
    if (!pShareProps) {
        LOG_ERROR("共享内存尚未初始化，此功能不可用");
        return false;
    }
    if (!VideoInfo || !VideoInfo->loaded) {
        LOG_ERROR("未播放视频");
        return false;
    }
    state ? player.pause() : player.resume();
    return true;
}
void DestroyModifyVideoStreamVideo() {
    ReleaseStaticImage();
    if (!EnableModifyVideoStream || !VideoInfo || !VideoInfo->loaded) {
        LOG_INFO("尚未载入视频，无需清理");
        return;
    }
    VideoSrc.clear();
    player.stop();
    player.close();
    Sleep(750);
    VideoInfo->loaded = false;
    LOG_INFO("视频播放器已清理！");
}
void OnModifyVideoStreamVideoFrame(const FFPlayer::VideoFrame&, int64_t) {
    frameSeq.fetch_add(1, std::memory_order_release);
    PostMessageW(hWnd, WM_ONVIDEOFRAME, (WPARAM)Main::OnModifyVideoStreamVideoFrame, NULL);
}
bool SetModifyVideoStreamVideoFromFile(const std::string& src) {
    if (src.empty()) {
        LOG_ERROR("文件名为空");
        return false;
    }
    static std::atomic<bool> switching{ false };
    if (switching.exchange(true)) return false;
    struct SwitchGuard { ~SwitchGuard() { switching.store(false); } } _g;

    Lasterr = CORE_CONTROLER_NOT_INJECTED;
    if (!pShareProps) {
        LOG_ERROR("共享内存尚未初始化，此功能不可用");
        return false;
    }
    if (!EnableModifyVideoStream) {
        LOG_ERROR("必须先启用功能‘阻止受控端软件监控屏幕’才可启用当前功能！");
        Lasterr = CORE_FEATURE_NOT_ENABLED;
        return false;
    }
    if (!bDecoderAllExist) {
        LOG_WARN("未安装解码插件！视频、GIF动画将无法被载入");
        Lasterr = CORE_MISSING_DECODER;
        return SetModifyVideoStreamFromFile(src);
    }
    VideoSrc.clear();
    player.stop();
    opt.out_fmt = FFPlayer::PixelFmt::BGR24;
    opt.out_width = pShareProps->Width;
    opt.out_height = pShareProps->Height;
    opt.letterbox = true;
    opt.hw_mode = FFPlayer::HwFrameMode::DownloadToSystem;
    opt.sync_to_pts = true;
    opt.loop = true;
    opt.enable_hw = true;
    // 本功能只把画面写入共享内存，没有音频输出通道；避免无谓的音频解码。
    opt.enable_audio = false;
    opt.external_buf = bits;
    opt.external_stride = ShareFrameStride(pShareProps->Width);
    opt.external_size = opt.external_stride * pShareProps->Height;
    player.set_frame_callback(OnModifyVideoStreamVideoFrame);
    if (!player.open(src.c_str(), opt)) {
        Lasterr = CORE_FFMPEG_ERROR;
        LOG_WARN("解码器错误，原因：%s", player.last_error());
        return false;
    }
    player.start();
    // 视频帧会持续覆盖共享内存，静态图片缓存不再需要
    ReleaseStaticImage();
    VideoInfo->loaded = true;
    VideoSrc = src;
    LOG_INFO("媒体载入成功！");
    return true;
}
bool SetModifyVideoStreamVideoFromFile(const std::wstring& src) {
    std::string _src;
    if (!win32::UnicodeToMBCS(src, _src)) return false;
    return SetModifyVideoStreamVideoFromFile(_src);
}
const std::string GetFFmpegError() {
    return player.last_error();
}
const std::wstring GetFFmpegErrorW() {
    std::wstring player_last_error = std::wstring();
    if (!win32::MBCSToUnicode(GetFFmpegError(), player_last_error)) return std::wstring();
    return player_last_error;
}
bool SetModifyVideoStreamFromFile(const std::string& src, RECT rc, RECT cutrc, int type) {
    if (TargetPID == 0) {
        LOG_ERROR("尚未选择控制端，此功能不可用");
        return false;
    }
    if (!pShareProps) {
        LOG_ERROR("共享内存尚未初始化");
        return false;
    }
    if (!bits) {
        LOG_ERROR("媒体数据内容为空！");
        return false;
    }
    if (pShareProps->Width <= 0 || pShareProps->Height <= 0) {
        LOG_ERROR("媒体尺寸信息异常！尺寸：%lux%lu", (DWORD)pShareProps->Width, (DWORD)pShareProps->Height);
        return false;
    }
    ZeroMemory(bits, (size_t)ShareFrameStride(pShareProps->Width) * pShareProps->Height);
    std::wstring w_src;
    nbase::win32::MBCSToUnicode(src, w_src, CP_UTF8);
    win32::PixelData pixels = LoadPixelDataFromFile(w_src);
    if (pixels.Empty()) {
        LOG_ERROR("媒体载入失败：无法解码图片 %s", src.c_str());
        return false;
    }

    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(g_static_image_mtx);
        // 缓存原始像素，屏幕尺寸变化时按新尺寸重绘
        g_static_image.pixels = std::move(pixels);
        g_static_image.cutrc = cutrc;
        g_static_image.type = type;
        g_static_image.valid = true;
        ok = RenderCachedStaticImage();
        if (!ok) {
            g_static_image.pixels.Clear();
            g_static_image.valid = false;
        }
    }
    if (!ok) return false;

    Lasterr = CORE_SUCCESS;
    LOG_INFO("媒体载入成功！");
    VideoSrc = src;
    return true;
}
bool SetModifyVideoStreamFromhWnd(HWND hWnd, RECT rc, RECT cutrc, int type) {
    if (TargetPID == 0) return false;
    if (!pShareProps || !bits || pShareProps->Width <= 0 || pShareProps->Height <= 0) return false;
    // 复用 picture_util 的窗口截图：抓取客户区像素
    HBITMAP hBitmap = win32::CaptureWindow(hWnd, true);
    if (!hBitmap) {
        LOG_ERROR("绘制视频帧失败：无法截取窗口画面");
        return false;
    }
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(g_static_image_mtx);
        // 画面来源换成窗口截图，缩放时不再重绘之前载入的图片
        g_static_image.pixels.Clear();
        g_static_image.valid = false;
        ok = SetModifyVideoStreamFromBitmap(hBitmap, rc, cutrc, type);
    }
    ::DeleteObject(hBitmap);
    return ok;
}
bool SetModifyVideoStreamFromBitmap(HBITMAP hBitmap, RECT rc, RECT cutrc, int type) {
    if (!hBitmap) {
        LOG_ERROR("绘制视频帧失败：输入位图为空");
        return false;
    }
    // 复用 picture_util：位图 -> 32bpp BGRA 像素（自上而下）
    const win32::PixelData pixels = win32::GetBitmapPixels(hBitmap);
    if (pixels.Empty()) {
        LOG_ERROR("绘制视频帧失败：无法读取位图像素");
        return false;
    }
    return WriteFrameToShare(pixels, cutrc, type);
}
bool ReLoadModifyVideoStreamTargetSize(DWORD Size) {
    if (!Injected) {
        LOG_INFO("尚未注入控制端，跳过调整视频流尺寸");
        return false;
    }
    if (!pShareProps || !bits) {
        LOG_INFO("尚未初始化共享内存，跳过调整视频流尺寸");
        return false;
    }
    WORD w = LOWORD(Size);
    WORD h = HIWORD(Size);
    if (w == 0 || h == 0) {
        w = (WORD)GetSystemMetrics(SM_CXSCREEN);
        h = (WORD)GetSystemMetrics(SM_CYSCREEN);
    }
    LOG_INFO("屏幕大小被改变，正在调整视频流尺寸");
    const DWORD new_stride = static_cast<DWORD>(ShareFrameStride(w));
    const DWORD new_size = new_stride * h;
    if (new_size > SHMSIZE) {
        LOG_ERROR("共享内存不足，无法调整到 %dx%d", w, h);
        return false;
    }
    auto guard = player.begin_resize();
    InterlockedIncrement(&pShareProps->generation);   // 奇 = 写入中
    pShareProps->Width = w;
    pShareProps->Height = h;
    pShareProps->Stride = new_stride;
    if (!InitBitmap()) {
        InterlockedIncrement(&pShareProps->generation);
        // 让 dispatch 走内部路径，不写野指针
        guard.set_output(w, h, 0, 0, nullptr);
        return false;
    }
    ZeroMemory(bits, new_size);
    // 通过 SetModifyVideoStreamFromFile 载入的静态图片按新尺寸重绘一次；
    // 视频播放中帧会由播放器的 set_output 持续写入，此时不重绘
    {
        std::lock_guard<std::mutex> lock(g_static_image_mtx);
        if (!VideoInfo || !VideoInfo->loaded)
            RenderCachedStaticImage();
    }

    guard.set_output(w, h, new_stride, new_size, bits);
    InterlockedIncrement(&pShareProps->generation);   // 偶 = 稳定
    MemoryBarrier();

    CustomRemoteCallRefush(UPDATEMODIFYVIDEORECT, NULL, NULL);
    return true;
}
}

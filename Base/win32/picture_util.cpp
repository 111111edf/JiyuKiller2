#include "Base/win32/picture_util.h"

#if defined(OS_WIN)

#include "Base/win32/process_util.h"
#include <shellapi.h>
#include <cstring>
#include <vector>

namespace nbase {
namespace win32 {

namespace {

// ---------------------------------------------------------------------------
// DC 与 DIB 的小工具
// ---------------------------------------------------------------------------

// ReleaseDC 的 RAII 封装：owner 为 nullptr 表示屏幕 DC
class ScopedDC
{
public:
    ScopedDC(HDC dc, HWND owner) : dc_(dc), owner_(owner) {}
    ~ScopedDC()
    {
        if (dc_)
            ::ReleaseDC(owner_, dc_);
    }

    ScopedDC(const ScopedDC&) = delete;
    ScopedDC& operator=(const ScopedDC&) = delete;

    HDC Get() const { return dc_; }
    explicit operator bool() const { return dc_ != nullptr; }

private:
    HDC dc_ = nullptr;
    HWND owner_ = nullptr;
};

// DeleteDC 的 RAII 封装
class ScopedMemoryDC
{
public:
    explicit ScopedMemoryDC(HDC reference) : dc_(::CreateCompatibleDC(reference)) {}
    ~ScopedMemoryDC()
    {
        if (dc_)
            ::DeleteDC(dc_);
    }

    ScopedMemoryDC(const ScopedMemoryDC&) = delete;
    ScopedMemoryDC& operator=(const ScopedMemoryDC&) = delete;

    HDC Get() const { return dc_; }
    explicit operator bool() const { return dc_ != nullptr; }

private:
    HDC dc_ = nullptr;
};

// 32bpp 自上而下 DIB 的头部，行顺序与 PixelData 一致
BITMAPINFO MakeTopDownBitmapInfo(int width, int height)
{
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height; // 负值：自上而下
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    return bmi;
}

// 创建 32bpp DIB；pixels 非空时按 PixelData 的布局直接填入
HBITMAP Create32BitDib(int width, int height, const BYTE* pixels)
{
    if (width <= 0 || height <= 0)
        return nullptr;

    BITMAPINFO bmi = MakeTopDownBitmapInfo(width, height);
    void* bits = nullptr;
    HBITMAP bitmap = ::CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap)
        return nullptr;
    if (!bits) {
        ::DeleteObject(bitmap);
        return nullptr;
    }
    if (pixels)
        memcpy(bits, pixels, (size_t)width * (size_t)height * PixelData::kBytesPerPixel);
    return bitmap;
}

// 1bpp AND 掩码位图；fill 为 0 时表示不额外遮挡（32bpp 图标由 alpha 决定透明）
HBITMAP CreateMonoMaskBitmap(int width, int height, BYTE fill)
{
    if (width <= 0 || height <= 0)
        return nullptr;
    const int stride = ((width + 15) / 16) * 2; // 1bpp 扫描行按 WORD 对齐
    std::vector<BYTE> bits((size_t)stride * (size_t)height, fill);
    return ::CreateBitmap(width, height, 1, 1, bits.data());
}

// cx / cy 传 0 时使用系统大图标尺寸
void NormalizeIconSize(int* cx, int* cy)
{
    if (*cx <= 0)
        *cx = ::GetSystemMetrics(SM_CXICON);
    if (*cy <= 0)
        *cy = ::GetSystemMetrics(SM_CYICON);
}

// 从 CF_DIB 数据创建 HBITMAP。
// 用 DIB section + 拷贝像素位实现：既能保留 32bpp 的 alpha 通道，
// 也能同时处理自上而下（biHeight < 0）与自下而上的数据。
HBITMAP CreateBitmapFromDib(HANDLE dib_handle)
{
    if (!dib_handle)
        return nullptr;

    const BITMAPINFO* info = static_cast<const BITMAPINFO*>(::GlobalLock(static_cast<HGLOBAL>(dib_handle)));
    if (!info)
        return nullptr;

    HBITMAP bitmap = nullptr;
    const BITMAPINFOHEADER& header = info->bmiHeader;
    if (header.biSize >= sizeof(BITMAPINFOHEADER) && header.biSize <= sizeof(BITMAPV5HEADER) &&
        header.biWidth > 0 && header.biHeight != 0 &&
        header.biBitCount > 0 && header.biBitCount <= 32) {
        // 像素位紧跟在头部与调色板之后
        size_t palette_bytes = 0;
        if (header.biBitCount <= 8) {
            const DWORD max_colors = 1u << header.biBitCount;
            DWORD colors = header.biClrUsed;
            if (colors == 0 || colors > max_colors)
                colors = max_colors;
            palette_bytes = (size_t)colors * sizeof(RGBQUAD);
        }
        else if (header.biCompression == BI_BITFIELDS) {
            palette_bytes = 3 * sizeof(DWORD);
        }
        const BYTE* source = reinterpret_cast<const BYTE*>(info) + header.biSize + palette_bytes;

        // DIB 扫描行按 4 字节对齐
        const size_t stride = (((size_t)header.biWidth * header.biBitCount + 31) / 32) * 4;
        const int height = header.biHeight < 0 ? -header.biHeight : header.biHeight;
        const size_t image_bytes = stride * (size_t)height;

        // 防御：剪贴板数据可能不完整，确认不会越界后再创建并拷贝
        const size_t header_bytes = (size_t)header.biSize + palette_bytes;
        const SIZE_T block_size = ::GlobalSize(static_cast<HGLOBAL>(dib_handle));
        if (block_size >= header_bytes && block_size - header_bytes >= image_bytes) {
            void* bits = nullptr;
            bitmap = ::CreateDIBSection(nullptr, info, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (bitmap && bits)
                memcpy(bits, source, image_bytes);
            else if (bitmap) {
                ::DeleteObject(bitmap);
                bitmap = nullptr;
            }
        }
    }

    ::GlobalUnlock(static_cast<HGLOBAL>(dib_handle));
    return bitmap;
}

// 系统图标只能用共享方式加载（hinst 为 NULL 时必须带 LR_SHARED），
// 共享句柄不能 DestroyIcon，因此复制一份交给调用方。
HICON LoadSystemIcon(LPCWSTR name, int cx, int cy)
{
    NormalizeIconSize(&cx, &cy);
    HICON shared = static_cast<HICON>(
        ::LoadImageW(nullptr, name, IMAGE_ICON, cx, cy, LR_SHARED | LR_DEFAULTCOLOR));
    if (!shared)
        return nullptr;
    return static_cast<HICON>(::CopyImage(shared, IMAGE_ICON, cx, cy, 0));
}

} // namespace

// ============================================================================
// 一、图标句柄的来源
// ============================================================================

int DefaultIconSize()
{
    return ::GetSystemMetrics(SM_CXICON);
}

HICON GetIconFromProcess(DWORD pid, int cx, int cy)
{
    NormalizeIconSize(&cx, &cy);
    const std::wstring path = win32::GetProcessPath(pid);
    if (path.empty())
        return GetSystemIcon(IDI_APPLICATION, cx, cy);
    return GetIconFromProcessPath(path, cx, cy);
}

HICON GetIconFromProcessPath(const std::wstring& path, int cx, int cy)
{
    NormalizeIconSize(&cx, &cy);
    if (path.empty())
        return GetSystemIcon(IDI_APPLICATION, cx, cy);

    // 1) 直接提取可执行文件的图标
    if (HICON icon = GetIconFromFile(path, cx, cy))
        return icon;

    // 2) 文件已被移动/删除：用扩展名取通用程序图标
    SHFILEINFO info = {};
    const bool want_small = (cx <= ::GetSystemMetrics(SM_CXSMICON));
    if (::SHGetFileInfoW(path.c_str(), FILE_ATTRIBUTE_NORMAL, &info, sizeof(info),
                         SHGFI_ICON | SHGFI_USEFILEATTRIBUTES |
                             (want_small ? SHGFI_SMALLICON : SHGFI_LARGEICON)) != 0 &&
        info.hIcon) {
        return info.hIcon;
    }

    // 3) 最后的兜底
    return GetSystemIcon(IDI_APPLICATION, cx, cy);
}

HICON GetIconFromFile(const std::wstring& path, int cx, int cy)
{
    NormalizeIconSize(&cx, &cy);
    if (path.empty())
        return nullptr;

    // 1) 从 PE / ICO 文件自身的资源中按目标尺寸提取
    HICON icon = nullptr;
    if (::PrivateExtractIconsW(path.c_str(), 0, cx, cy, &icon, nullptr, 1, 0) > 0 && icon)
        return icon;

    // 2) 回退到 Shell：按大/小图标取出后再缩放到目标尺寸
    const bool want_small = (cx <= ::GetSystemMetrics(SM_CXSMICON));
    SHFILEINFO info = {};
    if (::SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info),
                         SHGFI_ICON | (want_small ? SHGFI_SMALLICON : SHGFI_LARGEICON)) != 0 &&
        info.hIcon) {
        if (HICON scaled = static_cast<HICON>(::CopyImage(info.hIcon, IMAGE_ICON, cx, cy, 0))) {
            ::DestroyIcon(info.hIcon);
            return scaled;
        }
        return info.hIcon;
    }

    // 3) 最后按文件加载（主要用于 .ico）
    return static_cast<HICON>(
        ::LoadImageW(nullptr, path.c_str(), IMAGE_ICON, cx, cy, LR_LOADFROMFILE | LR_DEFAULTCOLOR));
}

HICON GetIconFromFileType(const std::wstring& extension, bool large)
{
    if (extension.empty())
        return nullptr;

    std::wstring file_type = extension;
    if (file_type[0] != L'.')
        file_type.insert(file_type.begin(), L'.');

    SHFILEINFO info = {};
    if (::SHGetFileInfoW(file_type.c_str(), FILE_ATTRIBUTE_NORMAL, &info, sizeof(info),
                         SHGFI_ICON | SHGFI_USEFILEATTRIBUTES |
                             (large ? SHGFI_LARGEICON : SHGFI_SMALLICON)) == 0) {
        return nullptr;
    }
    return info.hIcon;
}

HICON GetIconFromWindow(HWND hwnd, bool large, bool fallback_to_process)
{
    if (!hwnd || !::IsWindow(hwnd))
        return nullptr;

    // 1) 窗口自己设置的大/小图标；这两个句柄属于窗口，必须复制后返回
    DWORD_PTR result = 0;
    if (::SendMessageTimeoutW(hwnd, WM_GETICON, large ? ICON_BIG : ICON_SMALL2, 0,
                              SMTO_ABORTIFHUNG | SMTO_BLOCK, 100, &result) &&
        result) {
        if (HICON icon = CloneIcon(reinterpret_cast<HICON>(result)))
            return icon;
    }
    if (!large) {
        result = 0;
        if (::SendMessageTimeoutW(hwnd, WM_GETICON, ICON_SMALL, 0,
                                  SMTO_ABORTIFHUNG | SMTO_BLOCK, 100, &result) &&
            result) {
            if (HICON icon = CloneIcon(reinterpret_cast<HICON>(result)))
                return icon;
        }
    }

    // 2) 窗口类图标，同样是借用的句柄
    const LONG_PTR class_icon =
        ::GetClassLongPtrW(hwnd, large ? GCLP_HICON : GCLP_HICONSM);
    if (class_icon) {
        if (HICON icon = CloneIcon(reinterpret_cast<HICON>(class_icon)))
            return icon;
    }

    // 3) 回退到进程可执行文件的图标
    if (fallback_to_process) {
        DWORD pid = 0;
        ::GetWindowThreadProcessId(hwnd, &pid);
        const int size = ::GetSystemMetrics(large ? SM_CXICON : SM_CXSMICON);
        if (pid)
            return GetIconFromProcess(pid, size, size);
    }
    return nullptr;
}

HICON GetSystemIcon(int icon_id, int cx, int cy)
{
    return LoadSystemIcon(MAKEINTRESOURCEW(icon_id), cx, cy);
}

HICON GetSystemIcon(LPCWSTR icon_name, int cx, int cy)
{
    return LoadSystemIcon(icon_name, cx, cy);
}

HICON GetIconFromModule(HMODULE module, LPCWSTR resource_name, int cx, int cy)
{
    NormalizeIconSize(&cx, &cy);
    return static_cast<HICON>(
        ::LoadImageW(module, resource_name, IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR));
}

HICON GetIconFromModule(HMODULE module, int resource_id, int cx, int cy)
{
    return GetIconFromModule(module, MAKEINTRESOURCEW(resource_id), cx, cy);
}

HICON GetStockIcon(SHSTOCKICONID stock_id, bool large)
{
    SHSTOCKICONINFO info = {};
    info.cbSize = sizeof(info);
    if (FAILED(::SHGetStockIconInfo(stock_id,
                                    SHGSI_ICON | (large ? SHGSI_LARGEICON : SHGSI_SMALLICON),
                                    &info))) {
        return nullptr;
    }
    return info.hIcon;
}

HICON CloneIcon(HICON hIcon, int cx, int cy)
{
    if (!hIcon)
        return nullptr;
    return static_cast<HICON>(::CopyImage(hIcon, IMAGE_ICON, cx, cy, 0));
}

// ============================================================================
// 二、图片句柄与像素数据的来源
// ============================================================================

HBITMAP CaptureRect(const RECT& rect, bool include_layered)
{
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0)
        return nullptr;

    ScopedDC screen(::GetDC(nullptr), nullptr);
    if (!screen)
        return nullptr;
    ScopedMemoryDC memory(screen.Get());
    if (!memory)
        return nullptr;

    HBITMAP bitmap = Create32BitDib(width, height, nullptr);
    if (!bitmap)
        return nullptr;

    HGDIOBJ old_bitmap = ::SelectObject(memory.Get(), bitmap);
    const DWORD rop = include_layered ? (SRCCOPY | CAPTUREBLT) : SRCCOPY;
    const BOOL copied = ::BitBlt(memory.Get(), 0, 0, width, height, screen.Get(),
                                 rect.left, rect.top, rop);
    if (old_bitmap)
        ::SelectObject(memory.Get(), old_bitmap);

    if (!copied) {
        ::DeleteObject(bitmap);
        return nullptr;
    }
    return bitmap;
}

HBITMAP CaptureWindow(HWND hwnd, bool client_only)
{
    if (!hwnd || !::IsWindow(hwnd))
        return nullptr;

    RECT rect = {};
    HDC source_dc = nullptr;
    if (client_only) {
        if (!::GetClientRect(hwnd, &rect))
            return nullptr;
        source_dc = ::GetDC(hwnd); // 客户区 DC，原点在客户区左上角
    }
    else {
        if (!::GetWindowRect(hwnd, &rect))
            return nullptr;
        source_dc = ::GetWindowDC(hwnd); // 窗口 DC，原点在窗口左上角
    }

    ScopedDC source(source_dc, hwnd);
    if (!source)
        return nullptr;

    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0)
        return nullptr;

    ScopedMemoryDC memory(source.Get());
    if (!memory)
        return nullptr;

    HBITMAP bitmap = Create32BitDib(width, height, nullptr);
    if (!bitmap)
        return nullptr;

    // 注意：DWM 合成/分层窗口用 BitBlt 可能截到黑色，
    // 这类窗口应改用 PrintWindow(hwnd, dc, PW_RENDERFULLCONTENT)。
    HGDIOBJ old_bitmap = ::SelectObject(memory.Get(), bitmap);
    const BOOL copied = ::BitBlt(memory.Get(), 0, 0, width, height, source.Get(), 0, 0, SRCCOPY);
    if (old_bitmap)
        ::SelectObject(memory.Get(), old_bitmap);

    if (!copied) {
        ::DeleteObject(bitmap);
        return nullptr;
    }
    return bitmap;
}

HBITMAP GetClipboardBitmap()
{
    if (!::OpenClipboard(nullptr))
        return nullptr;

    HBITMAP bitmap = nullptr;

    // 优先 CF_DIB：格式信息完整、能保留 32bpp 的 alpha；
    // 而系统合成的 CF_BITMAP 对自上而下的 DIB 可能已经损坏（CopyImage 会失败）。
    if (::IsClipboardFormatAvailable(CF_DIB))
        bitmap = CreateBitmapFromDib(::GetClipboardData(CF_DIB));

    // 回退到 CF_BITMAP：句柄归系统所有，复制一份独立位图
    if (!bitmap && ::IsClipboardFormatAvailable(CF_BITMAP)) {
        if (HBITMAP source = static_cast<HBITMAP>(::GetClipboardData(CF_BITMAP))) {
            bitmap = static_cast<HBITMAP>(
                ::CopyImage(source, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
        }
    }

    ::CloseClipboard();
    return bitmap;
}

PixelData GetBitmapPixels(HBITMAP hBitmap, UINT usage)
{
    PixelData pixels;
    if (!hBitmap)
        return pixels;

    BITMAP bitmap_info = {};
    if (::GetObjectW(hBitmap, (int)sizeof(bitmap_info), &bitmap_info) != (int)sizeof(bitmap_info))
        return pixels;
    if (bitmap_info.bmWidth <= 0 || bitmap_info.bmHeight <= 0)
        return pixels;
    if (!pixels.Create(bitmap_info.bmWidth, bitmap_info.bmHeight))
        return PixelData();

    // 统一用 GetDIBits 转换：DIB（含自上而下）与 DDB 都能得到正确方向，
    // 且 32bpp 位图的 alpha 通道会被保留。注意 DIBSECTION.dsBmih 的
    // biHeight 会被系统归一化为正值，不能用来判断原始方向。
    BITMAPINFO bmi = MakeTopDownBitmapInfo(bitmap_info.bmWidth, bitmap_info.bmHeight);
    ScopedDC screen(::GetDC(nullptr), nullptr);
    if (!screen)
        return PixelData();

    const int lines = ::GetDIBits(screen.Get(), hBitmap, 0, (UINT)bitmap_info.bmHeight,
                                  pixels.Data(), &bmi, usage);
    if (lines != bitmap_info.bmHeight)
        return PixelData();
    return pixels;
}

bool SetBitmapPixels(HBITMAP hBitmap, const PixelData& pixels)
{
    if (!hBitmap || pixels.Empty())
        return false;

    BITMAP bitmap_info = {};
    if (::GetObjectW(hBitmap, (int)sizeof(bitmap_info), &bitmap_info) != (int)sizeof(bitmap_info))
        return false;
    if (bitmap_info.bmWidth != pixels.Width() || bitmap_info.bmHeight != pixels.Height())
        return false;

    BITMAPINFO bmi = MakeTopDownBitmapInfo(pixels.Width(), pixels.Height());
    ScopedDC screen(::GetDC(nullptr), nullptr);
    if (!screen)
        return false;

    // cLines 必须为正数，行方向由 BITMAPINFOHEADER.biHeight 的符号决定
    const int lines = ::SetDIBits(screen.Get(), hBitmap, 0, (UINT)pixels.Height(),
                                  pixels.Data(), &bmi, DIB_RGB_COLORS);
    return lines == pixels.Height();
}

PixelData GetIconPixels(HICON hIcon)
{
    PixelData pixels;
    if (!hIcon)
        return pixels;

    ICONINFO icon_info = {};
    if (!::GetIconInfo(hIcon, &icon_info))
        return pixels;

    PixelData color = GetBitmapPixels(icon_info.hbmColor);
    PixelData mask = GetBitmapPixels(icon_info.hbmMask);
    if (icon_info.hbmColor)
        ::DeleteObject(icon_info.hbmColor);
    if (icon_info.hbmMask)
        ::DeleteObject(icon_info.hbmMask);

    // 1) 颜色位图自带 alpha：现代 32bpp 图标，直接使用
    if (!color.Empty() && color.HasAlpha())
        return color;

    // 2) 颜色位图 + AND 掩码：用掩码补出 0/255 的 alpha（旧式图标）
    if (!color.Empty()) {
        if (!mask.Empty() && mask.Width() == color.Width() && mask.Height() >= color.Height())
            ApplyMaskAlphaToColor(color.Data(), mask.Data(), color.Width(), color.Height());
        else
            color.FillAlpha(0xFF);
        return color;
    }

    // 3) 只有掩码：单色图标，上半为 AND、下半为 XOR
    if (!mask.Empty()) {
        const int width = mask.Width();
        const int height = mask.Height() / 2;
        if (width <= 0 || height <= 0)
            return PixelData();
        ConvertMonoMaskToBGRA(mask.Data(), width, height);
        PixelData mono;
        mono.CopyFrom(mask.Data(), width, height, mask.Stride());
        return mono;
    }

    return PixelData();
}

// ============================================================================
// 三、三种表示之间的互转
// ============================================================================

HBITMAP CreateHBitmap(const PixelData& pixels, bool premultiply)
{
    if (pixels.Empty())
        return nullptr;
    if (!premultiply)
        return Create32BitDib(pixels.Width(), pixels.Height(), pixels.Data());

    PixelData output(pixels);
    output.Premultiply();
    return Create32BitDib(output.Width(), output.Height(), output.Data());
}

HICON CreateHIcon(const PixelData& pixels)
{
    if (pixels.Empty())
        return nullptr;

    // 图标颜色位图使用直通 alpha；没有 alpha 通道时按不透明处理
    PixelData source(pixels);
    source.Unpremultiply();
    source.EnsureAlpha();

    HBITMAP color = Create32BitDib(source.Width(), source.Height(), source.Data());
    if (!color)
        return nullptr;

    // 32bpp 图标由 alpha 通道决定透明区域，AND 掩码全部置 0 即可
    HBITMAP mask = CreateMonoMaskBitmap(source.Width(), source.Height(), 0x00);
    if (!mask) {
        ::DeleteObject(color);
        return nullptr;
    }

    ICONINFO icon_info = {};
    icon_info.fIcon = TRUE;
    icon_info.hbmColor = color;
    icon_info.hbmMask = mask;
    HICON icon = ::CreateIconIndirect(&icon_info);

    // CreateIconIndirect 会复制位图，这里的临时位图需要释放
    ::DeleteObject(color);
    ::DeleteObject(mask);
    return icon;
}

HICON CreateHIcon(HBITMAP hBitmap)
{
    const PixelData pixels = GetBitmapPixels(hBitmap);
    if (pixels.Empty())
        return nullptr;
    return CreateHIcon(pixels);
}

HBITMAP HIconToHBitmap(HICON hIcon, int* nWidth, int* nHeight)
{
    const PixelData pixels = GetIconPixels(hIcon);
    if (pixels.Empty())
        return nullptr;

    if (nWidth)
        *nWidth = pixels.Width();
    if (nHeight)
        *nHeight = pixels.Height();

    // 与 GDI+ Bitmap::GetHBITMAP 对齐：输出预乘 alpha 的 32bpp 位图
    return CreateHBitmap(pixels, true);
}

// ============================================================================
// 四、兼容旧接口
// ============================================================================

bool GetProcessIconsFromPid(DWORD pid, HICON* pHIconLarge, HICON* pHIconSmall)
{
    if (pHIconLarge)
        *pHIconLarge = nullptr;
    if (pHIconSmall)
        *pHIconSmall = nullptr;

    const std::wstring path = win32::GetProcessPath(pid);
    if (path.empty())
        return false;

    // 两个输出参数都为 NULL 时，ExtractIconEx 返回文件中的图标数量
    return ::ExtractIconExW(path.c_str(), 0, pHIconLarge, pHIconSmall, 1) > 0;
}

FileInfoPtr GetFileInfo(LPCTSTR pszPath, UINT flags)
{
    if (!pszPath)
        return nullptr;

    auto info = std::shared_ptr<SHFILEINFO>(new SHFILEINFO{}, [](SHFILEINFO* p) {
        if (!p)
            return;
        if (p->hIcon)
            ::DestroyIcon(p->hIcon);
        delete p;
    });

    if (::SHGetFileInfoW(pszPath, 0, info.get(), sizeof(SHFILEINFO), flags) == 0)
        return nullptr; // 失败：shared_ptr 析构时 hIcon 为 NULL，无副作用
    return info;
}

HBITMAP CreateHBITMAPFromPixelData(const PBYTE data, int Width, int Height, int srcStride)
{
    if (!data || Width <= 0 || Height <= 0)
        return nullptr;
    if (srcStride <= 0)
        srcStride = Width * (int)PixelData::kBytesPerPixel;

    const PixelData pixels(Width, Height, srcStride, data);
    return CreateHBitmap(pixels, false);
}

PBYTE GetImagePixelData(HBITMAP hBitmap, UINT usage, size_t* Length, PBITMAPINFO pbmi)
{
    const PixelData pixels = GetBitmapPixels(hBitmap, usage);
    if (pixels.Empty())
        return nullptr;
    if (pbmi)
        *pbmi = MakeTopDownBitmapInfo(pixels.Width(), pixels.Height());
    return pixels.CopyToMalloc(Length);
}

PBYTE GetIconPixelData(HICON hIcon, int* pWidth, int* pHeight, LONG* pBiHeight)
{
    const PixelData pixels = GetIconPixels(hIcon);
    if (pixels.Empty())
        return nullptr;

    if (pWidth)
        *pWidth = pixels.Width();
    if (pHeight)
        *pHeight = pixels.Height();
    // 返回的像素始终自上而下，对应 DIB 头部的负高度
    if (pBiHeight)
        *pBiHeight = -(LONG)pixels.Height();
    return pixels.CopyToMalloc();
}

void ConvertToPremultipliedAlpha(HBITMAP hBitmap)
{
    const PixelData pixels = GetBitmapPixels(hBitmap);
    if (pixels.Empty())
        return;

    PixelData premultiplied(pixels);
    premultiplied.Premultiply();
    SetBitmapPixels(hBitmap, premultiplied);
}

void ConvertToPremultipliedAlpha(PBYTE pixels, size_t Length)
{
    if (!pixels)
        return;
    PremultiplyAlpha(pixels, Length / PixelData::kBytesPerPixel);
}

} // namespace win32
} // namespace nbase

#endif // OS_WIN

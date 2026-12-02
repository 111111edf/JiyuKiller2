// 图片/图标句柄与像素数据工具。
//
// 三种表示形式：
//   * 图标句柄 HICON       —— 系统图标、进程图标、窗口图标等；
//   * 图片句柄 HBITMAP     —— 32bpp DIB / DDB，作为 GDI 绘制载体；
//   * 像素数据 PixelData   —— 32bpp BGRA、自上而下，见 pixel_data.h。
//
// 内存/所有权约定：
//   * 返回 HICON 的接口：调用方负责 DestroyIcon；
//   * 返回 HBITMAP 的接口：调用方负责 DeleteObject；
//   * 返回 PixelData 的接口：数据随对象自动释放。
//
// 本文件按用途分层：
//   一、图标句柄的来源
//   二、图片句柄与像素数据的来源
//   三、三种表示之间的互转
//   四、兼容旧接口

#ifndef PICTURE_UTIL_PICTURE_UTIL_H_
#define PICTURE_UTIL_PICTURE_UTIL_H_

#include "base/base_config.h"
#include "base/base_export.h"
#include <memory>
#include <string>
#include <type_traits>

#if defined(OS_WIN)
#include <Shlwapi.h>
#include <shellapi.h>
#include "Base/win32/pixel_data.h"

namespace nbase {
namespace win32 {

// ============================================================================
// 句柄 RAII 封装
// ============================================================================

struct HBITMAPDeleter
{
    void operator()(HBITMAP handle) const
    {
        if (handle)
            ::DeleteObject(handle);
    }
};

struct HICONDeleter
{
    void operator()(HICON handle) const
    {
        if (handle)
            ::DestroyIcon(handle);
    }
};

using ScopedHBitmap = std::unique_ptr<std::remove_pointer<HBITMAP>::type, HBITMAPDeleter>;
using ScopedHIcon = std::unique_ptr<std::remove_pointer<HICON>::type, HICONDeleter>;

using FileInfoPtr = std::shared_ptr<SHFILEINFO>;

// 系统默认的大图标边长（SM_CXICON）
BASE_EXPORT int DefaultIconSize();

// ============================================================================
// 一、图标句柄的来源
// ============================================================================

// 以下 cx / cy 为期望的图标边长，传 0 表示使用系统大图标尺寸。
// 返回的图标由调用方负责 DestroyIcon。

// 进程图标：取进程可执行文件的图标，失败时回退到通用程序图标
BASE_EXPORT HICON GetIconFromProcess(DWORD pid, int cx = 0, int cy = 0);
BASE_EXPORT HICON GetIconFromProcessPath(const std::wstring& path, int cx = 0, int cy = 0);

// 文件 / 文件夹图标：先按尺寸从文件自身资源提取，再回退到 Shell，最后回退到 LoadImage
BASE_EXPORT HICON GetIconFromFile(const std::wstring& path, int cx = 0, int cy = 0);

// 文件类型图标（如 L".txt" 或 L"txt"），不要求文件存在
BASE_EXPORT HICON GetIconFromFileType(const std::wstring& extension, bool large = true);

// 窗口图标：WM_GETICON -> 窗口类图标 ->（可选）进程图标。
// 窗口图标属于窗口/类，这里返回的是副本，因此可以安全地自行释放。
BASE_EXPORT HICON GetIconFromWindow(HWND hwnd, bool large = true, bool fallback_to_process = true);

// 系统预定义图标，icon_id 可用 IDI_APPLICATION 等；也支持字符串形式的资源名
BASE_EXPORT HICON GetSystemIcon(int icon_id, int cx = 0, int cy = 0);
BASE_EXPORT HICON GetSystemIcon(LPCWSTR icon_name, int cx = 0, int cy = 0);

// 模块内的 ICON 资源（exe / dll）
BASE_EXPORT HICON GetIconFromModule(HMODULE module, LPCWSTR resource_name, int cx = 0, int cy = 0);
BASE_EXPORT HICON GetIconFromModule(HMODULE module, int resource_id, int cx = 0, int cy = 0);

// Shell 内置图标（文件夹、驱动器、回收站等）
BASE_EXPORT HICON GetStockIcon(SHSTOCKICONID stock_id, bool large = true);

// 复制一个图标句柄；cx / cy 为 0 时保持原尺寸。用于处理"借用"的图标句柄。
BASE_EXPORT HICON CloneIcon(HICON hIcon, int cx = 0, int cy = 0);

// ============================================================================
// 二、图片句柄与像素数据的来源
// ============================================================================

// 截取屏幕上的一块矩形区域（屏幕坐标）
BASE_EXPORT HBITMAP CaptureRect(const RECT& rect, bool include_layered = false);
// 截取窗口；client_only 为 true 时只截客户区
BASE_EXPORT HBITMAP CaptureWindow(HWND hwnd, bool client_only = false);
// 从剪贴板取位图，支持 CF_BITMAP 与 CF_DIB
BASE_EXPORT HBITMAP GetClipboardBitmap();

// 位图句柄 -> 像素数据；DIB 直接读原始位（保留 alpha），DDB 走 GetDIBits
BASE_EXPORT PixelData GetBitmapPixels(HBITMAP hBitmap, UINT usage = DIB_RGB_COLORS);
// 像素数据 -> 已有位图句柄；尺寸必须一致
BASE_EXPORT bool SetBitmapPixels(HBITMAP hBitmap, const PixelData& pixels);
// 图标句柄 -> 像素数据；自动处理 AND/XOR 掩码与单色图标
BASE_EXPORT PixelData GetIconPixels(HICON hIcon);

// ============================================================================
// 三、三种表示之间的互转
// ============================================================================

// 像素数据 -> 图片句柄（32bpp DIB）
// premultiply 为 true 时输出预乘 alpha（与 GDI+ Bitmap::GetHBITMAP 一致）
BASE_EXPORT HBITMAP CreateHBitmap(const PixelData& pixels, bool premultiply = false);

// 像素数据 -> 图标句柄
BASE_EXPORT HICON CreateHIcon(const PixelData& pixels);
// 图片句柄 -> 图标句柄
BASE_EXPORT HICON CreateHIcon(HBITMAP hBitmap);
// 图标句柄 -> 图片句柄（预乘 alpha，与 GDI+ 行为一致）
BASE_EXPORT HBITMAP HIconToHBitmap(HICON hIcon, int* nWidth = nullptr, int* nHeight = nullptr);

// ============================================================================
// 四、兼容旧接口
//
// 这一组接口保留原有签名，内部已改为基于 PixelData 实现：
//   * GetImagePixelData / GetIconPixelData 返回的缓冲由 malloc 分配，调用方需 free()；
//   * ConvertToPremultipliedAlpha(PBYTE, size_t) 的 Length 为字节数（旧语义）；
//   * ConvertToPremultipliedAlpha(HBITMAP) 每次调用都会再乘一次 alpha，不要重复调用。
// ============================================================================

bool GetProcessIconsFromPid(DWORD pid, HICON* pHIconLarge = nullptr, HICON* pHIconSmall = nullptr);
// 返回的 SHFILEINFO 由 shared_ptr 管理，其中的 hIcon 会在释放时 DestroyIcon
FileInfoPtr GetFileInfo(LPCTSTR pszPath, UINT Type = SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES);
HBITMAP CreateHBITMAPFromPixelData(const PBYTE data, int Width, int Height, int srcStride);
PBYTE GetImagePixelData(HBITMAP hBitmap, UINT usage = DIB_RGB_COLORS, size_t* Length = nullptr, PBITMAPINFO pbmi = nullptr);
PBYTE GetIconPixelData(HICON hIcon, int* pWidth = nullptr, int* pHeight = nullptr, LONG* pBiHeight = nullptr);
void ConvertToPremultipliedAlpha(HBITMAP hBitmap);
void ConvertToPremultipliedAlpha(PBYTE pixels, size_t Length);

} // namespace win32
} // namespace nbase

#endif // OS_WIN
#endif // PICTURE_UTIL_PICTURE_UTIL_H_

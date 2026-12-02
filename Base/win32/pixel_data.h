// 32bpp BGRA 像素数据容器及像素级操作。
//
// 统一约定（句柄与像素数据的互转全部经过这里）：
//   * 像素格式为 32bpp BGRA，每个像素 4 字节，顺序为 B、G、R、A；
//   * 数据自上而下，第 0 行为图像顶部（对应 DIB 中 biHeight < 0）；
//   * 行间距恒等于 Width() * 4，不包含 Windows DIB 的 4 字节对齐填充；
//   * 新建的缓冲一律清零。
//
// 这样各处拿到的像素布局完全一致，避免重复处理 stride、上下翻转、
// alpha 预乘等问题。

#ifndef BASE_WIN32_PIXEL_DATA_H_
#define BASE_WIN32_PIXEL_DATA_H_

#include "base/base_config.h"

#if defined(OS_WIN)

#include "base/base_export.h"
#include <cstddef>
#include <vector>

namespace nbase {
namespace win32 {

class BASE_EXPORT PixelData
{
public:
    static constexpr int kBytesPerPixel = 4;

    PixelData() = default;
    // 分配并清零；参数非法时对象为空
    PixelData(int width, int height);
    // 从外部缓冲拷贝；src_stride 为源数据每行字节数。
    // bottom_up 为 true 表示源数据第 0 行是图像底部；失败时对象为空。
    PixelData(int width, int height, int src_stride, const void* src,
              bool bottom_up = false, bool premultiplied = false);

    bool Empty() const { return data_.empty(); }
    int Width() const { return width_; }
    int Height() const { return height_; }
    int Stride() const { return width_ * kBytesPerPixel; }
    size_t Size() const { return data_.size(); }

    BYTE* Data() { return data_.empty() ? nullptr : data_.data(); }
    const BYTE* Data() const { return data_.empty() ? nullptr : data_.data(); }
    BYTE* Row(int y) { return data_.empty() ? nullptr : data_.data() + (size_t)y * Stride(); }
    const BYTE* Row(int y) const { return data_.empty() ? nullptr : data_.data() + (size_t)y * Stride(); }
    BYTE* At(int x, int y) { return Row(y) + (size_t)x * kBytesPerPixel; }
    const BYTE* At(int x, int y) const { return Row(y) + (size_t)x * kBytesPerPixel; }

    // 重新分配并清零，原先的内容会被丢弃
    bool Create(int width, int height);
    // 从外部缓冲拷贝，语义同构造函数
    bool CopyFrom(const void* src, int width, int height, int src_stride,
                  bool bottom_up = false, bool premultiplied = false);
    void Clear();
    // 拷贝到 malloc 出来的缓冲（调用方负责 free()），用于兼容旧接口
    BYTE* CopyToMalloc(size_t* length = nullptr) const;

    // 至少有一个像素的 alpha 不为 0。
    // 注意：GDI 生成的 32bpp 位图 alpha 恒为 0，可据此判断"没有 alpha 通道"。
    bool HasAlpha() const;
    // 所有像素的 alpha 都为 255
    bool IsOpaque() const;
    void FillAlpha(BYTE alpha);
    // 没有 alpha 通道（全 0）时补成不透明
    void EnsureAlpha();

    bool IsPremultiplied() const { return premultiplied_; }
    void SetPremultiplied(bool value) { premultiplied_ = value; }
    // 直通 alpha -> 预乘 alpha；已预乘则跳过（幂等）
    void Premultiply();
    // 预乘 alpha -> 直通 alpha；未预乘则跳过（幂等）
    void Unpremultiply();

    // 就地上下翻转
    void FlipVertical();

private:
    int width_ = 0;
    int height_ = 0;
    bool premultiplied_ = false;
    std::vector<BYTE> data_;
};

// 对裸 BGRA 缓冲做批量处理，pixel_count 为像素个数（不是字节数）
BASE_EXPORT void PremultiplyAlpha(BYTE* pixels, size_t pixel_count);
BASE_EXPORT void UnpremultiplyAlpha(BYTE* pixels, size_t pixel_count);

// 至少有一个像素的 alpha 不为 0
BASE_EXPORT bool HasAlphaPixels(const BYTE* pixels, size_t pixel_count);
// 兼容旧接口的写法
BASE_EXPORT bool GetImagehasAlpha(const BYTE* pixels, int width, int height);

// 用图标的 AND 掩码补出 alpha：掩码为白色（非 0）的像素视为全透明。
// pixels 与 mask 都必须是本文件约定的 32bpp BGRA 缓冲。
BASE_EXPORT void ApplyMaskAlphaToColor(BYTE* pixels, const BYTE* mask, int width, int height);
// 单色图标的掩码上下两半分别为 AND/XOR 掩码，就地转换成 BGRA 并写入上半部分
BASE_EXPORT void ConvertMonoMaskToBGRA(BYTE* mask, int width, int height);

} // namespace win32
} // namespace nbase

#endif // OS_WIN
#endif // BASE_WIN32_PIXEL_DATA_H_

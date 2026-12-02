#include "Base/win32/pixel_data.h"

#if defined(OS_WIN)

#include <cstdlib>
#include <cstring>
#include <limits>

namespace nbase {
namespace win32 {

namespace {

// 尺寸是否可安全分配：避免 width * height * 4 溢出
bool CanAllocate(int width, int height)
{
    if (width <= 0 || height <= 0)
        return false;
    const size_t max_pixels =
        ((std::numeric_limits<size_t>::max)() / PixelData::kBytesPerPixel);
    return (size_t)width <= max_pixels / (size_t)height;
}

// (value * alpha) / 255，四舍五入
inline BYTE MultiplyAlpha(BYTE value, BYTE alpha)
{
    return (BYTE)(((int)value * (int)alpha + 127) / 255);
}

} // namespace

PixelData::PixelData(int width, int height)
{
    Create(width, height);
}

PixelData::PixelData(int width, int height, int src_stride, const void* src,
                     bool bottom_up, bool premultiplied)
{
    CopyFrom(src, width, height, src_stride, bottom_up, premultiplied);
}

bool PixelData::Create(int width, int height)
{
    if (!CanAllocate(width, height)) {
        Clear();
        return false;
    }
    width_ = width;
    height_ = height;
    premultiplied_ = false;
    data_.assign((size_t)width * (size_t)height * kBytesPerPixel, 0);
    return true;
}

bool PixelData::CopyFrom(const void* src, int width, int height, int src_stride,
                         bool bottom_up, bool premultiplied)
{
    if (!src || !CanAllocate(width, height)) {
        Clear();
        return false;
    }
    const size_t row_bytes = (size_t)width * kBytesPerPixel;
    if (src_stride < 0 || (size_t)src_stride < row_bytes) {
        Clear();
        return false;
    }
    if (!Create(width, height))
        return false;

    const BYTE* source = static_cast<const BYTE*>(src);
    for (int y = 0; y < height; ++y) {
        const int src_y = bottom_up ? (height - 1 - y) : y;
        memcpy(Row(y), source + (size_t)src_y * (size_t)src_stride, row_bytes);
    }
    premultiplied_ = premultiplied;
    return true;
}

void PixelData::Clear()
{
    width_ = 0;
    height_ = 0;
    premultiplied_ = false;
    data_.clear();
}

BYTE* PixelData::CopyToMalloc(size_t* length) const
{
    if (Empty())
        return nullptr;
    BYTE* buffer = (BYTE*)malloc(data_.size());
    if (!buffer)
        return nullptr;
    memcpy(buffer, data_.data(), data_.size());
    if (length)
        *length = data_.size();
    return buffer;
}

bool PixelData::HasAlpha() const
{
    return HasAlphaPixels(Data(), (size_t)width_ * (size_t)height_);
}

bool PixelData::IsOpaque() const
{
    if (Empty())
        return false;
    const BYTE* pixel = Data();
    const size_t count = (size_t)width_ * (size_t)height_;
    for (size_t i = 0; i < count; ++i, pixel += kBytesPerPixel) {
        if (pixel[3] != 0xFF)
            return false;
    }
    return true;
}

void PixelData::FillAlpha(BYTE alpha)
{
    if (Empty())
        return;
    BYTE* pixel = Data();
    const size_t count = (size_t)width_ * (size_t)height_;
    for (size_t i = 0; i < count; ++i, pixel += kBytesPerPixel)
        pixel[3] = alpha;
}

void PixelData::EnsureAlpha()
{
    if (!Empty() && !HasAlpha())
        FillAlpha(0xFF);
}

void PixelData::Premultiply()
{
    if (Empty() || premultiplied_)
        return;
    PremultiplyAlpha(Data(), (size_t)width_ * (size_t)height_);
    premultiplied_ = true;
}

void PixelData::Unpremultiply()
{
    if (Empty() || !premultiplied_)
        return;
    UnpremultiplyAlpha(Data(), (size_t)width_ * (size_t)height_);
    premultiplied_ = false;
}

void PixelData::FlipVertical()
{
    if (Empty() || height_ < 2)
        return;
    const size_t row_bytes = (size_t)Stride();
    std::vector<BYTE> temp(row_bytes);
    for (int y = 0; y < height_ / 2; ++y) {
        BYTE* top = Row(y);
        BYTE* bottom = Row(height_ - 1 - y);
        memcpy(temp.data(), top, row_bytes);
        memcpy(top, bottom, row_bytes);
        memcpy(bottom, temp.data(), row_bytes);
    }
}

void PremultiplyAlpha(BYTE* pixels, size_t pixel_count)
{
    if (!pixels)
        return;
    for (size_t i = 0; i < pixel_count; ++i, pixels += PixelData::kBytesPerPixel) {
        const BYTE alpha = pixels[3];
        if (alpha == 0xFF)
            continue;
        if (alpha == 0) {
            pixels[0] = 0;
            pixels[1] = 0;
            pixels[2] = 0;
            continue;
        }
        pixels[0] = MultiplyAlpha(pixels[0], alpha);
        pixels[1] = MultiplyAlpha(pixels[1], alpha);
        pixels[2] = MultiplyAlpha(pixels[2], alpha);
    }
}

void UnpremultiplyAlpha(BYTE* pixels, size_t pixel_count)
{
    if (!pixels)
        return;
    for (size_t i = 0; i < pixel_count; ++i, pixels += PixelData::kBytesPerPixel) {
        const BYTE alpha = pixels[3];
        if (alpha == 0xFF)
            continue;
        if (alpha == 0) {
            pixels[0] = 0;
            pixels[1] = 0;
            pixels[2] = 0;
            continue;
        }
        for (int channel = 0; channel < 3; ++channel) {
            const unsigned value = ((unsigned)pixels[channel] * 255u + alpha / 2) / alpha;
            pixels[channel] = (BYTE)(value > 255u ? 255u : value);
        }
    }
}

bool HasAlphaPixels(const BYTE* pixels, size_t pixel_count)
{
    if (!pixels)
        return false;
    for (size_t i = 0; i < pixel_count; ++i) {
        if (pixels[i * PixelData::kBytesPerPixel + 3] != 0)
            return true;
    }
    return false;
}

bool GetImagehasAlpha(const BYTE* pixels, int width, int height)
{
    if (width <= 0 || height <= 0)
        return false;
    return HasAlphaPixels(pixels, (size_t)width * (size_t)height);
}

void ApplyMaskAlphaToColor(BYTE* pixels, const BYTE* mask, int width, int height)
{
    if (!pixels || !mask || width <= 0 || height <= 0)
        return;
    const size_t count = (size_t)width * (size_t)height;
    for (size_t i = 0; i < count; ++i) {
        // 单色掩码转成 32bpp 后只有黑白两种值：白色(非 0)表示透明
        pixels[i * PixelData::kBytesPerPixel + 3] =
            (mask[i * PixelData::kBytesPerPixel] != 0) ? 0 : 0xFF;
    }
}

void ConvertMonoMaskToBGRA(BYTE* mask, int width, int height)
{
    if (!mask || width <= 0 || height <= 0)
        return;
    // 单色图标的掩码位图高度是图标高度的两倍：
    // 上半部分是 AND 掩码（透明度），下半部分是 XOR 掩码（颜色）
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t dst = (size_t)y * (size_t)width + (size_t)x;
            const size_t xor_index = (size_t)(height + y) * (size_t)width + (size_t)x;

            const BYTE and_byte = mask[dst * PixelData::kBytesPerPixel];

            mask[dst * PixelData::kBytesPerPixel + 0] = mask[xor_index * PixelData::kBytesPerPixel + 0];
            mask[dst * PixelData::kBytesPerPixel + 1] = mask[xor_index * PixelData::kBytesPerPixel + 1];
            mask[dst * PixelData::kBytesPerPixel + 2] = mask[xor_index * PixelData::kBytesPerPixel + 2];
            mask[dst * PixelData::kBytesPerPixel + 3] = (and_byte != 0) ? 0 : 0xFF;
        }
    }
}

} // namespace win32
} // namespace nbase

#endif // OS_WIN

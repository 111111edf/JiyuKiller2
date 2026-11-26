#include "Core/image/picture_util.h"
#include "Core/utils/Tool.h"
bool ScaleImage(const void* pSrcData, const RECT& srcRect, void* pDstData, const RECT& dstRect, int mode) {
    if (!pSrcData || !pDstData) return false;
    if (srcRect.right <= 0 || srcRect.bottom <= 0 || dstRect.right <= 0 || dstRect.bottom <= 0) return false;

    RECT actualDst;
    CalcRect(srcRect, dstRect, mode, actualDst);
    int actW = actualDst.right - actualDst.left;  // 实际绘制宽度
    int actH = actualDst.bottom - actualDst.top; // 实际绘制高度
    if (actualDst.right <= actualDst.left || actH <= 0) return true; // 无绘制内容，视为成功

    const size_t SCALE_FACTOR = 1u << 16;

    size_t scaleX = ((size_t)srcRect.right << 16) / actW;
    size_t scaleY = ((size_t)srcRect.bottom << 16) / actH;

    for (int dy = 0; dy < actH; ++dy) {
        int dstY = actualDst.top + dy;

        size_t syFixed = dy * scaleY;
        size_t syFrac = syFixed & (SCALE_FACTOR - 1); // 小数部分

        int sy1 = ((syFixed >> 16) + 1);
        if (sy1 >= srcRect.bottom) sy1 = srcRect.bottom - 1;

        const PBYTE srcRow0 = (PBYTE)pSrcData + (syFixed >> 16) * srcRect.right * 3;
        const PBYTE srcRow1 = (PBYTE)pSrcData + sy1 * srcRect.right * 3;

        PBYTE dstRow = (PBYTE)pDstData + dstY * dstRect.right * 3 + actualDst.left * 3;

        for (int dx = 0; dx < actW; ++dx) {
            size_t sxFixed = dx * scaleX;
            int sxInt = sxFixed >> 16;
            size_t sxFrac = sxFixed & (SCALE_FACTOR - 1);

            int sx0 = sxInt;
            int sx1 = sx0 + 1;
            if (sx1 >= srcRect.right) sx1 = srcRect.right - 1;

            const PBYTE p00 = srcRow0 + sx0 * 3;
            const PBYTE p10 = srcRow0 + sx1 * 3;
            const PBYTE p01 = srcRow1 + sx0 * 3;
            const PBYTE p11 = srcRow1 + sx1 * 3;

            PBYTE out = dstRow + dx * 3;
            for (int ch = 0; ch < 3; ++ch) {
                int v00 = p00[ch];
                int v10 = p10[ch];
                int v01 = p01[ch];
                int v11 = p11[ch];

                int v0 = v00 + ((v10 - v00) * (int)sxFrac >> 16);
                int v1 = v01 + ((v11 - v01) * (int)sxFrac >> 16);

                int val = v0 + ((v1 - v0) * (int)syFrac >> 16);

                out[ch] = (BYTE)val;
            }
        }
    }

    return true;
}
bool CropImage(void*& pData, POINT& imgSize, const RECT& cropRect) {
    if (!pData) return false;
    if (imgSize.x <= 0 || imgSize.y <= 0) return false;
    if (cropRect.left < 0 || cropRect.top < 0 ||
        cropRect.right > imgSize.x || cropRect.bottom > imgSize.y ||
        cropRect.left >= cropRect.right || cropRect.top >= cropRect.bottom)
        return false;

    int stride = imgSize.x * 3;                     // 每行字节数（32位RGBA）
    size_t offset = (size_t)cropRect.top * stride + (size_t)cropRect.left * 3;

    pData = (PBYTE)pData + offset;                      // 修改外部指针指向裁剪区域
    imgSize.x = cropRect.right - cropRect.left;
    imgSize.y = cropRect.bottom - cropRect.top;
    return true;
}

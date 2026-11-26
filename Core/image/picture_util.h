#pragma once
#include <windows.h>
bool ScaleImage(const void* pSrcData, const RECT& srcRect, void* pDstData, const RECT& dstRect, int mode);
// 成功时 pData 指向裁剪区域左上角，imgSize 更新为裁剪后的宽高；
// 失败时 pData / imgSize 保持不变。
bool CropImage(void*& pData, POINT& imgSize, const RECT& cropRect);

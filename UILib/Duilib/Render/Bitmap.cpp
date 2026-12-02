 #include "stdafx.h"

namespace ui
{

HBITMAP GdiBitmap::CreateDIBBitmap(HDC hdc, int width, int height, bool flipBItmap, LPVOID* pBits)
{
	if (hdc == NULL || width <= 0 || height <= 0)
		return NULL;

	BITMAPINFO bmi = { 0 };
	::ZeroMemory(&bmi, sizeof(BITMAPINFO));
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = width;
	bmi.bmiHeader.biHeight = flipBItmap ? -height : height;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;
	bmi.bmiHeader.biSizeImage = width * height * sizeof(DWORD);

	return ::CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, pBits, NULL, 0);
}

GdiBitmap::GdiBitmap() 
{
	m_hBitmap = NULL;
	m_nWidth = 0;
	m_nHeight = 0;
	m_nStride = 0;
	m_nCapacityHeight = 0;
	m_bFlip = true;
	CleanUp();
}

GdiBitmap::~GdiBitmap()
{
	CleanUp();
}

void GdiBitmap::CleanUp()
{
	if (m_hBitmap != NULL)
	{
		::DeleteObject(m_hBitmap);
		m_hBitmap = NULL;
	}

	m_pPiexl = NULL;
	m_nWidth = m_nHeight = 0;
	m_nStride = 0;
	m_nCapacityHeight = 0;
	m_bFlip = true;
}

bool GdiBitmap::Init(HDC hSrcDC, int width, int height, bool flipBItmap)
{
	return Init(hSrcDC, width, height, flipBItmap, width, height);
}

bool GdiBitmap::Init(HDC hSrcDC, int width, int height, bool flipBItmap,
	int capacityWidth, int capacityHeight)
{
	CleanUp();

	if (width <= 0 || height <= 0)
		return false;
	if (capacityWidth < width)
		capacityWidth = width;
	if (capacityHeight < height)
		capacityHeight = height;

	LPVOID pBmpBits = NULL;
	m_hBitmap = CreateDIBBitmap(hSrcDC, capacityWidth, capacityHeight, flipBItmap, &pBmpBits);
	if (m_hBitmap != NULL)
	{
		m_nWidth = width;
		m_nHeight = height;
		m_nStride = capacityWidth;
		m_nCapacityHeight = capacityHeight;
		m_bFlip = flipBItmap;

		BITMAP info;
		::GetObject(m_hBitmap, sizeof(info), &info);
		m_pPiexl = LPBYTE(info.bmBits);
		if (m_pPiexl == NULL)
		{
			// The section exists but exposes no bits: unusable as a mirror.
			CleanUp();
			return false;
		}
		return true;
	}

	// A DIB allocation can legitimately fail (out of memory, an absurd size);
	// the caller reports the failure and the render context stays without a
	// surface instead of asserting.
	return false;
}

void GdiBitmap::Clear(const UiRect& rcDirty)
{
	if (m_hBitmap == NULL || m_pPiexl == NULL)
		return;

	UiRect rc = rcDirty;
	if (rc.IsRectEmpty())
		rc = UiRect(0, 0, m_nWidth, m_nHeight);

	int nLeft = MAX(rc.left, 0);
	int nTop = MAX(rc.top, 0);
	int nRight = MIN(rc.right, m_nWidth);
	int nBottom = MIN(rc.bottom, m_nHeight);
	if (nRight <= nLeft || nBottom <= nTop)
		return;

	// Only the logical rect is ever presented; the capacity area is left alone.
	const size_t rowBytes = static_cast<size_t>(nRight - nLeft) * 4;
	for (int y = nTop; y < nBottom; ++y)
	{
		::memset(m_pPiexl + (static_cast<size_t>(y) * m_nStride + nLeft) * 4, 0, rowBytes);
	}
}

bool GdiBitmap::SetLogicalSize(int width, int height)
{
	if (m_hBitmap == NULL || width <= 0 || height <= 0)
		return false;
	if (width > m_nStride || height > m_nCapacityHeight)
		return false;

	m_nWidth = width;
	m_nHeight = height;
	return true;
}

HBITMAP GdiBitmap::DetachBitmap()
{
	// The caller expects a bitmap that matches GetWidth()/GetHeight(). When the
	// allocation is larger than the logical rect, copy that rect into an exact
	// size DIB so the detached handle keeps the documented size.
	if (m_hBitmap != NULL && m_pPiexl != NULL &&
		(m_nStride != m_nWidth || m_nCapacityHeight != m_nHeight))
	{
		HDC dc = ::CreateCompatibleDC(NULL);
		if (dc != NULL)
		{
			LPVOID pBmpBits = NULL;
			HBITMAP exact = CreateDIBBitmap(dc, m_nWidth, m_nHeight, m_bFlip, &pBmpBits);
			if (exact != NULL && pBmpBits != NULL)
			{
				const size_t rowBytes = static_cast<size_t>(m_nWidth) * 4;
				for (int y = 0; y < m_nHeight; ++y)
				{
					::memcpy(static_cast<BYTE*>(pBmpBits) + static_cast<size_t>(y) * rowBytes,
						m_pPiexl + static_cast<size_t>(y) * m_nStride * 4, rowBytes);
				}
				::DeleteObject(m_hBitmap);
				m_hBitmap = exact;
				m_nStride = m_nWidth;
				m_nCapacityHeight = m_nHeight;
			}
			else if (exact != NULL)
			{
				::DeleteObject(exact);
			}
			::DeleteDC(dc);
		}
	}

	HBITMAP hBitmap = m_hBitmap;
	m_hBitmap = NULL;
	CleanUp();

	return hBitmap;
}

BYTE* GdiBitmap::GetBits()
{
	// NULL when there is no surface: the bitmap may not be initialized yet, the
	// allocation may have failed, or the handle was detached. Callers check it.
	return m_pPiexl;
}

int GdiBitmap::GetWidth()
{
	return m_nWidth;
}

int GdiBitmap::GetHeight()
{
	return m_nHeight;
}

void GdiBitmap::ClearAlpha(const UiRect& rcDirty, int alpha)
{
	if (m_pPiexl == NULL)
		return;

	unsigned int * pBmpBits = (unsigned int *)m_pPiexl;
	int nTop = MAX(rcDirty.top, 0);
	int nBottom = MIN(rcDirty.bottom, m_nHeight);
	int nLeft = MAX(rcDirty.left, 0);
	int nRight = MIN(rcDirty.right, m_nWidth);
	if (nRight > nLeft)	{
		if (alpha == 0) {
			// Fast path used at the start of every layered paint: clear the whole
			// pixel (the DIB is subsequently fully repainted).
			for (int i = nTop; i < nBottom; ++i) {
				::memset(pBmpBits + static_cast<size_t>(i) * m_nStride + nLeft, 0, (nRight - nLeft) * 4);
			}
		}
		else {
			// Only touch the alpha channel; RGB must stay premultiplied as-is.
			for (int i = nTop; i < nBottom; ++i) {
				BYTE* row = reinterpret_cast<BYTE*>(pBmpBits + static_cast<size_t>(i) * m_nStride);
				for (int j = nLeft; j < nRight; ++j) {
					row[j * 4 + 3] = (BYTE)alpha;
				}
			}
		}
	}
}

void GdiBitmap::RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding, int alpha)
{
	// 此函数适用于GDI等API渲染位图，导致丢失alpha通道的情况，可以把alpha通道补回来
	// 但是渲染位图时，还有GDI+、AlphaBlend等API给位图设置了半透明的alpha通道时，可能导致没法正确的修正alpha通道
	if (m_pPiexl == NULL)
		return;

	unsigned int * pBmpBits = (unsigned int *)m_pPiexl;
	int nTop = MAX(rcDirty.top, 0);
	int nBottom = MIN(rcDirty.bottom, m_nHeight);
	int nLeft = MAX(rcDirty.left, 0);
	int nRight = MIN(rcDirty.right, m_nWidth);

	for (int i = nTop; i < nBottom; i++) {
		for (int j = nLeft; j < nRight; j++) {
			BYTE* a = (BYTE*)(pBmpBits + static_cast<size_t>(i) * m_nStride + j) + 3;

			if (((j >= rcShadowPadding.left && j < m_nWidth - rcShadowPadding.right)
				|| (i >= rcShadowPadding.top && i < m_nHeight - rcShadowPadding.bottom))) {

				// ClearAlpha时，把alpha通道设置为某个值
				// 如果此值没有变化，则证明上面没有绘制任何内容，把alpha设为0
				if (alpha != 0 && *a == alpha)
					*a = 0;
				// 如果此值变为0，则证明上面被类似DrawText等GDI函数绘制过导致alpha被设为0，此时alpha设为255
				else if (*a == 0)
					*a = 255;
			}
		}
	}
}

void GdiBitmap::RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding)
{
	// 无论什么情况，都把此区域的alphaa通道设置为255
	if (m_pPiexl == NULL)
		return;

	unsigned int * pBmpBits = (unsigned int *)m_pPiexl;
	int nTop = MAX(rcDirty.top, 0);
	int nBottom = MIN(rcDirty.bottom, m_nHeight);
	int nLeft = MAX(rcDirty.left, 0);
	int nRight = MIN(rcDirty.right, m_nWidth);

	for (int i = nTop; i < nBottom; i++) {
		for (int j = nLeft; j < nRight; j++) {
			BYTE* a = (BYTE*)(pBmpBits + static_cast<size_t>(i) * m_nStride + j) + 3;

			if (((j >= rcShadowPadding.left && j < m_nWidth - rcShadowPadding.right)
				|| (i >= rcShadowPadding.top && i < m_nHeight - rcShadowPadding.bottom))) {
					*a = 255;
			}
		}
	}
}

HBITMAP GdiBitmap::GetBitmap()
{
	// NULL when there is no surface (not initialized, allocation failed or the
	// handle was detached). The render contexts expose this as-is.
	return m_hBitmap;
}

}

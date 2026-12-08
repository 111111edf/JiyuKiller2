#ifndef UI_RENDER_GDIPLUS_BITMAP_H_
#define UI_RENDER_GDIPLUS_BITMAP_H_

#pragma once

namespace ui
{

/**
 * 32bpp top-down DIB used by the GDI+ backend as its render target.
 *
 * This type is backend private: the rest of the UI layer only sees
 * IRenderContext and IImageSource.
 */
class GdiBitmap
{
public:
	GdiBitmap();
	~GdiBitmap();

	static HBITMAP CreateDIBBitmap(HDC hdc, int width, int height, bool flipBItmap, LPVOID* pBits);

	/** Allocates a DIB exactly as large as the logical size. */
	bool Init(HDC hSrcDC, int width, int height, bool flipBItmap);

	/**
	 * Allocates the DIB at capacityWidth x capacityHeight while GetWidth()/
	 * GetHeight() keep reporting the logical size and GetStride() reports the
	 * physical row width.
	 */
	bool Init(HDC hSrcDC, int width, int height, bool flipBItmap, int capacityWidth, int capacityHeight);

	void Clear(const UiRect& rcDirty = UiRect());

	HBITMAP GetBitmap() const;
	BYTE* GetBits() const;
	int	GetWidth() const;
	int GetHeight() const;

	void ClearAlpha(const UiRect& rcDirty, int alpha);
	void RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding, int alpha);
	void RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding);

	/** Physical row width in pixels, always >= GetWidth(). */
	int GetStride() const { return m_nStride; }
	/** Physical height in pixels, always >= GetHeight(). */
	int GetCapacityHeight() const { return m_nCapacityHeight; }
	/** Orientation the DIB was created with (true = top-down). */
	bool GetFlip() const { return m_bFlip; }

	bool SetLogicalSize(int width, int height);

private:
	void CleanUp();

private:
	HBITMAP	m_hBitmap;
	BYTE	*m_pPiexl;

	int		m_nWidth;          // logical width
	int		m_nHeight;         // logical height
	int		m_nStride;         // physical row width (pixels)
	int		m_nCapacityHeight; // physical height (pixels)
	bool	m_bFlip;           // DIB row order: true = top-down
};

} // namespace ui

#endif // UI_RENDER_GDIPLUS_BITMAP_H_


#ifndef UI_CORE_RENDER_H_
#define UI_CORE_RENDER_H_

#pragma once

#include <map>
#include <tuple>
#include <unordered_map>

#include "Render/GDI+/Bitmap.h"
#include "Render/GDI+/Clip.h"

namespace ui
{

/**
 * GDI+ render context.
 *
 * This is the only backend that keeps a device context: the UI layer presents
 * through PresentToWindow(), which uses UpdateLayeredWindow for layered windows
 * and BitBlt for ordinary ones.
 */
class UILIB_API RenderContext_GdiPlus : public IRenderContext
{
public:
	RenderContext_GdiPlus();
	virtual ~RenderContext_GdiPlus();

	virtual void SetHostWindow(HWND hWnd) override;
	virtual bool PresentToWindow(const UiRect& dirtyRect, BYTE windowAlpha) override;
	virtual bool DrawCachedContent(const UiRect& dst, IRenderContext* source,
		const UiRect& src, BYTE alpha) override;

	virtual bool Resize(int width, int height) override;
	virtual void Clear(const UiRect& rcDirty = UiRect()) override;
	virtual bool SupportsPartialClear() const override { return true; }
	virtual std::unique_ptr<IRenderContext> Clone() override;

	virtual bool ReadPixels(const UiRect& rc, BYTE* destination, int destinationStride) const override;
	virtual bool DrawPixels(const UiRect& rcDest, const UiRect& rcSource,
		const BYTE* pixels, int width, int height, int stride,
		bool alphaChannel, BYTE uFade = 255) override;

	virtual int	GetWidth() override;
	virtual int GetHeight() override;
	virtual void ClearAlpha(const UiRect& rcDirty, int alpha = 0) override;
	virtual void RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding, int alpha) override;
	virtual void RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding = UiRect()) override;

	virtual bool IsRenderTransparent() const override;
	virtual bool SetRenderTransparent(bool bTransparent) override;

	virtual void Save() override;
	virtual void Restore() override;

	virtual CPoint OffsetWindowOrg(CPoint ptOffset) override;
	virtual CPoint SetWindowOrg(CPoint ptOffset) override;
	virtual CPoint GetWindowOrg() const override;

	virtual void SetClip(const UiRect& rc) override;
	virtual void SetRoundClip(const UiRect& rc, int width, int height) override;
	virtual void ClearClip() override;

	virtual void DrawImage(const UiRect& rcPaint, const IImageSource* image, int frame,
		bool bAlphaChannel,
		const UiRect& rcImageDest, const UiRect& rcImageSource, UiRect rcCorners,
		bool bBitmapDpiScale = false, BYTE uFade = 255,
		bool xtiled = false, bool ytiled = false, bool fullxtiled = true, bool fullytiled = true, int nTiledMargin = 0) override;
	virtual void DrawImageRotated(const UiRect& rcPaint, const IImageSource* image, int frame,
		const UiRect& rcDest, float angleDegrees, bool bAlphaChannel, BYTE uFade = 255) override;

	virtual void DrawColor(const UiRect& rc, DWORD dwColor, BYTE uFade = 255) override;
	virtual void DrawColor(const UiRect& rc, const std::wstring& colorStr, BYTE uFade = 255) override;

	virtual void DrawLine(const UiRect& rc, int nSize, DWORD dwPenColor) override;
	virtual void DrawLine(const IPen* pen, int x1, int y1, int x2, int y2) override;
	virtual void DrawBezier(const IPen* pen, int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4) override;
	virtual void DrawRect(const UiRect& rc, int nSize, DWORD dwPenColor) override;
	virtual void DrawRoundRect(const UiRect& rc, const CSize& roundSize, int nSize, DWORD dwPenColor) override;

	virtual void DrawText(const UiRect& rc, const std::wstring& strText, DWORD dwTextColor, const std::wstring& strFontId, UINT uStyle, BYTE uFade = 255, bool bLineLimit = false, bool bFillPath = false) override;

	virtual void DrawEllipse(const UiRect& rc, int nSize, DWORD dwColor) override;
	virtual void FillEllipse(const UiRect& rc, DWORD dwColor) override;

	virtual UiRect MeasureText(const std::wstring& strText, const std::wstring& strFontId, UINT uStyle, int width = DUI_NOSET_VALUE) override;

	virtual void DrawPath(const IPath* path, const IPen* pen) override;
	virtual void FillPath(const IPath* path, const IBrush* brush) override;

	virtual void DrawBoxShadow(const UiRect& rc, const CSize& roundSize, const CPoint& cpOffset, int nBlurRadius, int nBlurSize, int nSpreadSize, DWORD dwColor, bool bExclude) override;

private:
	struct ImageCacheEntry
	{
		HBITMAP bitmap = NULL;
		int width = 0;
		int height = 0;
	};

	struct PixelSurface
	{
		HBITMAP bitmap = NULL;
		HDC dc = NULL;
		BYTE* bits = nullptr;
		void* oldBitmap = nullptr;
		int width = 0;
		int height = 0;
	};

	HBITMAP GetImageBitmap(const IImageSource* image, int frame, bool alphaChannel);
	PixelSurface* GetPixelSurface(int width, int height);
	void ReleaseImageCache();
	void ReleasePixelSurfaces();
	void DrawBitmap(const UiRect& rcPaint, HBITMAP bitmap, bool bAlphaChannel,
		const UiRect& rcImageDest, const UiRect& rcImageSource, UiRect rcCorners,
		bool bBitmapDpiScale, BYTE uFade, bool xtiled, bool ytiled,
		bool fullxtiled, bool fullytiled, int nTiledMargin);
	void UpdateImageGeneration();

private:
	HDC			m_hDC;
	int			m_saveDC;
	HBITMAP		m_hOldBitmap;
	HWND		m_hostWindow = NULL;

	bool		m_bTransparent;
	GdiClip		m_clip;
	GdiBitmap	m_bitmap;

	unsigned int m_imageGeneration = 0;
	std::map<std::tuple<const IImageSource*, int, bool>, ImageCacheEntry> m_imageCache;
	std::map<uint64_t, PixelSurface> m_pixelSurfaces;
};

} // namespace ui

#endif // UI_CORE_RENDER_H_

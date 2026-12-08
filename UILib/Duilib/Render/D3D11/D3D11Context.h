#ifndef UI_RENDER_D3D11_CONTEXT_H_
#define UI_RENDER_D3D11_CONTEXT_H_

#pragma once

#include <memory>

namespace ui
{

/**
 * D3D11 render context.
 *
 * All drawing, text and image composition happens on the GPU; the context
 * presents an ordinary window through its own DXGI swap chain. Layered
 * (per-pixel alpha) windows are not presented here: the backend reports
 * LayeredWindowMode::None and the window layer picks a backend that can.
 */
class UILIB_API RenderContext_D3D11 : public IRenderContext
{
public:
	RenderContext_D3D11();
	virtual ~RenderContext_D3D11();

	virtual void SetHostWindow(HWND hWnd) override;
	virtual bool PresentToWindow(const UiRect& dirtyRect, BYTE windowAlpha) override;
	virtual bool DrawCachedContent(const UiRect& dst, IRenderContext* source,
		const UiRect& src, BYTE alpha) override;

	virtual bool Resize(int width, int height) override;
	virtual void SetInteractiveResize(bool bInteractive) override;

	/** MSAA sample count of the current targets (1 when MSAA is disabled). */
	UINT TargetSampleCount() const;

	virtual void Clear(const UiRect& rcDirty = UiRect()) override;
	virtual bool SupportsPartialClear() const override;
	virtual bool RequiresFullRepaint() const override;
	virtual int GetBackBufferAge() const override;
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
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

} // namespace ui

#endif // UI_RENDER_D3D11_CONTEXT_H_

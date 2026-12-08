#ifndef UI_RENDER_IRENDER_H_
#define UI_RENDER_IRENDER_H_

#pragma once

namespace ui
{

/**
 * Backend independent font description.
 *
 * The UI layer stores one of these per font id; a render backend turns it into
 * whatever native font object it needs. Sizes are device pixels (DPI already
 * applied) and denote the em (character) height.
 */
struct UILIB_API FontSpec
{
	std::wstring family;
	int pixelSize = 12;
	int weight = 400;
	bool italic = false;
	bool underline = false;
	bool strikeout = false;
};

/**
 * Backend independent raster image.
 *
 * Every frame is a top-down 32bpp BGRA buffer whose RGB channels are
 * premultiplied by alpha. Frames are owned by the source and stay valid for
 * its lifetime.
 */
class UILIB_API IImageSource : public nbase::SupportWeakCallback
{
public:
	virtual int GetFrameCount() const = 0;
	virtual int GetFrameWidth(int frame) const = 0;
	virtual int GetFrameHeight(int frame) const = 0;
	/** Bytes per row of the frame returned by GetFramePixels(). */
	virtual int GetFrameStride(int frame) const = 0;
	virtual const BYTE* GetFramePixels(int frame) const = 0;
	virtual bool HasAlpha() const = 0;
};

class IRenderContext;

class UILIB_API AutoClip : public nbase::SupportWeakCallback
{
public:
	AutoClip(IRenderContext* pRender, const UiRect& rc, bool bClip = true);
	AutoClip(IRenderContext* pRender, const UiRect& rcRound, int width, int height, bool bClip = true);
	~AutoClip();

private:
	IRenderContext *m_pRender;
	bool			m_bClip;
};

class UILIB_API IPen : public nbase::SupportWeakCallback
{
public:
	IPen(DWORD color, int width = 1) : color_(color) {};
	IPen(const IPen& r) : color_(r.color_) {};
	IPen& operator=(const IPen& r) = delete;

	virtual IPen* Clone() = 0;

	virtual void SetWidth(int width) = 0;
	virtual int GetWidth() = 0;
	virtual void SetColor(DWORD color) = 0;
	virtual DWORD GetColor() { return color_; };

	enum LineCap
	{
		LineCapFlat = 0,
		LineCapSquare = 1,
		LineCapRound = 2,
		LineCapTriangle = 3
	};
	virtual void SetStartCap(LineCap cap) = 0;
	virtual void SetEndCap(LineCap cap) = 0;
	virtual void SetDashCap(LineCap cap) = 0;
	virtual LineCap GetStartCap() = 0;
	virtual LineCap GetEndCap() = 0;
	virtual LineCap GetDashCap() = 0;

	enum LineJoin
	{
		LineJoinMiter = 0,
		LineJoinBevel = 1,
		LineJoinRound = 2,
		LineJoinMiterClipped = 3
	};
	virtual void SetLineJoin(LineJoin join) = 0;
	virtual LineJoin GetLineJoin() = 0;

	enum DashStyle
	{
		DashStyleSolid,          // 0
		DashStyleDash,           // 1
		DashStyleDot,            // 2
		DashStyleDashDot,        // 3
		DashStyleDashDotDot,     // 4
		DashStyleCustom          // 5
	};
	virtual void SetDashStyle(DashStyle style) = 0;
	virtual DashStyle GetDashStyle() = 0;

protected:
	DWORD color_ = 0;
};

class UILIB_API IBrush : public nbase::SupportWeakCallback
{
public:
	IBrush(DWORD color) : color_(color){};
	IBrush(const IBrush& r) : color_(r.color_) {};
	IBrush& operator=(const IBrush& r) = delete;

	virtual IBrush* Clone() = 0;

	virtual DWORD GetColor() { return color_; };

protected:
	DWORD color_ = 0;
};

class UILIB_API IMatrix : public nbase::SupportWeakCallback
{
public:
	virtual void Translate(int offsetX, int offsetY) = 0;
	virtual void Scale(int scaleX, int scaleY) = 0;
	virtual void Rotate(float angle) = 0;
	virtual void RotateAt(float angle, const CPoint& center) = 0;
};

class UILIB_API IPath : public nbase::SupportWeakCallback
{
public:
	IPath(){};
	IPath(const IPath& r){};
	IPath& operator=(const IPath& r) = delete;

	virtual IPath* Clone() = 0;
	virtual void Reset() = 0;

	enum FillMode
	{
		FillModeAlternate,        // 0
		FillModeWinding           // 1
	};
	virtual void SetFillMode(FillMode mode) = 0;
	virtual FillMode GetFillMode() = 0;

	virtual void StartFigure() = 0;
	virtual void CloseFigure() = 0;

	virtual void AddLine(int x1, int y1, int x2, int y2) = 0;
	virtual void AddLines(const CPoint* points, int count) = 0;
	virtual void AddBezier(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4) = 0;
	virtual void AddCurve(const CPoint* points, int count) = 0;
	virtual void AddRect(int left, int top, int right, int bottom) = 0;
	virtual void AddRect(const UiRect& rect) = 0;
	virtual void AddEllipse(int left, int top, int right, int bottom) = 0;
	virtual void AddEllipse(const UiRect& rect) = 0;
	virtual void AddArc(int x, int y, int width, int height, float startAngle, float sweepAngle) = 0;
	virtual void AddPie(int x, int y, int width, int height, float startAngle, float sweepAngle) = 0;
	virtual void AddPolygon(const CPoint* points, int count) = 0;

	virtual UiRect GetBound(const IPen* pen) = 0;
	virtual bool IsContainsPoint(int x, int y) = 0;
	virtual bool IsStrokeContainsPoint(int x, int y, const IPen* pen) = 0;

	virtual void Transform(const IMatrix* matrix) = 0;
};

class UILIB_API IRenderContext : public nbase::SupportWeakCallback
{
public:
	/**
	 * Attaches the context to the window that receives the paint. The backend
	 * creates whatever presentation surface that window needs.
	 */
	virtual void SetHostWindow(HWND hWnd) { (void)hWnd; }

	/**
	 * Presents the rendered frame to the host window.
	 *
	 * @param dirtyRect  area that changed, in logical window coordinates.
	 * @param windowAlpha window opacity (0..255) for backends that composite
	 *        with per-pixel alpha.
	 * @return false when this context cannot present to the window.
	 */
	virtual bool PresentToWindow(const UiRect& dirtyRect, BYTE windowAlpha) = 0;

	/**
	 * Composites another render context's content into dst (alpha/cache
	 * controls). source must have been created by the same factory.
	 */
	virtual bool DrawCachedContent(const UiRect& dst, IRenderContext* source,
		const UiRect& src, BYTE alpha) = 0;

	virtual bool Resize(int width, int height) = 0;
	virtual void Clear(const UiRect& rcDirty = UiRect()) = 0;
	virtual bool SupportsPartialClear() const = 0;
	/**
	 * True when a partial update must not be used because the presentation
	 * target is a rotating swap-chain buffer without buffer-age tracking (the
	 * untouched pixels would contain an older frame). Backends that present a
	 * persistent surface return false.
	 */
	virtual bool RequiresFullRepaint() const { return false; }
	/**
	 * Number of frames a swap-chain back buffer stays away from the screen.
	 * 0 means the presentation surface is persistent (partial redraw is safe).
	 * 2 means the current back buffer was presented two frames ago, so the
	 * previous frame's damage must be redrawn as well.
	 */
	virtual int GetBackBufferAge() const { return 0; }
	virtual std::unique_ptr<IRenderContext> Clone() = 0;

	/**
	 * Interactive move/resize hint.
	 *
	 * Set to true while the user drags a window border and false when the drag
	 * ends. A backend may lower the rendering quality to keep the resize
	 * responsive and must restore it on false.
	 */
	virtual void SetInteractiveResize(bool /*bInteractive*/) {}

	/**
	 * Reads the current content of rc back as top-down 32bpp BGRA with
	 * premultiplied alpha. destinationStride is in bytes and must be at least
	 * rc.GetWidth() * 4.
	 */
	virtual bool ReadPixels(const UiRect& rc, BYTE* destination, int destinationStride) const = 0;

	/**
	 * Draws a caller owned 32bpp BGRA buffer (top-down, premultiplied when
	 * alphaChannel is true). rcSource selects the sub-rectangle; an empty rect
	 * means the whole buffer. This is the backend neutral bridge for controls
	 * that produce their content outside the render backend.
	 */
	virtual bool DrawPixels(const UiRect& rcDest, const UiRect& rcSource,
		const BYTE* pixels, int width, int height, int stride,
		bool alphaChannel, BYTE uFade = 255) = 0;

	virtual int	GetWidth() = 0;
	virtual int GetHeight() = 0;
	virtual void ClearAlpha(const UiRect& rcDirty, int alpha = 0) = 0;
	virtual void RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding, int alpha) = 0;
	virtual void RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding = UiRect()) = 0;

	virtual bool IsRenderTransparent() const = 0;
	virtual bool SetRenderTransparent(bool bTransparent) = 0;

	virtual void Save() = 0;
	virtual void Restore() = 0;
	virtual CPoint OffsetWindowOrg(CPoint ptOffset) = 0;
	virtual CPoint SetWindowOrg(CPoint ptOffset) = 0;
	virtual CPoint GetWindowOrg() const = 0;

	virtual void SetClip(const UiRect& rc) = 0;
	virtual void SetRoundClip(const UiRect& rcItem, int width, int height) = 0;
	virtual void ClearClip() = 0;

	virtual void DrawImage(const UiRect& rcPaint, const IImageSource* image, int frame,
		bool bAlphaChannel,
		const UiRect& rcImageDest, const UiRect& rcImageSource, UiRect rcCorners,
		bool bBitmapDpiScale = false, BYTE uFade = 255,
		bool xtiled = false, bool ytiled = false, bool fullxtiled = true, bool fullytiled = true, int nTiledMargin = 0) = 0;

	/**
	 * Draws one frame rotated by angleDegrees (clockwise, 0 = upright) around
	 * the centre of rcDest.
	 */
	virtual void DrawImageRotated(const UiRect& rcPaint, const IImageSource* image, int frame,
		const UiRect& rcDest, float angleDegrees, bool bAlphaChannel, BYTE uFade = 255) = 0;

	virtual void DrawColor(const UiRect& rc, DWORD dwColor, BYTE uFade = 255) = 0;
	virtual void DrawColor(const UiRect& rc, const std::wstring& colorStr, BYTE uFade = 255) = 0;

	virtual void DrawLine(const UiRect& rc, int nSize, DWORD dwPenColor) = 0;
	virtual void DrawLine(const IPen* pen, int x1, int y1, int x2, int y2) = 0;
	virtual void DrawBezier(const IPen* pen, int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4) = 0;
	virtual void DrawRect(const UiRect& rc, int nSize, DWORD dwPenColor) = 0;
	virtual void DrawRoundRect(const UiRect& rc, const CSize& roundSize, int nSize, DWORD dwPenColor) = 0;

	virtual void DrawText(const UiRect& rc, const std::wstring& strText, DWORD dwTextColor, const std::wstring& strFontId, UINT uStyle, BYTE uFade = 255, bool bLineLimit = false, bool bFillPath = false) = 0;

	virtual void DrawEllipse(const UiRect& rc, int nSize, DWORD dwColor) = 0;
	virtual void FillEllipse(const UiRect& rc, DWORD dwColor) = 0;

	virtual UiRect MeasureText(const std::wstring& strText, const std::wstring& strFontId, UINT uStyle, int width = DUI_NOSET_VALUE) = 0;

	virtual void DrawPath(const IPath* path, const IPen* pen) = 0;
	virtual void FillPath(const IPath* path, const IBrush* brush) = 0;

	virtual void DrawBoxShadow(const UiRect& rc, const CSize& roundSize, const CPoint& cpOffset, int nBlurRadius, int nBlurSize, int nSpreadSize, DWORD dwColor, bool bExclude) = 0;
};

/**
 * How a backend presents a window that needs per-pixel alpha.
 * The UI layer only uses this to decide which window style to create.
 */
enum class LayeredWindowMode
{
	/** The backend cannot present a layered window. */
	None = 0,
	/** The window is composed by the desktop compositor (no redirection surface). */
	Composition = 1,
	/** The window is presented through the legacy layered-window API. */
	AlphaComposition = 2
};

class UILIB_API IRenderFactory
{
public:
	virtual ~IRenderFactory() = default;

	/** Diagnostic name of the backend, never used to select behaviour. */
	virtual const wchar_t* GetName() const = 0;

	/** Presentation mode available for layered (per-pixel alpha) windows. */
	virtual LayeredWindowMode GetLayeredWindowMode() const = 0;

	/** Minimal self test: creates a context, draws and reads a pixel back. */
	virtual bool Probe() = 0;

	virtual ui::IPen* CreatePen(DWORD color, int width = 1) = 0;
	virtual ui::IBrush* CreateBrush(DWORD corlor) = 0;
	virtual ui::IMatrix* CreateMatrix() = 0;
	virtual ui::IPath* CreatePath() = 0;
	virtual ui::IRenderContext* CreateRenderContext() = 0;
};

} // namespace ui

#endif // UI_RENDER_IRENDER_H_

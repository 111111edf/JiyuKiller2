#include "StdAfx.h"
#include <GdiPlus.h>
#include "Render/GDI+/Render.h"
#include "Render/GDI+/Pen.h"
#include "Render/GDI+/Brush.h"
#include "Render/GDI+/Path.h"

namespace ui {

namespace {

constexpr size_t kMaxImageCacheEntries = 256;
constexpr size_t kMaxPixelSurfaces = 8;

void DrawFunction(HDC hDC, bool bTransparent, UiRect rcDest, HDC hdcSrc, UiRect rcSrc, bool bAlphaChannel, int uFade)
{
	if (bTransparent || bAlphaChannel || uFade < 255
		|| (rcSrc.GetWidth() == rcDest.GetWidth() && rcSrc.GetHeight() == rcDest.GetHeight())) {
		BLENDFUNCTION ftn = { AC_SRC_OVER, 0, uFade, AC_SRC_ALPHA };
		::AlphaBlend(hDC, rcDest.left, rcDest.top, rcDest.GetWidth(), rcDest.GetHeight(),
			hdcSrc, rcSrc.left, rcSrc.top, rcSrc.GetWidth(), rcSrc.GetHeight(), ftn);
	}
	else {
		::StretchBlt(hDC, rcDest.left, rcDest.top, rcDest.GetWidth(), rcDest.GetHeight(),
			hdcSrc, rcSrc.left, rcSrc.top, rcSrc.GetWidth(), rcSrc.GetHeight(), SRCCOPY);
	}
}

} // namespace

RenderContext_GdiPlus::RenderContext_GdiPlus()
	: m_hDC(NULL)
	, m_hOldBitmap(NULL)
	, m_bTransparent(false)
{
	HDC hDC = ::GetDC(NULL);
	m_hDC = ::CreateCompatibleDC(hDC);
	::ReleaseDC(NULL, hDC);
	// A failed CreateCompatibleDC leaves the context without a surface; every
	// entry point below checks m_hDC and simply does nothing.
}

RenderContext_GdiPlus::~RenderContext_GdiPlus()
{
	ReleaseImageCache();
	ReleasePixelSurfaces();

	if (m_hOldBitmap != NULL)
	{
		::SelectObject(m_hDC, m_hOldBitmap);
		m_hOldBitmap = NULL;
	}

	if (m_hDC != NULL)
	{
		::DeleteDC(m_hDC);
		m_hDC = NULL;
	}
}

void RenderContext_GdiPlus::SetHostWindow(HWND hWnd)
{
	m_hostWindow = hWnd;
}

bool RenderContext_GdiPlus::PresentToWindow(const UiRect& dirtyRect, BYTE windowAlpha)
{
	if (!m_hostWindow || !::IsWindow(m_hostWindow) || m_hDC == NULL)
		return false;
	if (m_bitmap.GetBitmap() == NULL || m_bitmap.GetWidth() <= 0 || m_bitmap.GetHeight() <= 0)
		return false;

	RECT windowRect;
	::GetWindowRect(m_hostWindow, &windowRect);
	const int width = m_bitmap.GetWidth();
	const int height = m_bitmap.GetHeight();

	UiRect dirty = dirtyRect;
	if (dirty.IsRectEmpty())
		dirty = UiRect(0, 0, width, height);

	if ((::GetWindowLongPtrW(m_hostWindow, GWL_EXSTYLE) & WS_EX_LAYERED) != 0)
	{
		POINT ptDst = { windowRect.left, windowRect.top };
		SIZE size = { width, height };
		POINT ptSrc = { 0, 0 };
		BLENDFUNCTION blend = { AC_SRC_OVER, 0, windowAlpha, AC_SRC_ALPHA };
		const bool fullPaint = dirty.left <= 0 && dirty.top <= 0 &&
			dirty.right >= width && dirty.bottom >= height;
		RECT rcDirty = { dirty.left, dirty.top, dirty.right, dirty.bottom };

		UPDATELAYEREDWINDOWINFO info;
		::ZeroMemory(&info, sizeof(info));
		info.cbSize = sizeof(info);
		info.pptDst = &ptDst;
		info.psize = &size;
		info.hdcSrc = m_hDC;
		info.pptSrc = &ptSrc;
		info.pblend = &blend;
		info.dwFlags = ULW_ALPHA;
		info.prcDirty = fullPaint ? nullptr : &rcDirty;

		using UpdateLayeredWindowIndirectFn = BOOL(WINAPI*)(HWND, const UPDATELAYEREDWINDOWINFO*);
		static UpdateLayeredWindowIndirectFn updateIndirect = reinterpret_cast<UpdateLayeredWindowIndirectFn>(
			::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "UpdateLayeredWindowIndirect"));
		BOOL presented = updateIndirect ? updateIndirect(m_hostWindow, &info) : FALSE;
		if (!presented)
			presented = ::UpdateLayeredWindow(m_hostWindow, NULL, &ptDst, &size, m_hDC, &ptSrc, 0, &blend, ULW_ALPHA);
		return presented != FALSE;
	}

	HDC windowDc = ::GetDC(m_hostWindow);
	if (!windowDc)
		return false;
	BOOL presented = ::BitBlt(windowDc, dirty.left, dirty.top, dirty.GetWidth(), dirty.GetHeight(),
		m_hDC, dirty.left, dirty.top, SRCCOPY);
	::ReleaseDC(m_hostWindow, windowDc);
	return presented != FALSE;
}

bool RenderContext_GdiPlus::DrawCachedContent(const UiRect& dst, IRenderContext* source,
	const UiRect& src, BYTE alpha)
{
	RenderContext_GdiPlus* gdiSource = dynamic_cast<RenderContext_GdiPlus*>(source);
	if (!gdiSource || !gdiSource->m_hDC || !gdiSource->m_bitmap.GetBitmap())
		return false;
	if (m_hDC == NULL || dst.IsRectEmpty() || src.IsRectEmpty())
		return false;

	::SetWindowOrgEx(gdiSource->m_hDC, 0, 0, NULL);
	BLENDFUNCTION blend = { AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA };
	return ::AlphaBlend(m_hDC, dst.left, dst.top, dst.GetWidth(), dst.GetHeight(),
		gdiSource->m_hDC, src.left, src.top, src.GetWidth(), src.GetHeight(), blend) != FALSE;
}

bool RenderContext_GdiPlus::Resize(int width, int height)
{
	if (width <= 0)
		width = 1;
	if (height <= 0)
		height = 1;

	if (m_hDC == NULL)
		return false;
	if (m_bitmap.GetWidth() == width && m_bitmap.GetHeight() == height)
		return false;

	if (m_hOldBitmap != NULL)
	{
		::SelectObject(m_hDC, m_hOldBitmap);
		m_hOldBitmap = NULL;
	}

	// The GDI+ backend keeps a top-down DIB (the layout ReadPixels reports and
	// the one UpdateLayeredWindow expects).
	bool ret = m_bitmap.Init(m_hDC, width, height, true);
	HBITMAP bitmap = m_bitmap.GetBitmap();
	if (bitmap != NULL)
		m_hOldBitmap = (HBITMAP)::SelectObject(m_hDC, bitmap);
	return ret;
}

void RenderContext_GdiPlus::Clear(const UiRect& rcDirty)
{
	if (m_hDC == NULL)
		return;
	m_bitmap.Clear(rcDirty);
}

std::unique_ptr<ui::IRenderContext> RenderContext_GdiPlus::Clone()
{
	std::unique_ptr<ui::RenderContext_GdiPlus> pClone = std::make_unique<ui::RenderContext_GdiPlus>();
	pClone->Resize(GetWidth(), GetHeight());
	if (m_hDC != NULL)
		::BitBlt(pClone->m_hDC, 0, 0, GetWidth(), GetHeight(), m_hDC, 0, 0, SRCCOPY);
	return pClone;
}

bool RenderContext_GdiPlus::ReadPixels(const UiRect& rc, BYTE* destination, int destinationStride) const
{
	if (!destination || destinationStride <= 0)
		return false;
	BYTE* bits = const_cast<GdiBitmap&>(m_bitmap).GetBits();
	if (!bits)
		return false;

	UiRect area = rc;
	area.left = (std::max)(static_cast<int>(area.left), 0);
	area.top = (std::max)(static_cast<int>(area.top), 0);
	area.right = (std::min)(static_cast<int>(area.right), m_bitmap.GetWidth());
	area.bottom = (std::min)(static_cast<int>(area.bottom), m_bitmap.GetHeight());
	if (area.right <= area.left || area.bottom <= area.top)
		return false;

	const int rowBytes = area.GetWidth() * 4;
	if (destinationStride < rowBytes)
		return false;
	const int sourceStride = m_bitmap.GetStride() * 4;
	for (int y = area.top; y < area.bottom; ++y)
	{
		::memcpy(destination + static_cast<size_t>(y - area.top) * destinationStride,
			bits + static_cast<size_t>(y) * sourceStride + static_cast<size_t>(area.left) * 4,
			static_cast<size_t>(rowBytes));
	}
	return true;
}

RenderContext_GdiPlus::PixelSurface* RenderContext_GdiPlus::GetPixelSurface(int width, int height)
{
	if (width <= 0 || height <= 0)
		return nullptr;

	const uint64_t key = (static_cast<uint64_t>(width) << 32) | static_cast<uint32_t>(height);
	auto found = m_pixelSurfaces.find(key);
	if (found != m_pixelSurfaces.end())
		return &found->second;

	if (m_pixelSurfaces.size() >= kMaxPixelSurfaces)
	{
		for (auto& item : m_pixelSurfaces)
		{
			if (item.second.oldBitmap)
				::SelectObject(item.second.dc, item.second.oldBitmap);
			if (item.second.bitmap)
				::DeleteObject(item.second.bitmap);
			::DeleteDC(item.second.dc);
		}
		m_pixelSurfaces.clear();
	}

	PixelSurface surface;
	surface.dc = ::CreateCompatibleDC(m_hDC);
	if (!surface.dc)
		return nullptr;
	surface.bitmap = GdiBitmap::CreateDIBBitmap(surface.dc, width, height, true,
		reinterpret_cast<LPVOID*>(&surface.bits));
	if (!surface.bitmap || !surface.bits)
	{
		::DeleteDC(surface.dc);
		return nullptr;
	}
	surface.oldBitmap = ::SelectObject(surface.dc, surface.bitmap);
	surface.width = width;
	surface.height = height;

	auto inserted = m_pixelSurfaces.emplace(key, surface);
	return &inserted.first->second;
}

bool RenderContext_GdiPlus::DrawPixels(const UiRect& rcDest, const UiRect& rcSource,
	const BYTE* pixels, int width, int height, int stride,
	bool alphaChannel, BYTE uFade)
{
	if (!pixels || width <= 0 || height <= 0 || stride < width * 4)
		return false;
	if (m_hDC == NULL || rcDest.IsRectEmpty())
		return false;

	PixelSurface* surface = GetPixelSurface(width, height);
	if (!surface)
		return false;

	const size_t rowBytes = static_cast<size_t>(width) * 4;
	for (int y = 0; y < height; ++y)
	{
		BYTE* destination = surface->bits + static_cast<size_t>(y) * rowBytes;
		::memcpy(destination, pixels + static_cast<size_t>(y) * stride, rowBytes);
		if (!alphaChannel)
		{
			for (int x = 0; x < width; ++x)
				destination[x * 4 + 3] = 255;
		}
	}

	UiRect source = rcSource;
	if (source.IsRectEmpty())
		source = UiRect(0, 0, width, height);
	source.left = (std::max)(static_cast<int>(source.left), 0);
	source.top = (std::max)(static_cast<int>(source.top), 0);
	source.right = (std::min)(static_cast<int>(source.right), width);
	source.bottom = (std::min)(static_cast<int>(source.bottom), height);
	if (source.IsRectEmpty())
		return false;

	BLENDFUNCTION blend = { AC_SRC_OVER, 0, uFade, AC_SRC_ALPHA };
	return ::AlphaBlend(m_hDC, rcDest.left, rcDest.top, rcDest.GetWidth(), rcDest.GetHeight(),
		surface->dc, source.left, source.top, source.GetWidth(), source.GetHeight(), blend) != FALSE;
}

int RenderContext_GdiPlus::GetWidth()
{
	return m_bitmap.GetWidth();
}

int RenderContext_GdiPlus::GetHeight()
{
	return m_bitmap.GetHeight();
}

void RenderContext_GdiPlus::ClearAlpha(const UiRect& rcDirty, int alpha)
{
	m_bitmap.ClearAlpha(rcDirty, alpha);
}

void RenderContext_GdiPlus::RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding, int alpha)
{
	m_bitmap.RestoreAlpha(rcDirty, rcShadowPadding, alpha);
}

void RenderContext_GdiPlus::RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding /*= UiRect()*/)
{
	m_bitmap.RestoreAlpha(rcDirty, rcShadowPadding);
}

bool RenderContext_GdiPlus::IsRenderTransparent() const
{
	return m_bTransparent;
}

bool RenderContext_GdiPlus::SetRenderTransparent(bool bTransparent)
{
	bool oldValue = m_bTransparent;
	m_bTransparent = bTransparent;
	return oldValue;
}

void RenderContext_GdiPlus::Save()
{
	m_saveDC = SaveDC(m_hDC);
}

void RenderContext_GdiPlus::Restore()
{
	RestoreDC(m_hDC, m_saveDC);
}

CPoint RenderContext_GdiPlus::OffsetWindowOrg(CPoint ptOffset)
{
	CPoint ptOldWindowOrg;
	GetWindowOrgEx(m_hDC, &ptOldWindowOrg);
	ptOffset.Offset(ptOldWindowOrg.x, ptOldWindowOrg.y);
	::SetWindowOrgEx(m_hDC, ptOffset.x, ptOffset.y, NULL);
	return ptOldWindowOrg;
}

CPoint RenderContext_GdiPlus::SetWindowOrg(CPoint ptOffset)
{
	CPoint ptOldWindowOrg;
	GetWindowOrgEx(m_hDC, &ptOldWindowOrg);
	::SetWindowOrgEx(m_hDC, ptOffset.x, ptOffset.y, NULL);
	return ptOldWindowOrg;
}

CPoint RenderContext_GdiPlus::GetWindowOrg() const
{
	CPoint ptWindowOrg;
	GetWindowOrgEx(m_hDC, &ptWindowOrg);
	return ptWindowOrg;
}

void RenderContext_GdiPlus::SetClip(const UiRect& rc)
{
	m_clip.CreateClip(m_hDC, rc);
}

void RenderContext_GdiPlus::SetRoundClip(const UiRect& rc, int width, int height)
{
	m_clip.CreateRoundClip(m_hDC, rc, width, height);
}

void RenderContext_GdiPlus::ClearClip()
{
	m_clip.ClearClip(m_hDC);
}

void RenderContext_GdiPlus::UpdateImageGeneration()
{
	const unsigned int generation = GlobalManager::GetResourceGeneration();
	if (generation != m_imageGeneration)
	{
		ReleaseImageCache();
		m_imageGeneration = generation;
	}
}

void RenderContext_GdiPlus::ReleaseImageCache()
{
	for (auto& item : m_imageCache)
	{
		if (item.second.bitmap)
			::DeleteObject(item.second.bitmap);
	}
	m_imageCache.clear();
}

void RenderContext_GdiPlus::ReleasePixelSurfaces()
{
	for (auto& item : m_pixelSurfaces)
	{
		if (item.second.oldBitmap)
			::SelectObject(item.second.dc, item.second.oldBitmap);
		if (item.second.bitmap)
			::DeleteObject(item.second.bitmap);
		if (item.second.dc)
			::DeleteDC(item.second.dc);
	}
	m_pixelSurfaces.clear();
}

HBITMAP RenderContext_GdiPlus::GetImageBitmap(const IImageSource* image, int frame, bool alphaChannel)
{
	if (!image || frame < 0 || frame >= image->GetFrameCount())
		return NULL;

	UpdateImageGeneration();

	const auto key = std::make_tuple(image, frame, alphaChannel);
	auto found = m_imageCache.find(key);
	if (found != m_imageCache.end())
		return found->second.bitmap;

	const int width = image->GetFrameWidth(frame);
	const int height = image->GetFrameHeight(frame);
	const int stride = image->GetFrameStride(frame);
	const BYTE* pixels = image->GetFramePixels(frame);
	if (!pixels || width <= 0 || height <= 0 || stride < width * 4)
		return NULL;

	if (m_imageCache.size() >= kMaxImageCacheEntries)
		ReleaseImageCache();

	BYTE* bits = nullptr;
	HBITMAP bitmap = GdiBitmap::CreateDIBBitmap(m_hDC, width, height, true,
		reinterpret_cast<LPVOID*>(&bits));
	if (!bitmap || !bits)
	{
		if (bitmap)
			::DeleteObject(bitmap);
		return NULL;
	}

	const size_t rowBytes = static_cast<size_t>(width) * 4;
	for (int y = 0; y < height; ++y)
	{
		BYTE* destination = bits + static_cast<size_t>(y) * rowBytes;
		::memcpy(destination, pixels + static_cast<size_t>(y) * stride, rowBytes);
		if (!alphaChannel)
		{
			for (int x = 0; x < width; ++x)
				destination[x * 4 + 3] = 255;
		}
	}

	ImageCacheEntry entry;
	entry.bitmap = bitmap;
	entry.width = width;
	entry.height = height;
	m_imageCache[key] = entry;
	return bitmap;
}

void RenderContext_GdiPlus::DrawImage(const UiRect& rcPaint, const IImageSource* image, int frame,
	bool bAlphaChannel, const UiRect& rcImageDest, const UiRect& rcImageSource, UiRect rcCorners,
	bool bBitmapDpiScale, BYTE uFade, bool xtiled, bool ytiled,
	bool fullxtiled, bool fullytiled, int nTiledMargin)
{
	HBITMAP bitmap = GetImageBitmap(image, frame, bAlphaChannel);
	if (!bitmap)
		return;
	DrawBitmap(rcPaint, bitmap, bAlphaChannel, rcImageDest, rcImageSource, rcCorners,
		bBitmapDpiScale, uFade, xtiled, ytiled, fullxtiled, fullytiled, nTiledMargin);
}

void RenderContext_GdiPlus::DrawImageRotated(const UiRect& rcPaint, const IImageSource* image, int frame,
	const UiRect& rcDest, float angleDegrees, bool bAlphaChannel, BYTE uFade)
{
	if (!image || frame < 0 || frame >= image->GetFrameCount())
		return;
	UiRect intersection;
	if (!::IntersectRect(&intersection, &rcDest, &rcPaint))
		return;

	const int width = image->GetFrameWidth(frame);
	const int height = image->GetFrameHeight(frame);
	const int stride = image->GetFrameStride(frame);
	const BYTE* pixels = image->GetFramePixels(frame);
	if (!pixels || width <= 0 || height <= 0)
		return;

	// Force opaque alpha when the caller says the source has none; GDI+ reads
	// these pixels directly as premultiplied BGRA (PARGB).
	std::vector<BYTE> opaque;
	if (!bAlphaChannel)
	{
		opaque.assign(pixels, pixels + static_cast<size_t>(stride) * height);
		for (int y = 0; y < height; ++y)
		{
			BYTE* row = opaque.data() + static_cast<size_t>(y) * stride;
			for (int x = 0; x < width; ++x)
				row[x * 4 + 3] = 255;
		}
		pixels = opaque.data();
	}

	Gdiplus::Bitmap bitmap(width, height, stride, PixelFormat32bppPARGB,
		const_cast<BYTE*>(pixels));
	if (bitmap.GetLastStatus() != Gdiplus::Ok)
		return;

	Gdiplus::Graphics graphics(m_hDC);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
	graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

	Gdiplus::Matrix transform;
	transform.Translate(static_cast<Gdiplus::REAL>(rcDest.left + rcDest.GetWidth() * 0.5),
		static_cast<Gdiplus::REAL>(rcDest.top + rcDest.GetHeight() * 0.5));
	transform.Rotate(angleDegrees);
	transform.Translate(static_cast<Gdiplus::REAL>(-rcDest.GetWidth() * 0.5),
		static_cast<Gdiplus::REAL>(-rcDest.GetHeight() * 0.5));
	graphics.SetTransform(&transform);

	Gdiplus::ImageAttributes attributes;
	if (uFade < 255)
	{
		// Source pixels are premultiplied, so scale all four channels.
		const Gdiplus::REAL scale = static_cast<Gdiplus::REAL>(uFade) / 255.0f;
		Gdiplus::ColorMatrix matrix = {
			scale, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, scale, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, scale, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, scale, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 1.0f
		};
		attributes.SetColorMatrix(&matrix, Gdiplus::ColorMatrixFlagsDefault, Gdiplus::ColorAdjustTypeBitmap);
	}
	graphics.DrawImage(&bitmap,
		Gdiplus::RectF(0.0f, 0.0f, static_cast<Gdiplus::REAL>(rcDest.GetWidth()),
			static_cast<Gdiplus::REAL>(rcDest.GetHeight())),
		0, 0, width, height, Gdiplus::UnitPixel, &attributes);
}

void RenderContext_GdiPlus::DrawBitmap(const UiRect& rcPaint, HBITMAP hBitmap, bool bAlphaChannel,
	const UiRect& rcImageDest, const UiRect& rcImageSource, UiRect rcCorners, bool bBitmapDpiScale,
	BYTE uFade /*= 255*/, bool xtiled /*= false*/, bool ytiled /*= false*/,
	bool fullxtiled /*= true*/, bool fullytiled /*= true*/, int nTiledMargin /*=0*/)
{
	UiRect rcTestTemp;
	if (!::IntersectRect(&rcTestTemp, &rcImageDest, &rcPaint)) return;
	if (m_hDC == NULL) return;

	if (hBitmap == NULL) return;

	HDC hCloneDC = ::CreateCompatibleDC(m_hDC);
	HBITMAP hOldBitmap = (HBITMAP) ::SelectObject(hCloneDC, hBitmap);
	int stretchBltMode = ::SetStretchBltMode(m_hDC, HALFTONE);

	UiRect rcTemp;
	UiRect rcSource;
	UiRect rcDest;
	UiRect rcDpiCorner = rcCorners;
	DpiManager::GetInstance()->ScaleRect(rcDpiCorner);
	// 濡傛灉婧愪綅鍥惧凡缁忔寜鐓PI缂╂斁杩囷紝閭ｄ箞瀵瑰簲鐨刢orner涔熺缉鏀句竴涓?	if (bBitmapDpiScale)
		rcCorners = rcDpiCorner;

	// middle
	rcDest.left = rcImageDest.left + rcDpiCorner.left;
	rcDest.top = rcImageDest.top + rcDpiCorner.top;
	rcDest.right = rcImageDest.right - rcDpiCorner.right;
	rcDest.bottom = rcImageDest.bottom - rcDpiCorner.bottom;
	rcSource.left = rcImageSource.left + rcCorners.left;
	rcSource.top = rcImageSource.top + rcCorners.top;
	rcSource.right = rcImageSource.right - rcCorners.right;
	rcSource.bottom = rcImageSource.bottom - rcCorners.bottom;
	if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
		if (!xtiled && !ytiled) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
		else if (xtiled && ytiled) {
			LONG lWidth = rcImageSource.right - rcImageSource.left - rcCorners.left - rcCorners.right;
			LONG lHeight = rcImageSource.bottom - rcImageSource.top - rcCorners.top - rcCorners.bottom;
			int iTimesX = (rcDest.right - rcDest.left + lWidth - 1) / lWidth;
			int iTimesY = (rcDest.bottom - rcDest.top + lHeight - 1) / lHeight;
			for (int j = 0; j < iTimesY; ++j) {
				LONG lDestTop = rcDest.top + lHeight * j;
				LONG lDestBottom = rcDest.top + lHeight * (j + 1);
				LONG lDrawHeight = lHeight;
				if (lDestBottom > rcDest.bottom) {
					lDrawHeight -= lDestBottom - rcDest.bottom;
					lDestBottom = rcDest.bottom;
				}
				for (int i = 0; i < iTimesX; ++i) {
					LONG lDestLeft = rcDest.left + lWidth * i;
					LONG lDestRight = rcDest.left + lWidth * (i + 1);
					LONG lDrawWidth = lWidth;
					if (lDestRight > rcDest.right) {
						lDrawWidth -= lDestRight - rcDest.right;
						lDestRight = rcDest.right;
					}
					rcDest.left = rcDest.left + lWidth * i;
					rcDest.top = rcDest.top + lHeight * j;
					rcDest.right = rcDest.left + lDestRight - lDestLeft;
					rcDest.bottom = rcDest.top + lDestBottom - lDestTop;
					rcSource.left = rcImageSource.left + rcCorners.left;
					rcSource.top = rcImageSource.top + rcCorners.top;
					rcSource.right = rcSource.left + lDrawWidth;
					rcSource.bottom = rcSource.top + lDrawHeight;
					DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
				}
			}
		}
		else if (xtiled) { // supp
			LONG lWidth = rcImageSource.right - rcImageSource.left - rcCorners.left - rcCorners.right;
			int iTimes = (rcDest.right - rcDest.left + lWidth - 1) / lWidth;
			for (int i = 0; i < iTimes; ++i) {
				LONG lDestLeft = rcDest.left + lWidth * i;
				LONG lDestRight = rcDest.left + lWidth * (i + 1);
				LONG lDrawWidth = lWidth;
				if (lDestRight > rcDest.right) {
					lDrawWidth -= lDestRight - rcDest.right;
					lDestRight = rcDest.right;
				}
				rcDest.left = lDestLeft;
				rcDest.top = rcDest.top;
				rcDest.right = lDestRight;
				rcDest.bottom = rcDest.top + rcDest.bottom;
				rcSource.left = rcImageSource.left + rcCorners.left;
				rcSource.top = rcImageSource.top + rcCorners.top;
				rcSource.right = rcSource.left + lDrawWidth;
				rcSource.bottom = rcImageSource.bottom - rcCorners.bottom;
				DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
			}
		}
		else { // ytiled
			LONG lHeight = rcImageSource.bottom - rcImageSource.top - rcCorners.top - rcCorners.bottom;
			int iTimes = 0;
			if (fullytiled)
				iTimes = (rcDest.bottom - rcDest.top + lHeight + nTiledMargin - 1) / (lHeight + nTiledMargin);
			else
				iTimes = (rcDest.bottom - rcDest.top + nTiledMargin) / (lHeight + nTiledMargin);

			UiRect rcDestTemp;
			rcDestTemp.left = rcDest.left;
			rcDestTemp.right = rcDest.left + rcSource.GetWidth();

			for (int i = 0; i < iTimes; ++i) {
				LONG lDestTop = rcDest.top + lHeight*i + i*nTiledMargin;
				LONG lDestBottom = lDestTop + lHeight;
				LONG lDrawHeight = lHeight;
				if (lDestBottom > rcDest.bottom) {
					lDrawHeight -= lDestBottom - rcDest.bottom;
					lDestBottom = rcDest.bottom;
				}

				rcSource.left = rcImageSource.left + rcCorners.left;
				rcSource.top = rcImageSource.top + rcCorners.top;
				rcSource.right = rcImageSource.right - rcCorners.right;
				rcSource.bottom = rcSource.top + lDrawHeight;

				rcDestTemp.top = lDestTop;
				rcDestTemp.bottom = lDestBottom;

				DrawFunction(m_hDC, m_bTransparent, rcDestTemp, hCloneDC, rcSource, bAlphaChannel, uFade);
			}
		}
	}

	// left-top
	if (rcCorners.left > 0 && rcCorners.top > 0) {
		rcDest.left = rcImageDest.left;
		rcDest.top = rcImageDest.top;
		rcDest.right = rcImageDest.left + rcDpiCorner.left;
		rcDest.bottom = rcImageDest.top + rcDpiCorner.top;
		rcSource.left = rcImageSource.left;
		rcSource.top = rcImageSource.top;
		rcSource.right = rcImageSource.left + rcCorners.left;
		rcSource.bottom = rcImageSource.top + rcCorners.top;
		if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
	}
	// top
	if (rcCorners.top > 0) {
		rcDest.left = rcImageDest.left + rcDpiCorner.left;
		rcDest.top = rcImageDest.top;
		rcDest.right = rcImageDest.right - rcDpiCorner.right;
		rcDest.bottom = rcImageDest.top + rcDpiCorner.top;
		rcSource.left = rcImageSource.left + rcCorners.left;
		rcSource.top = rcImageSource.top;
		rcSource.right = rcImageSource.right - rcCorners.right;
		rcSource.bottom = rcImageSource.top + rcCorners.top;
		if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
	}
	// right-top
	if (rcCorners.right > 0 && rcCorners.top > 0) {
		rcDest.left = rcImageDest.right - rcDpiCorner.right;
		rcDest.top = rcImageDest.top;
		rcDest.right = rcImageDest.right;
		rcDest.bottom = rcImageDest.top + rcDpiCorner.top;
		rcSource.left = rcImageSource.right - rcCorners.right;
		rcSource.top = rcImageSource.top;
		rcSource.right = rcImageSource.right;
		rcSource.bottom = rcImageSource.top + rcCorners.top;
		if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
	}
	// left
	if (rcCorners.left > 0) {
		rcDest.left = rcImageDest.left;
		rcDest.top = rcImageDest.top + rcDpiCorner.top;
		rcDest.right = rcImageDest.left + rcDpiCorner.left;
		rcDest.bottom = rcImageDest.bottom - rcDpiCorner.bottom;
		rcSource.left = rcImageSource.left;
		rcSource.top = rcImageSource.top + rcCorners.top;
		rcSource.right = rcImageSource.left + rcCorners.left;
		rcSource.bottom = rcImageSource.bottom - rcCorners.bottom;
		if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
	}
	// right
	if (rcCorners.right > 0) {
		rcDest.left = rcImageDest.right - rcDpiCorner.right;
		rcDest.top = rcImageDest.top + rcDpiCorner.top;
		rcDest.right = rcImageDest.right;
		rcDest.bottom = rcImageDest.bottom - rcDpiCorner.bottom;
		rcSource.left = rcImageSource.right - rcCorners.right;
		rcSource.top = rcImageSource.top + rcCorners.top;
		rcSource.right = rcImageSource.right;
		rcSource.bottom = rcImageSource.bottom - rcCorners.bottom;
		if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
	}
	// left-bottom
	if (rcCorners.left > 0 && rcCorners.bottom > 0) {
		rcDest.left = rcImageDest.left;
		rcDest.top = rcImageDest.bottom - rcDpiCorner.bottom;
		rcDest.right = rcImageDest.left + rcDpiCorner.left;
		rcDest.bottom = rcImageDest.bottom;
		rcSource.left = rcImageSource.left;
		rcSource.top = rcImageSource.bottom - rcCorners.bottom;
		rcSource.right = rcImageSource.left + rcCorners.left;
		rcSource.bottom = rcImageSource.bottom;
		if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
	}
	// bottom
	if (rcCorners.bottom > 0) {
		rcDest.left = rcImageDest.left + rcDpiCorner.left;
		rcDest.top = rcImageDest.bottom - rcDpiCorner.bottom;
		rcDest.right = rcImageDest.right - rcDpiCorner.right;
		rcDest.bottom = rcImageDest.bottom;
		rcSource.left = rcImageSource.left + rcCorners.left;
		rcSource.top = rcImageSource.bottom - rcCorners.bottom;
		rcSource.right = rcImageSource.right - rcCorners.right;
		rcSource.bottom = rcImageSource.bottom;
		if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
	}
	// right-bottom
	if (rcCorners.right > 0 && rcCorners.bottom > 0) {
		rcDest.left = rcImageDest.right - rcDpiCorner.right;
		rcDest.top = rcImageDest.bottom - rcDpiCorner.bottom;
		rcDest.right = rcImageDest.right;
		rcDest.bottom = rcImageDest.bottom;
		rcSource.left = rcImageSource.right - rcCorners.right;
		rcSource.top = rcImageSource.bottom - rcCorners.bottom;
		rcSource.right = rcImageSource.right;
		rcSource.bottom = rcImageSource.bottom;
		if (::IntersectRect(&rcTemp, &rcPaint, &rcDest)) {
			DrawFunction(m_hDC, m_bTransparent, rcDest, hCloneDC, rcSource, bAlphaChannel, uFade);
		}
	}

	::SetStretchBltMode(m_hDC, stretchBltMode);
	::SelectObject(hCloneDC, hOldBitmap);
	::DeleteDC(hCloneDC);
}

void RenderContext_GdiPlus::DrawColor(const UiRect& rc, DWORD dwColor, BYTE uFade)
{
	DWORD dwNewColor = dwColor;
	if (uFade < 255) {
		int alpha = dwColor >> 24;
		dwNewColor = dwColor & 0xffffff;
		alpha *= double(uFade) / 255;
		dwNewColor += alpha << 24;
	}

	Gdiplus::Graphics graphics(m_hDC);
	Gdiplus::Color color(dwNewColor);
	Gdiplus::SolidBrush brush(color);
	Gdiplus::RectF rcFill(rc.left, rc.top, rc.GetWidth(), rc.GetHeight());
	graphics.FillRectangle(&brush, rcFill);
}

void RenderContext_GdiPlus::DrawColor(const UiRect& rc, const std::wstring& colorStr, BYTE uFade /*= 255*/)
{
	if (colorStr.empty()) {
		return;
	}

	DWORD dwColor = GlobalManager::GetTextColor(colorStr);
	DrawColor(rc, dwColor, uFade);
}

void RenderContext_GdiPlus::DrawLine(const UiRect& rc, int nSize, DWORD dwPenColor)
{
	Gdiplus::Graphics graphics(m_hDC);
	Gdiplus::Pen pen(Gdiplus::Color(dwPenColor), (Gdiplus::REAL)nSize);
	graphics.DrawLine(&pen, Gdiplus::Point(rc.left, rc.top), Gdiplus::Point(rc.right, rc.bottom));
}

void RenderContext_GdiPlus::DrawLine(const IPen* pen, int x1, int y1, int x2, int y2)
{
	Gdiplus::Graphics graphics(m_hDC);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	graphics.DrawLine(((Pen_GdiPlus*)pen)->GetPen(), x1, y1, x2, y2);
}

void RenderContext_GdiPlus::DrawBezier(const IPen* pen, int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4)
{
	Gdiplus::Graphics graphics(m_hDC);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	graphics.DrawBezier(((Pen_GdiPlus*)pen)->GetPen(), x1, y1, x2, y2, x3, y3, x4, y4);
}

void RenderContext_GdiPlus::DrawRect(const UiRect& rc, int nSize, DWORD dwPenColor)
{
	Gdiplus::Graphics graphics(m_hDC);
	Gdiplus::Pen pen(Gdiplus::Color(dwPenColor), (Gdiplus::REAL)nSize);
	graphics.DrawRectangle(&pen, rc.left, rc.top, rc.GetWidth(), rc.GetHeight());
}

void RenderContext_GdiPlus::DrawRoundRect(const UiRect& rc, const CSize& roundSize, int nSize, DWORD dwPenColor)
{
	Gdiplus::Graphics graphics(m_hDC);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	Gdiplus::Pen pen(Gdiplus::Color(dwPenColor), (Gdiplus::REAL)nSize);

	Gdiplus::GraphicsPath pPath;
	pPath.AddArc(rc.left, rc.top, roundSize.cx, roundSize.cy, 180, 90);
	pPath.AddLine(rc.left + roundSize.cx, rc.top, rc.right - roundSize.cx, rc.top);
	pPath.AddArc(rc.right - roundSize.cx, rc.top, roundSize.cx, roundSize.cy, 270, 90);
	pPath.AddLine(rc.right, rc.top + roundSize.cy, rc.right, rc.bottom - roundSize.cy);
	pPath.AddArc(rc.right - roundSize.cx, rc.bottom - roundSize.cy, roundSize.cx, roundSize.cy, 0, 90);
	pPath.AddLine(rc.right - roundSize.cx, rc.bottom, rc.left + roundSize.cx, rc.bottom);
	pPath.AddArc(rc.left, rc.bottom - roundSize.cy, roundSize.cx, roundSize.cy, 90, 90);
	pPath.AddLine(rc.left, rc.bottom - roundSize.cy, rc.left, rc.top + roundSize.cy);
	pPath.CloseFigure();

	graphics.DrawPath(&pen, &pPath);
}

void RenderContext_GdiPlus::DrawText(const UiRect& rc, const std::wstring& strText, DWORD dwTextColor, const std::wstring& strFontId, UINT uStyle, BYTE uFade /*= 255*/, bool bLineLimit /*= false*/, bool bFillPath /*= false*/)
{
	if (strText.empty()) return;
	if (m_hDC == NULL) return;

	// An unknown font id has no HFONT; draw with the stock UI font instead of
	// leaving the DC without a usable font.
	HFONT hFont = GlobalManager::GetFont(strFontId);
	if (!hFont)
		hFont = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));

	Gdiplus::InstalledFontCollection installedFontCollection;

	// How many font families are installed?
	int count = installedFontCollection.GetFamilyCount();
	if (count == 0) {

		::SetBkMode(m_hDC, TRANSPARENT);
		::SetTextColor(m_hDC, RGB(GetBValue(dwTextColor), GetGValue(dwTextColor),
			GetRValue(dwTextColor)));
		HFONT hOldFont = (HFONT)::SelectObject(m_hDC, hFont);

		RECT rcGdi = { rc.left,rc.top,rc.right,rc.bottom };
		::DrawText(m_hDC, strText.c_str(), -1, &rcGdi, uStyle);
		::SelectObject(m_hDC, hOldFont);

		return;
	}

	Gdiplus::Graphics graphics(m_hDC);
	Gdiplus::Font font(m_hDC, hFont);

	Gdiplus::RectF rcPaint((Gdiplus::REAL)rc.left, (Gdiplus::REAL)rc.top, (Gdiplus::REAL)(rc.right - rc.left), (Gdiplus::REAL)(rc.bottom - rc.top));
	int alpha = dwTextColor >> 24;
	uFade *= double(alpha) / 255;
	if (uFade == 255) {
		uFade = 254;
	}
	Gdiplus::SolidBrush tBrush(Gdiplus::Color(uFade, GetBValue(dwTextColor), GetGValue(dwTextColor), GetRValue(dwTextColor)));

	Gdiplus::StringFormat stringFormat = Gdiplus::StringFormat::GenericTypographic();
	if ((uStyle & DT_END_ELLIPSIS) != 0) {
		stringFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
	}

	int formatFlags = 0;
	if ((uStyle & DT_NOCLIP) != 0) {
		formatFlags |= Gdiplus::StringFormatFlagsNoClip;
	}
	if ((uStyle & DT_SINGLELINE) != 0) {
		formatFlags |= Gdiplus::StringFormatFlagsNoWrap;
	}
	if (bLineLimit) {
		formatFlags |= Gdiplus::StringFormatFlagsLineLimit;
	}
	stringFormat.SetFormatFlags(formatFlags);

	if ((uStyle & DT_LEFT) != 0) {
		stringFormat.SetAlignment(Gdiplus::StringAlignmentNear);
	}
	else if ((uStyle & DT_CENTER) != 0) {
		stringFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
	}
	else if ((uStyle & DT_RIGHT) != 0) {
		stringFormat.SetAlignment(Gdiplus::StringAlignmentFar);
	}
	else {
		stringFormat.SetAlignment(Gdiplus::StringAlignmentNear);
	}

	if ((uStyle & DT_TOP) != 0) {
		stringFormat.SetLineAlignment(Gdiplus::StringAlignmentNear);
	}
	else if ((uStyle & DT_VCENTER) != 0) {
		TFontInfo* fontInfo = GlobalManager::GetTFontInfo(strFontId);
		if (fontInfo && fontInfo->sFontName == std::wstring(L"\u65b0\u5b8b\u4f53")) {
			if (rcPaint.Height >= fontInfo->iSize + 2) {
				rcPaint.Offset(0, 1);
			}
		}
		stringFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
	}
	else if ((uStyle & DT_BOTTOM) != 0) {
		stringFormat.SetLineAlignment(Gdiplus::StringAlignmentFar);
	}
	else {
		stringFormat.SetLineAlignment(Gdiplus::StringAlignmentNear);
	}

	graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
	graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
	graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintSystemDefault);

	if (bFillPath) {
		graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		Gdiplus::GraphicsPath path;
		Gdiplus::FontFamily font_family;
		font.GetFamily(&font_family);
		path.AddString(strText.c_str(), (int)strText.length(), &font_family, font.GetStyle(),
			font.GetSize(), rcPaint, &stringFormat);
		graphics.FillPath(&tBrush, &path);
		return;
	}
	graphics.DrawString(strText.c_str(), (int)strText.length(), &font, rcPaint, &stringFormat, &tBrush);
}

void RenderContext_GdiPlus::DrawEllipse(const UiRect& rc, int nSize, DWORD dwColor)
{
	Gdiplus::Graphics graphics(m_hDC);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	Gdiplus::Pen pen(dwColor, nSize);
	graphics.DrawEllipse(&pen, rc.left, rc.top, rc.GetWidth(), rc.GetHeight());
}

void RenderContext_GdiPlus::FillEllipse(const UiRect& rc, DWORD dwColor)
{
	Gdiplus::Graphics graphics(m_hDC);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	Gdiplus::SolidBrush brush(dwColor);
	graphics.FillEllipse(&brush, rc.left, rc.top, rc.GetWidth(), rc.GetHeight());
}

void RenderContext_GdiPlus::DrawPath(const IPath* path, const IPen* pen)
{
	Gdiplus::Graphics graphics(m_hDC);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	graphics.DrawPath(((Pen_GdiPlus*)pen)->GetPen(), ((Path_Gdiplus*)path)->GetPath());
}

void RenderContext_GdiPlus::FillPath(const IPath* path, const IBrush* brush)
{
	Gdiplus::Graphics graphics(m_hDC);
	graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
	graphics.FillPath(((Brush_Gdiplus*)brush)->GetBrush(), ((Path_Gdiplus*)path)->GetPath());
}

void RenderContext_GdiPlus::DrawBoxShadow(const UiRect& rc,
	const CSize& roundSize,
	const CPoint& cpOffset,
	int nBlurRadius,
	int nBlurSize,
	int nSpreadSize,
	DWORD dwColor,
	bool bExclude)
{
	// dwColor == 0 is a legitimate "nothing to draw" (transparent or an
	// unparsable colour); the shadow is simply skipped instead of asserting.
	if (dwColor == 0)
		return;

	ui::UiRect destRc = rc;
	destRc.Offset(cpOffset);
	destRc.left -= nBlurSize;
	destRc.top -= nBlurSize;
	destRc.right += nBlurSize;
	destRc.bottom += nBlurSize;

	Gdiplus::REAL scale = 1.0f;

	Gdiplus::RectF srcRc(0.0f, 0.0f, destRc.GetWidth() / scale, destRc.GetHeight() / scale);
	Gdiplus::RectF excludeRc(abs(nBlurSize) / scale,
		abs(nBlurSize) / scale,
		srcRc.Width - abs(nBlurSize) * 2.0f / scale,
		srcRc.Height - abs(nBlurSize) * 2.0f / scale);

	Gdiplus::GraphicsPath shadowPath;
	Gdiplus::GraphicsPath excludePath;

	auto add_roundcorner_path = [](Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, const CSize& roundSize) {
		path.AddArc(rect.GetLeft(), rect.GetTop(), (Gdiplus::REAL)roundSize.cx, (Gdiplus::REAL)roundSize.cy, 180, 90);
		path.AddLine(rect.GetLeft() + (Gdiplus::REAL)roundSize.cx, rect.GetTop(), rect.GetRight() - (Gdiplus::REAL)roundSize.cx, rect.GetTop());
		path.AddArc(rect.GetRight() - (Gdiplus::REAL)roundSize.cx, rect.GetTop(), (Gdiplus::REAL)roundSize.cx, (Gdiplus::REAL)roundSize.cy, 270, 90);
		path.AddLine(rect.GetRight(), rect.GetTop() + (Gdiplus::REAL)roundSize.cy, rect.GetRight(), rect.GetBottom() - (Gdiplus::REAL)roundSize.cy);
		path.AddArc(rect.GetRight() - (Gdiplus::REAL)roundSize.cx, rect.GetBottom() - (Gdiplus::REAL)roundSize.cy, (Gdiplus::REAL)roundSize.cx, (Gdiplus::REAL)roundSize.cy, 0, 90);
		path.AddLine(rect.GetRight() - (Gdiplus::REAL)roundSize.cx, rect.GetBottom(), rect.GetLeft() + (Gdiplus::REAL)roundSize.cx, rect.GetBottom());
		path.AddArc(rect.GetLeft(), rect.GetBottom() - (Gdiplus::REAL)roundSize.cy, (Gdiplus::REAL)roundSize.cx, (Gdiplus::REAL)roundSize.cy, 90, 90);
		path.AddLine(rect.GetLeft(), rect.GetBottom() - (Gdiplus::REAL)roundSize.cy, rect.GetLeft(), rect.GetTop() + (Gdiplus::REAL)roundSize.cy);
		path.CloseFigure();
	};

	add_roundcorner_path(shadowPath, srcRc, roundSize);

	if (bExclude)
		add_roundcorner_path(excludePath, excludeRc, roundSize);

	Gdiplus::PathGradientBrush gradientPathBrush(&shadowPath);
	gradientPathBrush.SetWrapMode(Gdiplus::WrapMode::WrapModeClamp);

	Gdiplus::Color colors[] = { Gdiplus::Color::Transparent,Gdiplus::Color(dwColor) ,Gdiplus::Color(dwColor) };
	Gdiplus::REAL pos[] = { 0.0f,0.7f,1.0f };

	gradientPathBrush.SetInterpolationColors(colors, pos, 3);

	Gdiplus::Bitmap tempBitmap(srcRc.Width, srcRc.Height);
	Gdiplus::Graphics tempRender(&tempBitmap);

	if (bExclude) {
		Gdiplus::Region excludeRegion(&excludePath);
		tempRender.ExcludeClip(&excludeRegion);
	}

	tempRender.FillPath(&gradientPathBrush, &shadowPath);

	Gdiplus::BlurParams blurParams;
	blurParams.expandEdge = false;
	blurParams.radius = nBlurRadius;

	Gdiplus::Blur blurEffect;
	blurEffect.SetParameters(&blurParams);

	RECT rcBlurEffect{ nBlurSize,nBlurSize,srcRc.Width - 2 * nBlurSize,srcRc.Height - 2 * nBlurSize };
	tempBitmap.ApplyEffect(&blurEffect, &rcBlurEffect);

	Gdiplus::Graphics graphics(m_hDC);
	graphics.DrawImage(&tempBitmap,
		Gdiplus::RectF(destRc.left, destRc.top, destRc.GetWidth(), destRc.GetHeight()),
		0, 0, srcRc.Width, srcRc.Height,
		Gdiplus::UnitPixel);
}

ui::UiRect RenderContext_GdiPlus::MeasureText(const std::wstring& strText, const std::wstring& strFontId, UINT uStyle, int width /*= DUI_NOSET_VALUE*/)
{
	// Keep measuring with the same font the text will be drawn with.
	HFONT hFont = GlobalManager::GetFont(strFontId);
	if (!hFont)
		hFont = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));

	Gdiplus::InstalledFontCollection installedFontCollection;

	// How many font families are installed?
	int count = installedFontCollection.GetFamilyCount();
	if (count == 0) {
		::SetBkMode(m_hDC, TRANSPARENT);
		HFONT hOldFont = (HFONT)::SelectObject(m_hDC, hFont);

		SIZE size = { 0 };
		GetTextExtentPoint32(m_hDC, strText.c_str(), _tcslen(strText.c_str()), &size);
		::SelectObject(m_hDC, hOldFont);

		UiRect rc(int(0), int(0), int(size.cx + 1), int(size.cy + 1));
		return rc;
	}

	Gdiplus::Graphics graphics(m_hDC);
	Gdiplus::Font font(m_hDC, hFont);
	Gdiplus::RectF bounds;

	Gdiplus::StringFormat stringFormat = Gdiplus::StringFormat::GenericTypographic();
	int formatFlags = 0;
	if ((uStyle & DT_SINGLELINE) != 0) {
		formatFlags |= Gdiplus::StringFormatFlagsNoWrap;
	}
	stringFormat.SetFormatFlags(formatFlags);

	if (width == DUI_NOSET_VALUE) {
		graphics.MeasureString(strText.c_str(), (int)strText.length(), &font, Gdiplus::PointF(), &stringFormat, &bounds);
	}
	else {
		Gdiplus::REAL height = 0;
		if ((uStyle & DT_SINGLELINE) != 0) {
			Gdiplus::RectF rcEmpty((Gdiplus::REAL)0, (Gdiplus::REAL)0, (Gdiplus::REAL)0, (Gdiplus::REAL)0);
			graphics.MeasureString(L"娴嬭瘯", 2, &font, rcEmpty, &stringFormat, &bounds);
			height = bounds.Height;
		}
		Gdiplus::RectF rcText((Gdiplus::REAL)0, (Gdiplus::REAL)0, (Gdiplus::REAL)width, height);
		graphics.MeasureString(strText.c_str(), (int)strText.length(), &font, rcText, &stringFormat, &bounds);
	}

	UiRect rc(int(bounds.GetLeft()), int(bounds.GetTop()), int(bounds.GetRight() + 1), int(bounds.GetBottom() + 1));
	return rc;
}

} // namespace ui

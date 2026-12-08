#include "stdafx.h"
#include "CircleProgress.h"
#include "shlwapi.h"
#include <cmath>

namespace ui
{

namespace
{

DWORD LerpColor(DWORD from, DWORD to, float factor)
{
	if (factor <= 0.0f)
		return from;
	if (factor >= 1.0f)
		return to;

	auto channel = [factor](DWORD a, DWORD b, int shift) -> DWORD {
		const float value = static_cast<float>((a >> shift) & 0xFF) +
			(static_cast<float>((b >> shift) & 0xFF) - static_cast<float>((a >> shift) & 0xFF)) * factor;
		return static_cast<DWORD>(value + 0.5f) & 0xFF;
	};

	return (channel(from, to, 24) << 24) | (channel(from, to, 16) << 16) |
		(channel(from, to, 8) << 8) | channel(from, to, 0);
}

/** Matches the linear gradient the control historically used. */
DWORD GradientColorAt(float position, DWORD from, DWORD to)
{
	static const float kPositions[] = { 0.0f, 0.2f, 0.8f, 1.0f };
	static const float kFactors[] = { 0.0f, 0.4f, 0.6f, 1.0f };

	float factor = 1.0f;
	if (position <= kPositions[0])
	{
		factor = kFactors[0];
	}
	else if (position >= kPositions[3])
	{
		factor = kFactors[3];
	}
	else
	{
		for (int i = 1; i < 4; ++i)
		{
			if (position <= kPositions[i])
			{
				const float span = kPositions[i] - kPositions[i - 1];
				const float t = span > 0.0f ? (position - kPositions[i - 1]) / span : 0.0f;
				factor = kFactors[i - 1] + (kFactors[i] - kFactors[i - 1]) * t;
				break;
			}
		}
	}
	return LerpColor(from, to, factor);
}

/** Creates render resources with the backend of the window that owns the control. */
class RenderResourceFactory
{
public:
	explicit RenderResourceFactory(Control* control)
	{
		m_factory = control && control->GetWindow() ? control->GetWindow()->GetRenderFactory() : nullptr;
	}

	std::unique_ptr<IPath> CreatePath() const
	{
		if (m_factory)
			return std::unique_ptr<IPath>(m_factory->CreatePath());
		return GlobalManager::CreatePath();
	}

	std::unique_ptr<IPen> CreatePen(DWORD color, int width) const
	{
		if (m_factory)
			return std::unique_ptr<IPen>(m_factory->CreatePen(color, width));
		return GlobalManager::CreatePen(color, width);
	}

private:
	IRenderFactory* m_factory = nullptr;
};

} // namespace

CircleProgress::CircleProgress() :
	m_bCircular(true),
	m_bClockwise(true),
	m_nCircleWidth(1),
	m_dwBackgroundColor(0),
	m_dwForegroundColor(0),
	m_dwGradientColor(0),
	m_indicator()
{

}

std::wstring CircleProgress::GetType() const
{
	return DUI_CTR_CIRCLEPROGRESS;
}

void CircleProgress::SetAttribute(const std::wstring& srName, const std::wstring& strValue)
{
	if (srName == _T("circular")) SetCircular(strValue == _T("true"));
	else if (srName == _T("circlewidth")) SetCircleWidth(_ttoi(strValue.c_str()));
	else if (srName == _T("indicator")) SetIndicator(strValue);
	else if (srName == _T("clockwise")) SetClockwiseRotation(strValue == _T("true"));
	else if (srName == _T("bgcolor")) {
		LPCTSTR pValue = strValue.c_str();
		while (*pValue > _T('\0') && *pValue <= _T(' ')) pValue = ::CharNext(pValue);
		SetBackgroudColor(pValue);
	}
	else if (srName == _T("fgcolor")) {
		LPCTSTR pValue = strValue.c_str();
		while (*pValue > _T('\0') && *pValue <= _T(' ')) pValue = ::CharNext(pValue);
		SetForegroudColor(pValue);
	}
	else if (srName == _T("gradientcolor")) {
		LPCTSTR pValue = strValue.c_str();
		while (*pValue > _T('\0') && *pValue <= _T(' ')) pValue = ::CharNext(pValue);
		SetCircleGradientColor(pValue);
	}
	else Progress::SetAttribute(srName, strValue);
}

void CircleProgress::PaintStatusImage(IRenderContext* pRender)
{
	Progress::PaintStatusImage(pRender);
	if (!m_bCircular)
		return;

	const int direction = m_bClockwise ? 1 : -1;
	const int borderSize = 1;
	const RenderResourceFactory resources(this);

	CPoint center;
	center.x = m_rcItem.left + (m_rcItem.right - m_rcItem.left) / 2;
	center.y = m_rcItem.top + (m_rcItem.bottom - m_rcItem.top) / 2;

	const int side = (std::min)(m_rcItem.right - m_rcItem.left, m_rcItem.bottom - m_rcItem.top);
	if (side <= 0)
		return;

	UiRect rcBorder(center.x - side / 2, center.y - side / 2,
		center.x - side / 2 + side, center.y - side / 2 + side);

	// Keep the ring inside the indicator icon.
	const int indicatorWidth = m_indicator ? m_indicator->GetFrameWidth(0) : 0;
	const int indicatorHeight = m_indicator ? m_indicator->GetFrameHeight(0) : 0;
	UiRect outer = rcBorder;
	if (m_indicator && indicatorWidth > 0)
	{
		outer.left += indicatorWidth / 2;
		outer.right -= indicatorWidth / 2;
		outer.top += indicatorWidth / 2;
		outer.bottom -= indicatorWidth / 2;
	}
	else
	{
		outer.left += m_nCircleWidth / 2;
		outer.right -= m_nCircleWidth / 2;
		outer.top += m_nCircleWidth / 2;
		outer.bottom -= m_nCircleWidth / 2;
	}
	outer.left += 1;
	outer.top += 1;
	outer.right -= 1;
	outer.bottom -= 1;

	if (outer.GetWidth() <= 0 || outer.GetHeight() <= 0)
		return;

	// Background ring.
	{
		std::unique_ptr<IPath> path = resources.CreatePath();
		std::unique_ptr<IPen> pen = resources.CreatePen(m_dwBackgroundColor, m_nCircleWidth);
		if (path && pen)
		{
			path->AddEllipse(outer);
			pRender->DrawPath(path.get(), pen.get());
		}
	}

	float fraction = 1.0f;
	if (m_nMax > m_nMin)
	{
		fraction = static_cast<float>(m_nValue - m_nMin) / static_cast<float>(m_nMax - m_nMin);
	}
	if (fraction < 0.0f)
		fraction = 0.0f;
	if (fraction > 1.0f)
		fraction = 1.0f;

	const float sweep = static_cast<float>(direction) * 360.0f * fraction;
	if (sweep == 0.0f)
	{
		// Nothing to draw for the foreground.
	}
	else if (m_dwGradientColor == 0)
	{
		std::unique_ptr<IPath> path = resources.CreatePath();
		std::unique_ptr<IPen> pen = resources.CreatePen(m_dwForegroundColor, m_nCircleWidth);
		if (path && pen)
		{
			if (std::fabs(sweep) >= 359.5f)
				path->AddEllipse(outer);
			else
				path->AddArc(outer.left, outer.top, outer.GetWidth(), outer.GetHeight(), 270.0f, sweep);
			pRender->DrawPath(path.get(), pen.get());
		}
	}
	else
	{
		// Segment the arc so each piece can carry the vertical gradient color.
		const int segments = (std::max)(1, static_cast<int>(std::ceil(std::fabs(sweep) / 5.0f)));
		const float segmentSweep = sweep / segments;
		const float radiusY = outer.GetHeight() * 0.5f;
		const float centerY = (outer.top + outer.bottom) * 0.5f;

		for (int i = 0; i < segments; ++i)
		{
			const float start = 270.0f + segmentSweep * i;
			const float mid = start + segmentSweep * 0.5f;
			const float radians = mid * 3.14159265358979323846f / 180.0f;
			const float y = centerY + radiusY * std::sin(radians);
			float position = outer.GetHeight() > 0 ? (y - outer.top) / static_cast<float>(outer.GetHeight()) : 0.0f;
			if (position < 0.0f) position = 0.0f;
			if (position > 1.0f) position = 1.0f;

			std::unique_ptr<IPath> path = resources.CreatePath();
			std::unique_ptr<IPen> pen = resources.CreatePen(
				GradientColorAt(position, m_dwForegroundColor, m_dwGradientColor), m_nCircleWidth);
			if (!path || !pen)
				continue;

			path->AddArc(outer.left, outer.top, outer.GetWidth(), outer.GetHeight(), start, segmentSweep);
			pRender->DrawPath(path.get(), pen.get());
		}
	}

	// Indicator icon: it orbits the ring centre and rotates with the progress.
	if (m_indicator && indicatorWidth > 0 && indicatorHeight > 0)
	{
		const float progressDegrees = direction * 360.0f * fraction;
		const float radians = progressDegrees * 3.14159265358979323846f / 180.0f;
		const float cosine = std::cos(radians);
		const float sine = std::sin(radians);

		const float indicatorCenterX = static_cast<float>(center.x);
		const float indicatorCenterY = outer.top + borderSize * 0.5f;
		const float relativeX = indicatorCenterX - static_cast<float>(center.x);
		const float relativeY = indicatorCenterY - static_cast<float>(center.y);

		const float rotatedX = relativeX * cosine - relativeY * sine;
		const float rotatedY = relativeX * sine + relativeY * cosine;

		const int destCenterX = center.x + static_cast<int>(rotatedX + 0.5f);
		const int destCenterY = center.y + static_cast<int>(rotatedY + 0.5f);
		UiRect rcDest(destCenterX - indicatorWidth / 2, destCenterY - indicatorHeight / 2,
			destCenterX - indicatorWidth / 2 + indicatorWidth,
			destCenterY - indicatorHeight / 2 + indicatorHeight);

		const float baseAngle = m_bClockwise ? 90.0f : 270.0f;
		pRender->DrawImageRotated(m_rcPaint, m_indicator.get(), 0, rcDest,
			baseAngle + progressDegrees, m_indicator->HasAlpha());
	}
}

void CircleProgress::ClearImageCache()
{
	__super::ClearImageCache();
	m_indicator.reset();
}

void CircleProgress::SetCircular(bool bCircular /*= true*/)
{
	m_bCircular = bCircular;
	Invalidate();
}

void CircleProgress::SetClockwiseRotation(bool bClockwise /*= true*/)
{
	if (bClockwise != m_bClockwise)
	{
		m_bClockwise = bClockwise;
		Invalidate();
	}
}

void CircleProgress::SetCircleWidth(int nCircleWidth)
{
	m_nCircleWidth = nCircleWidth;
	Invalidate();
}


void CircleProgress::SetBackgroudColor(const std::wstring& strColor)
{
	m_dwBackgroundColor = GlobalManager::GetTextColor(strColor);
	ASSERT(m_dwBackgroundColor != 0);
	Invalidate();
}

void CircleProgress::SetForegroudColor(const std::wstring& strColor)
{
	m_dwForegroundColor = GlobalManager::GetTextColor(strColor);
	ASSERT(m_dwForegroundColor != 0);
	Invalidate();
}

void CircleProgress::SetIndicator(const std::wstring& sIndicatorImage)
{
	if (m_sIndicatorImage != sIndicatorImage)
	{
		m_sIndicatorImage = sIndicatorImage;
		m_indicator.reset();

		std::wstring imagepath = m_sIndicatorImage;
		if (!::PathFileExistsW(imagepath.c_str())) {
			imagepath = GlobalManager::GetResourcePath() +
				(m_pWindow ? m_pWindow->GetWindowResourcePath() : std::wstring()) + imagepath;
		}
		if (!::PathFileExistsW(imagepath.c_str())) {
			return;
		}

		// Use the shared image cache so the render backend's texture cache is
		// invalidated when this image is released (resource generation).
		m_indicator = GlobalManager::GetImage(imagepath);
		if (m_indicator) {
			Invalidate();
		}
	}
}

void CircleProgress::SetCircleGradientColor(const std::wstring& strColor)
{
	m_dwGradientColor = GlobalManager::GetTextColor(strColor);
	ASSERT(m_dwGradientColor != 0);
	Invalidate();
}

}

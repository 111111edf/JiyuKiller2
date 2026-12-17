#include "StdAfx.h"
#include "Render/D3D11/D3D11Path.h"
#include "Render/D3D11/D3D11Pen.h"
#include "Render/D3D11/D3D11Matrix.h"

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

#include <algorithm>

namespace ui
{

namespace
{

constexpr size_t kInvalidContour = static_cast<size_t>(-1);

} // namespace

Path_D3D11::Path_D3D11() = default;

Path_D3D11::Path_D3D11(const Path_D3D11& r)
	: contours_(r.contours_)
	, fillMode_(r.fillMode_)
	, hasCurrentPoint_(r.hasCurrentPoint_)
	, currentContour_(r.currentContour_)
	, currentPoint_(r.currentPoint_)
{
}

ui::IPath* Path_D3D11::Clone()
{
	return new Path_D3D11(*this);
}

void Path_D3D11::Reset()
{
	contours_.clear();
	fillMode_ = FillModeAlternate;
	hasCurrentPoint_ = false;
	currentContour_ = kInvalidContour;
	currentPoint_ = d3d11::Vec2();
}

void Path_D3D11::SetFillMode(FillMode mode)
{
	fillMode_ = mode;
}

IPath::FillMode Path_D3D11::GetFillMode()
{
	return fillMode_;
}

void Path_D3D11::StartFigure()
{
	hasCurrentPoint_ = false;
	currentContour_ = kInvalidContour;
}

void Path_D3D11::CloseFigure()
{
	if (currentContour_ != kInvalidContour && currentContour_ < contours_.size())
		contours_[currentContour_].closed = true;

	hasCurrentPoint_ = false;
	currentContour_ = kInvalidContour;
}

void Path_D3D11::BeginContour()
{
	d3d11::Contour contour;
	contours_.push_back(contour);
	currentContour_ = contours_.size() - 1;
}

void Path_D3D11::AddClosedContour(const std::vector<d3d11::Vec2>& points)
{
	if (points.size() < 2)
		return;

	d3d11::Contour contour;
	contour.points = points;
	contour.closed = true;
	contours_.push_back(contour);

	hasCurrentPoint_ = false;
	currentContour_ = kInvalidContour;
}

void Path_D3D11::AddLine(int x1, int y1, int x2, int y2)
{
	d3d11::Vec2 start(static_cast<float>(x1), static_cast<float>(y1));
	d3d11::Vec2 end(static_cast<float>(x2), static_cast<float>(y2));

	if (!hasCurrentPoint_)
	{
		BeginContour();
		contours_[currentContour_].points.push_back(start);
		hasCurrentPoint_ = true;
		currentPoint_ = start;
	}
	else if (currentPoint_.x != start.x || currentPoint_.y != start.y)
	{
		contours_[currentContour_].points.push_back(start);
		currentPoint_ = start;
	}

	contours_[currentContour_].points.push_back(end);
	currentPoint_ = end;
}

void Path_D3D11::AddLines(const CPoint* points, int count)
{
	if (!points || count < 2)
		return;

	for (int i = 0; i + 1 < count; ++i)
		AddLine(points[i].x, points[i].y, points[i + 1].x, points[i + 1].y);
}

void Path_D3D11::AddBezier(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4)
{
	d3d11::Vec2 p0(static_cast<float>(x1), static_cast<float>(y1));
	d3d11::Vec2 p1(static_cast<float>(x2), static_cast<float>(y2));
	d3d11::Vec2 p2(static_cast<float>(x3), static_cast<float>(y3));
	d3d11::Vec2 p3(static_cast<float>(x4), static_cast<float>(y4));

	if (!hasCurrentPoint_)
	{
		BeginContour();
		contours_[currentContour_].points.push_back(p0);
		hasCurrentPoint_ = true;
		currentPoint_ = p0;
	}
	else if (currentPoint_.x != p0.x || currentPoint_.y != p0.y)
	{
		contours_[currentContour_].points.push_back(p0);
		currentPoint_ = p0;
	}

	d3d11::FlattenCubic(p0, p1, p2, p3, contours_[currentContour_].points);
	currentPoint_ = p3;
}

void Path_D3D11::AddCurve(const CPoint* points, int count)
{
	if (!points || count < 2)
		return;

	d3d11::Vec2 first(static_cast<float>(points[0].x), static_cast<float>(points[0].y));

	if (!hasCurrentPoint_)
	{
		BeginContour();
		contours_[currentContour_].points.push_back(first);
		hasCurrentPoint_ = true;
		currentPoint_ = first;
	}
	else if (currentPoint_.x != first.x || currentPoint_.y != first.y)
	{
		contours_[currentContour_].points.push_back(first);
		currentPoint_ = first;
	}

	// The reference AddCurve builds a cardinal spline with tension 0.5. Convert every
	// span to a cubic bezier and flatten it.
	for (int i = 0; i + 1 < count; ++i)
	{
		d3d11::Vec2 p0 = i == 0
			? d3d11::Vec2(static_cast<float>(points[i].x), static_cast<float>(points[i].y))
			: d3d11::Vec2(static_cast<float>(points[i - 1].x), static_cast<float>(points[i - 1].y));
		d3d11::Vec2 p1(static_cast<float>(points[i].x), static_cast<float>(points[i].y));
		d3d11::Vec2 p2(static_cast<float>(points[i + 1].x), static_cast<float>(points[i + 1].y));
		d3d11::Vec2 p3 = (i + 2 < count)
			? d3d11::Vec2(static_cast<float>(points[i + 2].x), static_cast<float>(points[i + 2].y))
			: p2;

		d3d11::Vec2 c1 = p1 + (p2 - p0) * (1.0f / 6.0f);
		d3d11::Vec2 c2 = p2 - (p3 - p1) * (1.0f / 6.0f);
		d3d11::FlattenCubic(p1, c1, c2, p2, contours_[currentContour_].points);
		currentPoint_ = p2;
	}
}

void Path_D3D11::AddRect(int left, int top, int right, int bottom)
{
	std::vector<d3d11::Vec2> points = {
		d3d11::Vec2(static_cast<float>(left), static_cast<float>(top)),
		d3d11::Vec2(static_cast<float>(right), static_cast<float>(top)),
		d3d11::Vec2(static_cast<float>(right), static_cast<float>(bottom)),
		d3d11::Vec2(static_cast<float>(left), static_cast<float>(bottom)),
	};
	AddClosedContour(points);
}

void Path_D3D11::AddRect(const UiRect& rect)
{
	AddRect(rect.left, rect.top, rect.right, rect.bottom);
}

void Path_D3D11::AddEllipse(int left, int top, int right, int bottom)
{
	d3d11::Contour contour;
	d3d11::BuildEllipseContour(static_cast<float>(left), static_cast<float>(top),
		static_cast<float>(right), static_cast<float>(bottom), contour);
	if (!contour.points.empty())
		AddClosedContour(contour.points);
}

void Path_D3D11::AddEllipse(const UiRect& rect)
{
	AddEllipse(rect.left, rect.top, rect.right, rect.bottom);
}

void Path_D3D11::AddArc(int x, int y, int width, int height, float startAngle, float sweepAngle)
{
	d3d11::Vec2 center(static_cast<float>(x) + width * 0.5f, static_cast<float>(y) + height * 0.5f);
	std::vector<d3d11::Vec2> points;
	d3d11::FlattenArc(center, std::fabs(static_cast<float>(width)) * 0.5f,
		std::fabs(static_cast<float>(height)) * 0.5f, startAngle, sweepAngle, true, points);

	if (points.empty())
		return;

	// The reference AddArc appends to the current figure and connects the current point
	// to the arc start; only a path without a current figure starts a new one.
	if (!hasCurrentPoint_)
	{
		BeginContour();
		contours_[currentContour_].points.push_back(points.front());
	}
	else if (currentPoint_.x != points.front().x || currentPoint_.y != points.front().y)
	{
		contours_[currentContour_].points.push_back(points.front());
	}

	for (size_t i = 1; i < points.size(); ++i)
		contours_[currentContour_].points.push_back(points[i]);

	hasCurrentPoint_ = true;
	currentPoint_ = points.back();
}

void Path_D3D11::AddPie(int x, int y, int width, int height, float startAngle, float sweepAngle)
{
	d3d11::Vec2 center(static_cast<float>(x) + width * 0.5f, static_cast<float>(y) + height * 0.5f);
	std::vector<d3d11::Vec2> arc;
	d3d11::FlattenArc(center, std::fabs(static_cast<float>(width)) * 0.5f,
		std::fabs(static_cast<float>(height)) * 0.5f, startAngle, sweepAngle, true, arc);

	if (arc.empty())
		return;

	std::vector<d3d11::Vec2> points;
	points.reserve(arc.size() + 1);
	points.push_back(center);
	points.insert(points.end(), arc.begin(), arc.end());
	AddClosedContour(points);
}

void Path_D3D11::AddPolygon(const CPoint* points, int count)
{
	if (!points || count < 2)
		return;

	std::vector<d3d11::Vec2> contour;
	contour.reserve(count);
	for (int i = 0; i < count; ++i)
		contour.push_back(d3d11::Vec2(static_cast<float>(points[i].x), static_cast<float>(points[i].y)));

	AddClosedContour(contour);
}

ui::UiRect Path_D3D11::GetBound(const IPen* pen)
{
	UiRect bounds;
	if (!d3d11::ComputeBounds(contours_, bounds))
		return bounds;

	if (pen)
	{
		const Pen_D3D11* d3dPen = dynamic_cast<const Pen_D3D11*>(pen);
		if (!d3dPen)
			return bounds;
		int inflate = (std::max)(1, d3dPen->WidthValue() / 2 + 1);
		bounds.left -= inflate;
		bounds.top -= inflate;
		bounds.right += inflate;
		bounds.bottom += inflate;
	}

	return bounds;
}

bool Path_D3D11::IsContainsPoint(int x, int y)
{
	return d3d11::ContainsPoint(contours_, d3d11::Vec2(static_cast<float>(x), static_cast<float>(y)),
		fillMode_ == FillModeWinding);
}

bool Path_D3D11::IsStrokeContainsPoint(int x, int y, const IPen* pen)
{
	if (!pen)
		return false;
	const Pen_D3D11* d3dPen = dynamic_cast<const Pen_D3D11*>(pen);
	if (!d3dPen)
		return false;

	float distance = d3d11::DistanceToStroke(contours_,
		d3d11::Vec2(static_cast<float>(x), static_cast<float>(y)));
	return distance <= (std::max)(0.5f, static_cast<float>(d3dPen->WidthValue()) * 0.5f);
}

void Path_D3D11::Transform(const IMatrix* matrix)
{
	if (!matrix)
		return;

	const Matrix_D3D11* d3dMatrix = dynamic_cast<const Matrix_D3D11*>(matrix);
	if (!d3dMatrix)
		return;
	for (d3d11::Contour& contour : contours_)
	{
		for (d3d11::Vec2& point : contour.points)
		{
			float x = point.x;
			float y = point.y;
			d3dMatrix->TransformPoint(x, y);
			point.x = x;
			point.y = y;
		}
	}

	if (hasCurrentPoint_)
	{
		float x = currentPoint_.x;
		float y = currentPoint_.y;
		d3dMatrix->TransformPoint(x, y);
		currentPoint_.x = x;
		currentPoint_.y = y;
	}
}

} // namespace ui

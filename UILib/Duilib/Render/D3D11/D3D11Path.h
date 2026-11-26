#ifndef UI_RENDER_D3D11_PATH_H_
#define UI_RENDER_D3D11_PATH_H_

#pragma once

#include "Render/D3D11/D3D11Geometry.h"

namespace ui
{

/** D3D11 backend path. Curves are flattened into polylines when added. */
class UILIB_API Path_D3D11 : public IPath
{
public:
	Path_D3D11();
	Path_D3D11(const Path_D3D11& r);
	Path_D3D11& operator=(const Path_D3D11& r) = delete;

	virtual IPath* Clone() override;
	virtual void Reset() override;

	virtual void SetFillMode(FillMode mode) override;
	virtual FillMode GetFillMode() override;

	virtual void StartFigure() override;
	virtual void CloseFigure() override;

	virtual void AddLine(int x1, int y1, int x2, int y2) override;
	virtual void AddLines(const CPoint* points, int count) override;
	virtual void AddBezier(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4) override;
	virtual void AddCurve(const CPoint* points, int count) override;
	virtual void AddRect(int left, int top, int right, int bottom) override;
	virtual void AddRect(const UiRect& rect) override;
	virtual void AddEllipse(int left, int top, int right, int bottom) override;
	virtual void AddEllipse(const UiRect& rect) override;
	virtual void AddArc(int x, int y, int width, int height, float startAngle, float sweepAngle) override;
	virtual void AddPie(int x, int y, int width, int height, float startAngle, float sweepAngle) override;
	virtual void AddPolygon(const CPoint* points, int count) override;

	virtual UiRect GetBound(const IPen* pen) override;
	virtual bool IsContainsPoint(int x, int y) override;
	virtual bool IsStrokeContainsPoint(int x, int y, const IPen* pen) override;

	virtual void Transform(const IMatrix* matrix) override;

	const std::vector<d3d11::Contour>& GetContours() const { return contours_; }
	FillMode GetFillModeValue() const { return fillMode_; }

private:
	void BeginContour();
	void AddClosedContour(const std::vector<d3d11::Vec2>& points);

private:
	std::vector<d3d11::Contour> contours_;
	FillMode fillMode_ = FillModeAlternate;
	bool hasCurrentPoint_ = false;
	size_t currentContour_ = static_cast<size_t>(-1);
	d3d11::Vec2 currentPoint_;
};

} // namespace ui

#endif // UI_RENDER_D3D11_PATH_H_

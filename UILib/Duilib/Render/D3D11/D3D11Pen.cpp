#include "StdAfx.h"
#include "Render/D3D11/D3D11Pen.h"

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

namespace ui
{

Pen_D3D11::Pen_D3D11(DWORD color, int width /*= 1*/)
	: IPen(color, width)
	, width_(width)
{
}

Pen_D3D11::Pen_D3D11(const Pen_D3D11& r)
	: IPen(r)
	, width_(r.width_)
	, startCap_(r.startCap_)
	, endCap_(r.endCap_)
	, dashCap_(r.dashCap_)
	, lineJoin_(r.lineJoin_)
	, dashStyle_(r.dashStyle_)
{
}

ui::IPen* Pen_D3D11::Clone()
{
	return new Pen_D3D11(*this);
}

void Pen_D3D11::SetWidth(int width)
{
	width_ = width;
}

int Pen_D3D11::GetWidth()
{
	return width_;
}

void Pen_D3D11::SetColor(DWORD color)
{
	color_ = color;
}

void Pen_D3D11::SetStartCap(LineCap cap)
{
	startCap_ = cap;
}

void Pen_D3D11::SetEndCap(LineCap cap)
{
	endCap_ = cap;
}

void Pen_D3D11::SetDashCap(LineCap cap)
{
	dashCap_ = cap;
}

IPen::LineCap Pen_D3D11::GetStartCap()
{
	return startCap_;
}

IPen::LineCap Pen_D3D11::GetEndCap()
{
	return endCap_;
}

IPen::LineCap Pen_D3D11::GetDashCap()
{
	return dashCap_;
}

void Pen_D3D11::SetLineJoin(LineJoin join)
{
	lineJoin_ = join;
}

IPen::LineJoin Pen_D3D11::GetLineJoin()
{
	return lineJoin_;
}

void Pen_D3D11::SetDashStyle(DashStyle style)
{
	dashStyle_ = style;
}

IPen::DashStyle Pen_D3D11::GetDashStyle()
{
	return dashStyle_;
}

} // namespace ui

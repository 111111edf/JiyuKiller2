#include "StdAfx.h"

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

namespace ui
{

Brush_D3D11::Brush_D3D11(DWORD color)
	: IBrush(color)
{
}

Brush_D3D11::Brush_D3D11(HBITMAP bitmap)
	: IBrush(bitmap)
	, bitmapHandle_(bitmap)
{
}

Brush_D3D11::Brush_D3D11(const Brush_D3D11& r)
	: IBrush(r)
	, bitmapHandle_(r.bitmapHandle_)
{
}

ui::IBrush* Brush_D3D11::Clone()
{
	return new Brush_D3D11(*this);
}

} // namespace ui

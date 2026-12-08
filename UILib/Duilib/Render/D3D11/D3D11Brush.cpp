#include "StdAfx.h"
#include "Render/D3D11/D3D11Brush.h"

namespace ui
{

Brush_D3D11::Brush_D3D11(DWORD color)
	: IBrush(color)
{
}

Brush_D3D11::Brush_D3D11(const Brush_D3D11& r)
	: IBrush(r)
{
}

ui::IBrush* Brush_D3D11::Clone()
{
	return new Brush_D3D11(*this);
}

} // namespace ui

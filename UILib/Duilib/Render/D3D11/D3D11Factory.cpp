#include "StdAfx.h"

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

#include "Render/D3D11/D3D11Brush.h"
#include "Render/D3D11/D3D11Context.h"
#include "Render/D3D11/D3D11Factory.h"
#include "Render/D3D11/D3D11Matrix.h"
#include "Render/D3D11/D3D11Path.h"
#include "Render/D3D11/D3D11Pen.h"

namespace ui
{

ui::IPen* RenderFactory_D3D11::CreatePen(DWORD color, int width /*= 1*/)
{
	return new Pen_D3D11(color, width);
}

ui::IBrush* RenderFactory_D3D11::CreateBrush(DWORD color)
{
	return new Brush_D3D11(color);
}

ui::IBrush* RenderFactory_D3D11::CreateBrush(HBITMAP bitmap)
{
	return new Brush_D3D11(bitmap);
}

ui::IMatrix* RenderFactory_D3D11::CreateMatrix()
{
	return new Matrix_D3D11();
}

ui::IPath* RenderFactory_D3D11::CreatePath()
{
	return new Path_D3D11();
}

ui::IBitmap* RenderFactory_D3D11::CreateBitmap()
{
	return new GdiBitmap();
}

ui::IRenderContext* RenderFactory_D3D11::CreateRenderContext()
{
	return new RenderContext_D3D11();
}

} // namespace ui

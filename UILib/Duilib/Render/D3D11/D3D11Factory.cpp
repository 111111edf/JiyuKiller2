#include "StdAfx.h"

#undef min
#undef max

#include "Render/D3D11/D3D11Factory.h"
#include "Render/D3D11/D3D11Context.h"
#include "Render/D3D11/D3D11Device.h"
#include "Render/D3D11/D3D11Pen.h"
#include "Render/D3D11/D3D11Brush.h"
#include "Render/D3D11/D3D11Matrix.h"
#include "Render/D3D11/D3D11Path.h"

namespace ui
{

const wchar_t* RenderFactory_D3D11::GetName() const
{
	return L"D3D11";
}

LayeredWindowMode RenderFactory_D3D11::GetLayeredWindowMode() const
{
	// Per-pixel alpha windows are presented through DirectComposition when the
	// system provides it (Windows 8+). Windows 7 falls back to the other backend.
	return D3D11Device::Instance().SupportsComposition()
		? LayeredWindowMode::Composition
		: LayeredWindowMode::None;
}

bool RenderFactory_D3D11::Probe()
{
	RenderContext_D3D11 context;
	if (!context.Resize(8, 8))
		return false;
	context.Clear();
	context.DrawColor(UiRect(0, 0, 8, 8), 0xFFFF0000, 255);

	BYTE pixel[4] = { 0, 0, 0, 0 };
	if (!context.ReadPixels(UiRect(0, 0, 1, 1), pixel, 4))
		return false;
	// Top-down BGRA: opaque red.
	return pixel[0] <= 4 && pixel[1] <= 4 && pixel[2] >= 250 && pixel[3] >= 250;
}

ui::IPen* RenderFactory_D3D11::CreatePen(DWORD color, int width /*= 1*/)
{
	return new Pen_D3D11(color, width);
}

ui::IBrush* RenderFactory_D3D11::CreateBrush(DWORD color)
{
	return new Brush_D3D11(color);
}

ui::IMatrix* RenderFactory_D3D11::CreateMatrix()
{
	return new Matrix_D3D11();
}

ui::IPath* RenderFactory_D3D11::CreatePath()
{
	return new Path_D3D11();
}

ui::IRenderContext* RenderFactory_D3D11::CreateRenderContext()
{
	return new RenderContext_D3D11();
}

} // namespace ui

#include "StdAfx.h"
#include <GdiPlus.h>
#include "Render/GDI+/Factory.h"
#include "Render/GDI+/Render.h"
#include "Render/GDI+/Pen.h"
#include "Render/GDI+/Brush.h"
#include "Render/GDI+/Matrix.h"
#include "Render/GDI+/Path.h"

namespace ui {

namespace {

/**
 * GDI+ must be initialized before this backend is used. Keeping the lifetime
 * here keeps the process wide render selection independent from image decoding
 * and from any other subsystem.
 */
struct GdiplusLifetime
{
	ULONG_PTR token = 0;

	GdiplusLifetime()
	{
		Gdiplus::GdiplusStartupInput input;
		Gdiplus::GdiplusStartup(&token, &input, nullptr);
	}

	~GdiplusLifetime()
	{
		if (token != 0)
			Gdiplus::GdiplusShutdown(token);
	}
};

GdiplusLifetime& GetGdiplusLifetime()
{
	static GdiplusLifetime lifetime;
	return lifetime;
}

} // namespace

RenderFactory_GdiPlus::RenderFactory_GdiPlus()
{
	GetGdiplusLifetime();
}

RenderFactory_GdiPlus::~RenderFactory_GdiPlus() = default;

const wchar_t* RenderFactory_GdiPlus::GetName() const
{
	return L"GDI+";
}

LayeredWindowMode RenderFactory_GdiPlus::GetLayeredWindowMode() const
{
	return LayeredWindowMode::AlphaComposition;
}

bool RenderFactory_GdiPlus::Probe()
{
	RenderContext_GdiPlus context;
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

ui::IPen* RenderFactory_GdiPlus::CreatePen(DWORD color, int width /*= 1*/)
{
	return new Pen_GdiPlus(color, width);
}

ui::IBrush* RenderFactory_GdiPlus::CreateBrush(DWORD color)
{
	return new Brush_Gdiplus(color);
}

ui::IMatrix* RenderFactory_GdiPlus::CreateMatrix()
{
	return new Matrix_Gdiplus();
}

ui::IPath* RenderFactory_GdiPlus::CreatePath()
{
	return new Path_Gdiplus();
}

ui::IRenderContext* RenderFactory_GdiPlus::CreateRenderContext()
{
	return new RenderContext_GdiPlus();
}

} // namespace ui

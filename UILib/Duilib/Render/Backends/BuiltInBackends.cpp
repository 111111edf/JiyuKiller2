// Backend composition root.
//
// This is backend layer code: it is the only place that knows the concrete
// backends. Generic UI code goes through RenderBackendRegistry and never names
// a backend.

#include "StdAfx.h"

#include "Render/RenderBackend.h"
#include "Render/D3D11/D3D11Device.h"
#include "Render/D3D11/D3D11Factory.h"
#include "Render/GDI+/Factory.h"

namespace ui
{

namespace
{

// TEMPORARY: force the GDI+ backend for every window, bypassing D3D11.
// Set back to false to restore the normal D3D11-first backend selection.
constexpr bool kForceGdiPlusBackend = false;

RenderOptions g_options;
IRenderFactory* g_override = nullptr;

std::unique_ptr<IRenderFactory> g_d3dFactory;
bool g_d3dProbed = false;
bool g_d3dUsable = false;

std::unique_ptr<IRenderFactory> g_gdiFactory;
bool g_gdiProbed = false;
bool g_gdiUsable = false;

IRenderFactory* GetD3DFactory()
{
	if (!g_d3dFactory)
		g_d3dFactory = std::make_unique<RenderFactory_D3D11>();
	if (!g_d3dProbed)
	{
		g_d3dProbed = true;
		g_d3dUsable = g_d3dFactory->Probe();
	}
	return g_d3dUsable ? g_d3dFactory.get() : nullptr;
}

IRenderFactory* GetGdiFactory()
{
	if (!g_gdiFactory)
		g_gdiFactory = std::make_unique<RenderFactory_GdiPlus>();
	if (!g_gdiProbed)
	{
		g_gdiProbed = true;
		g_gdiUsable = g_gdiFactory->Probe();
	}
	return g_gdiUsable ? g_gdiFactory.get() : nullptr;
}

} // namespace

void RenderBackendRegistry::SetOptions(const RenderOptions& options)
{
	g_options = options;
}

const RenderOptions& RenderBackendRegistry::GetOptions()
{
	return g_options;
}

void RenderBackendRegistry::SetFactoryOverride(IRenderFactory* factory)
{
	g_override = factory;
}

IRenderFactory* RenderBackendRegistry::GetDefaultFactory()
{
	if (g_override)
		return g_override;

	if (kForceGdiPlusBackend)
		return GetGdiFactory();

	if (IRenderFactory* factory = GetD3DFactory())
		return factory;

	// Falling back to the GDI+ backend is only allowed while layered windows are
	// enabled; with layering disabled the render path must not use GDI at all.
	if (g_options.enableLayeredWindows)
		return GetGdiFactory();

	return nullptr;
}

IRenderFactory* RenderBackendRegistry::GetFactoryForWindow(bool layered)
{
	if (g_override)
		return g_override;

	if (kForceGdiPlusBackend)
		return GetGdiFactory();

	if (!layered)
		return GetDefaultFactory();

	if (!g_options.enableLayeredWindows)
		return nullptr;

	// Prefer the GPU backend when it can present per-pixel alpha (Windows 8+
	// DirectComposition); otherwise fall back to the backend that presents
	// through the legacy layered-window API.
	if (IRenderFactory* d3d = GetD3DFactory())
	{
		if (d3d->GetLayeredWindowMode() != LayeredWindowMode::None)
			return d3d;
	}

	return GetGdiFactory();
}

void RenderBackendRegistry::Shutdown()
{
	g_override = nullptr;
	g_gdiFactory.reset();
	g_gdiProbed = false;
	g_gdiUsable = false;

	// Device resources must be released after every D3D11 context is gone.
	D3D11Device::Instance().Shutdown();
	g_d3dFactory.reset();
	g_d3dProbed = false;
	g_d3dUsable = false;
}

} // namespace ui

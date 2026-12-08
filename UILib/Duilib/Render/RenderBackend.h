#ifndef UI_RENDER_RENDERBACKEND_H_
#define UI_RENDER_RENDERBACKEND_H_

#pragma once

namespace ui
{

/**
 * Process wide rendering options. Set before GlobalManager::Startup().
 */
struct UILIB_API RenderOptions
{
	/**
	 * When true, windows that request per-pixel alpha are presented with a
	 * layered window. When false such windows are created as ordinary windows
	 * and the render path is not allowed to fall back to a GDI presentation.
	 */
	bool enableLayeredWindows = true;
};

/**
 * Backend neutral entry point.
 *
 * The concrete backends are assembled by the backend layer
 * (Render/Backends/BuiltInBackends.cpp); the UI layer only asks this registry
 * for a factory, so no backend name leaks into generic code.
 */
class UILIB_API RenderBackendRegistry
{
public:
	static void SetOptions(const RenderOptions& options);
	static const RenderOptions& GetOptions();

	/**
	 * Factory used for contexts that are not attached to a window and for the
	 * default (non layered) window path. NULL when no usable backend exists.
	 */
	static IRenderFactory* GetDefaultFactory();

	/**
	 * Factory for a window that must (or must not) present per-pixel alpha.
	 * Returns NULL when a layered window was requested but layering is
	 * disabled or no backend can present it.
	 */
	static IRenderFactory* GetFactoryForWindow(bool layered);

	/**
	 * Replaces the default factory. Used by tools/tests that need to pin a
	 * concrete backend; the registry does not take ownership and the override
	 * must stay alive until Shutdown().
	 */
	static void SetFactoryOverride(IRenderFactory* factory);

	/** Releases the cached factories. Render contexts must be destroyed first. */
	static void Shutdown();
};

} // namespace ui

#endif // UI_RENDER_RENDERBACKEND_H_

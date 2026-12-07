#include "StdAfx.h"

#include <d3d11_1.h>

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

#include "Render/D3D11/D3D11Context.h"
#include "Render/D3D11/D3D11Device.h"
#include "Render/D3D11/D3D11Text.h"
#include "Render/D3D11/D3D11Path.h"
#include "Render/D3D11/D3D11Pen.h"
#include "Render/D3D11/D3D11Brush.h"
#include "Render/D3D11/D3D11Geometry.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace ui
{

namespace
{

constexpr int kMaxClipShapes = 8;
constexpr float kFarPointDistance = 100000.0f;
constexpr size_t kMaxImageCacheEntries = 256;

// GPU render targets are allocated in steps instead of tracking the window size
// one pixel at a time. An interactive resize delivers a WM_SIZE per pixel, and
// recreating every surface (content + MSAA + depth + staging) that often stalls
// the GPU and spikes video memory; on Windows 7 that pressure reaches DWM,
// which shares the adapter and cannot budget it the way WDDM 1.2+ does.
constexpr int kSurfaceGranularity = 256;
// Keep a larger surface while the window only shrinks moderately, so dragging a
// window smaller does not recreate surfaces per pixel either.
constexpr int kSurfaceShrinkRatio = 2;
// D3D11 2D texture limit for the feature levels this backend creates devices
// with; a larger target cannot be allocated at all.
constexpr int kMaxTargetSize = 16384;

int SurfaceCapacity(int size)
{
	if (size <= 0)
		return kSurfaceGranularity;
	if (size >= kMaxTargetSize)
		return kMaxTargetSize;
	return (size + kSurfaceGranularity - 1) / kSurfaceGranularity * kSurfaceGranularity;
}

// MSAA resolve and the larger clears cost bandwidth proportional to the target
// area, and an 8x target is eight times the pixels of a 1x one. Scaling the
// quality with the window keeps very large windows responsive on older GPUs
// without touching the common small-window case.
UINT MaxSampleCountForArea(int width, int height)
{
	const long long pixels = static_cast<long long>(width) * static_cast<long long>(height);
	if (pixels <= 1920LL * 1200)
		return 8;
	if (pixels <= 2560LL * 1600)
		return 4;
	if (pixels <= 3840LL * 2160)
		return 2;
	return 1;
}

struct Vertex
{
	float x = 0.0f;
	float y = 0.0f;
	float u = 0.0f;
	float v = 0.0f;
};

struct ClipShape
{
	UiRect bounds;
	float centerX = 0.0f;
	float centerY = 0.0f;
	float halfWidth = 0.0f;
	float halfHeight = 0.0f;
	float radiusX = 0.0f;
	float radiusY = 0.0f;
	bool round = false;
};

struct ClipState
{
	std::vector<ClipShape> shapes;
	UiRect bounds;
	bool hasClip = false;
};

UiRect IntersectRect(const UiRect& a, const UiRect& b)
{
	UiRect result;
	result.left = std::max(a.left, b.left);
	result.top = std::max(a.top, b.top);
	result.right = std::min(a.right, b.right);
	result.bottom = std::min(a.bottom, b.bottom);
	return result;
}

bool IsRectEmpty(const UiRect& rc)
{
	return rc.right <= rc.left || rc.bottom <= rc.top;
}

void UnpackColor(DWORD color, float out[4])
{
	out[0] = static_cast<float>((color >> 16) & 0xFF) / 255.0f;
	out[1] = static_cast<float>((color >> 8) & 0xFF) / 255.0f;
	out[2] = static_cast<float>(color & 0xFF) / 255.0f;
	out[3] = static_cast<float>((color >> 24) & 0xFF) / 255.0f;
}

std::vector<Vertex> BuildQuadVertices(const UiRect& rc, float u0, float v0, float u1, float v1)
{
	return {
		{ static_cast<float>(rc.left),  static_cast<float>(rc.top),    u0, v0 },
		{ static_cast<float>(rc.right), static_cast<float>(rc.top),    u1, v0 },
		{ static_cast<float>(rc.right), static_cast<float>(rc.bottom), u1, v1 },
		{ static_cast<float>(rc.left),  static_cast<float>(rc.top),    u0, v0 },
		{ static_cast<float>(rc.right), static_cast<float>(rc.bottom), u1, v1 },
		{ static_cast<float>(rc.left),  static_cast<float>(rc.bottom), u0, v1 },
	};
}

std::vector<Vertex> BuildTriangleVertices(const std::vector<d3d11::Vec2>& triangles)
{
	std::vector<Vertex> vertices;
	vertices.reserve(triangles.size());
	for (const d3d11::Vec2& point : triangles)
		vertices.push_back(Vertex{ point.x, point.y, 0.0f, 0.0f });
	return vertices;
}

} // namespace

struct RenderContext_D3D11::Impl
{
	struct SavedState
	{
		ClipState clip;
		std::vector<ClipState> clipStack;
		CPoint windowOrg;
		bool transparent = false;
		int dc = 0;
	};

	struct ImageEntry
	{
		ID3D11Texture2D* texture = nullptr;
		ID3D11ShaderResourceView* view = nullptr;
		int width = 0;
		int height = 0;
		void* bits = nullptr;
		bool alpha = false;
		unsigned long long lastUsed = 0;
	};

	HDC hdc = NULL;
	HBITMAP oldBitmap = NULL;
	GdiBitmap bitmap;

	// Logical target size (what the window and the DIB mirror use).
	int width = 0;
	int height = 0;
	// Allocated GPU surface size, always >= width/height and rounded up so a
	// resize reuses the existing surfaces whenever the new size fits.
	int surfaceWidth = 0;
	int surfaceHeight = 0;
	bool flipBitmap = true;

	bool d3dReady = false;
	UINT sampleCount = 1;
	// Interactive move/resize hint: while the user drags a window border the
	// targets are rebuilt without MSAA, then restored when the drag ends.
	bool interactiveResize = false;
	bool surfacesInteractive = false;

	ID3D11Texture2D* contentTexture = nullptr;
	ID3D11Texture2D* msaaTexture = nullptr;
	ID3D11Texture2D* depthTexture = nullptr;
	ID3D11Texture2D* stagingTexture = nullptr;
	ID3D11RenderTargetView* contentRtv = nullptr;
	ID3D11RenderTargetView* msaaRtv = nullptr;
	ID3D11ShaderResourceView* contentSrv = nullptr;
	ID3D11DepthStencilView* dsv = nullptr;

	// Direct GPU presentation: a DXGI swap chain for the host window replaces the
	// GPU -> DIB -> BitBlt/UpdateLayeredWindow path. Layered windows (and
	// Windows 7, which has no composition path that accepts a swap chain with
	// per-pixel alpha) keep the HDC present as a fallback.
	HWND hostWindow = nullptr;
	IDXGISwapChain* swapChain = nullptr;
	ID3D11Texture2D* backBufferTexture = nullptr;
		int swapWidth = 0;
	int swapHeight = 0;
	bool swapFlipModel = false;

	bool msaaSeeded = true;
	bool textureDirty = false;
	// DIB -> texture upload tracking. dibDirtyFull means "region unknown" (a
	// GetDC()/GetBits() handed the DIB out, the caller may write anywhere);
	// otherwise dibDirtyRect bounds the GDI writes (BitBlt/AlphaBlend/alpha fix).
	bool dibDirtyFull = false;
	UiRect dibDirtyRect;
	// Texture -> DIB readback tracking. frameRect is the area of the current
	// paint that may differ from the DIB; every draw is clipped to it by the
	// paint clip, so syncing it is enough. dibCoherent is true when the DIB
	// matches the texture (outside frameRect too).
	UiRect frameRect;
	bool dibCoherent = false;
	// Area that still has to be copied from the content texture into the MSAA
	// target (empty = the whole target).
	UiRect pendingSeedRect;
	bool transparent = false;

	CPoint windowOrg;

	ClipState clip;
	std::vector<ClipState> clipStack;
	std::vector<SavedState> saveStack;

	ID3D11Buffer* vertexBuffer = nullptr;
	UINT vertexCapacity = 0;
	// Input layout/topology/vertex shader/rasterizer never change between draws;
	// set them once per target lifetime instead of on every quad.
	bool pipelineStateSet = false;
	unsigned int pipelineStateSerial = 0;

	std::unordered_map<HBITMAP, ImageEntry> imageCache;
	unsigned long long imageTick = 0;
	unsigned int imageGeneration = 0;

	ID3D11Texture2D* shadowTextureA = nullptr;
	ID3D11Texture2D* shadowTextureB = nullptr;
	ID3D11RenderTargetView* shadowRtvA = nullptr;
	ID3D11RenderTargetView* shadowRtvB = nullptr;
	ID3D11ShaderResourceView* shadowSrvA = nullptr;
	ID3D11ShaderResourceView* shadowSrvB = nullptr;
	int shadowCapacityWidth = 0;
	int shadowCapacityHeight = 0;
	// Content of shadowTextureA is valid for this key; the ring + blur passes are
	// skipped while it matches (see DrawBoxShadowInternal).
	bool shadowCacheValid = false;
	int shadowCacheWidth = 0;
	int shadowCacheHeight = 0;
	int shadowCacheRoundX = 0;
	int shadowCacheRoundY = 0;
	int shadowCacheBlurRadius = 0;
	int shadowCacheBlurSize = 0;
	DWORD shadowCacheColor = 0;
	bool shadowCacheExclude = false;

	Impl();
	~Impl();

	bool Resize(int newWidth, int newHeight, bool flip);
	void Clear(const UiRect& rcDirty);
	void ReleaseD3D();
	void ReleaseImageCache();
	bool CreateD3D();
	bool CreateSurfaces(UINT samples, int capacityWidth, int capacityHeight);
	bool ClearTargets(const UiRect& rcDirty = UiRect());
	void SyncToDib();
	void UploadDibToTexture();
	void SeedMsaa();

	// Direct GPU present (see the swap chain fields above).
	bool PresentToWindow();
	bool EnsureSwapChain();
	bool AcquireBackBuffer();
	void ReleaseBackBufferView();
	void ReleaseSwapChain();
	bool DrawCachedContent(const UiRect& dst, Impl* source, const UiRect& src, BYTE alpha);

	/** True when the DIB may differ from the content texture (GDI wrote to it). */
	bool DibMayBeModified() const { return dibDirtyFull || !dibDirtyRect.IsRectEmpty(); }
	/** Records a GDI write of the given destination rect (union). Rect is in device coords. */
	void MarkDibModified(const UiRect& rc);
	/**
	 * Records a GDI write whose rect is in logical (window origin) coordinates.
	 * GDI draws happen on a DC whose window origin is windowOrg, so the touched
	 * DIB pixels are shifted by -windowOrg; the upload copies dibDirtyRect in
	 * device coordinates, hence the shift has to be applied here.
	 */
	void MarkDibModifiedLogical(const UiRect& rc);
	/** Records a GDI write of unknown extent: the next upload covers everything. */
	void MarkDibModifiedFull();
	/** Records that the texture changed in rc and must be copied back to the DIB. */
	void MarkSyncPending(const UiRect& rc, bool startFrame);
	/** Clamps rc to the logical target area; returns false when nothing remains. */
	bool ClampToTarget(UiRect& rc) const;
	bool BeginDraw();
	void ApplyFrameConstants();
	void ApplyOffscreenFrameConstants(int targetWidth, int targetHeight);
	bool ApplyViewportAndScissor();
	void SetTarget(ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* depthView,
		int targetWidth, int targetHeight, bool fullScissor);
	void RestoreMainTarget();
	ID3D11RenderTargetView* MainRtv() const;

	bool EnsureVertexCapacity(UINT count);
	bool SubmitVertices(const std::vector<Vertex>& vertices, ID3D11PixelShader* pixelShader,
		ID3D11ShaderResourceView* srv, ID3D11SamplerState* sampler,
		const D3D11DrawConstants& drawConstants, ID3D11BlendState* blend,
		ID3D11DepthStencilState* depthStencil, UINT stencilRef);

	void DrawSolidTriangles(const std::vector<d3d11::Vec2>& triangles, DWORD color, BYTE fade);
	void FillTriangleSoup(const std::vector<d3d11::Vec2>& triangles, DWORD color, BYTE fade);
	void StrokeContours(const std::vector<d3d11::Contour>& contours, float strokeWidth,
		IPen::LineCap startCap, IPen::LineCap endCap, IPen::LineCap dashCap,
		IPen::LineJoin join, IPen::DashStyle dash, DWORD color, BYTE fade);
	void FillPathStencil(const std::vector<d3d11::Contour>& contours, bool winding,
		DWORD color, BYTE fade, ID3D11ShaderResourceView* texture, int textureWidth, int textureHeight);

	bool GetImageTexture(HBITMAP hBitmap, bool alphaChannel,
		ID3D11ShaderResourceView** view, int& imageWidth, int& imageHeight);
	void DrawImagePiece(const UiRect& dest, const UiRect& source,
		int imageWidth, int imageHeight, ID3D11ShaderResourceView* view, float opacity);

	void SetClipShape(const UiRect& rc, bool round, int roundWidth, int roundHeight,
		bool push, bool applyToHdc);
	void SaveState();
	void RestoreState();

	D3D11DrawConstants MakeDrawConstants(DWORD color, BYTE fade) const;

	bool EnsureShadowSurfaces(int targetWidth, int targetHeight);
	void ReleaseShadowSurfaces();
	void DrawBoxShadowInternal(const UiRect& rc, const CSize& roundSize, const CPoint& offset,
		int blurRadius, int blurSize, int spreadSize, DWORD color, bool exclude);
};

RenderContext_D3D11::Impl::Impl()
{
	hdc = ::CreateCompatibleDC(NULL);
	imageGeneration = GlobalManager::GetResourceGeneration();
}

RenderContext_D3D11::Impl::~Impl()
{
	ReleaseSwapChain();
	ReleaseD3D();
	ReleaseImageCache();

	if (oldBitmap && hdc)
	{
		::SelectObject(hdc, oldBitmap);
		oldBitmap = NULL;
	}

	if (hdc)
	{
		::DeleteDC(hdc);
		hdc = NULL;
	}
}

ID3D11RenderTargetView* RenderContext_D3D11::Impl::MainRtv() const
{
	return sampleCount > 1 ? msaaRtv : contentRtv;
}

void RenderContext_D3D11::Impl::ReleaseImageCache()
{
	for (auto& item : imageCache)
	{
		if (item.second.view)
			item.second.view->Release();
		if (item.second.texture)
			item.second.texture->Release();
	}
	imageCache.clear();
	imageTick = 0;
}

void RenderContext_D3D11::Impl::ReleaseShadowSurfaces()
{
	auto release = [](auto*& pointer) {
		if (pointer)
		{
			pointer->Release();
			pointer = nullptr;
		}
	};
	release(shadowSrvA);
	release(shadowSrvB);
	release(shadowRtvA);
	release(shadowRtvB);
	release(shadowTextureA);
	release(shadowTextureB);
	shadowCapacityWidth = 0;
	shadowCapacityHeight = 0;
	shadowCacheValid = false;
}

void RenderContext_D3D11::Impl::ReleaseD3D()
{
	auto release = [](auto*& pointer) {
		if (pointer)
		{
			pointer->Release();
			pointer = nullptr;
		}
	};

	// The immediate context keeps a reference to every view that is still bound,
	// and D3D11 defers object destruction while such a reference exists. Without
	// unbinding first, releasing the surfaces during a resize would keep the
	// previous (possibly MSAA) surface set resident while the next one is
	// allocated, doubling video memory use exactly when DWM needs it.
	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (context)
	{
		context->ClearState();
		// ClearState is device-wide: every other context's cached pipeline state
		// (input layout, shaders, rasterizer) is unbound now. Tell them so the
		// next draw re-applies it instead of drawing nothing.
		D3D11Device::Instance().InvalidateDeviceState();
	}

	ReleaseShadowSurfaces();
	release(dsv);
	release(contentSrv);
	release(msaaRtv);
	release(contentRtv);
	release(stagingTexture);
	release(depthTexture);
	release(msaaTexture);
	release(contentTexture);
	release(vertexBuffer);
	vertexCapacity = 0;
	// ClearState() above unbound everything, so the next draw has to restore the
	// input layout/shader/rasterizer state instead of relying on the cache.
	pipelineStateSet = false;
	d3dReady = false;
	sampleCount = 1;
	surfacesInteractive = false;
	surfaceWidth = 0;
	surfaceHeight = 0;

	// Process the deferred destruction now so the video memory is actually
	// returned before the caller allocates the replacement surfaces.
	if (context)
		context->Flush();
}

bool RenderContext_D3D11::Impl::CreateD3D()
{
	D3D11Device& device = D3D11Device::Instance();
	if (!device.Initialize())
		return false;

	ID3D11Device* d3dDevice = device.Device();
	if (!d3dDevice)
		return false;

	// An interactive resize changes the window size one pixel at a time. Reuse
	// the current surfaces as long as the requested size still fits and they are
	// not more than twice the capacity the new size would need (so a shrink only
	// rebuilds them when it saves real memory, not on every small step).
	const int capacityWidth = SurfaceCapacity(width);
	const int capacityHeight = SurfaceCapacity(height);
	if (d3dReady && surfacesInteractive == interactiveResize &&
		surfaceWidth >= width && surfaceHeight >= height &&
		surfaceWidth <= capacityWidth * kSurfaceShrinkRatio &&
		surfaceHeight <= capacityHeight * kSurfaceShrinkRatio)
	{
		return true;
	}

	ReleaseD3D();

	// Prefer the device's highest MSAA level, but fall back for this target when
	// the allocation is rejected (video memory limits, depth format support
	// differences) instead of leaving the window without a render target. Failing
	// the whole context here used to black out the window until its size changed
	// again, because Resize kept returning "unchanged" for the broken size.
	// While the user drags the window there is no MSAA at all: the resolve and
	// the larger clears are pure latency on a resize that is already busy.
	UINT candidates[4] = { 0, 0, 0, 0 };
	UINT candidateCount = 0;
	if (!interactiveResize)
	{
		// Quality is also capped by the target area (see MaxSampleCountForArea).
		const UINT areaCap = MaxSampleCountForArea(width, height);
		for (UINT samples = (std::min)(device.SampleCount(), areaCap); samples > 1; samples /= 2)
			candidates[candidateCount++] = samples;
	}
	candidates[candidateCount++] = 1;

	for (UINT index = 0; index < candidateCount; ++index)
	{
		if (CreateSurfaces(candidates[index], capacityWidth, capacityHeight))
		{
			surfacesInteractive = interactiveResize;
			return true;
		}
		ReleaseD3D();
	}

	return false;
}

bool RenderContext_D3D11::Impl::CreateSurfaces(UINT samples, int capacityWidth, int capacityHeight)
{
	ID3D11Device* d3dDevice = D3D11Device::Instance().Device();
	if (!d3dDevice || capacityWidth <= 0 || capacityHeight <= 0)
		return false;
	// D3D11 rejects anything larger than the 2D texture limit; fail cleanly
	// instead of handing an out-of-range size (or an overflowed one) to the
	// runtime.
	if (capacityWidth > kMaxTargetSize || capacityHeight > kMaxTargetSize)
		return false;
	if (samples == 0)
		samples = 1;

	D3D11_TEXTURE2D_DESC description{};
	description.Width = static_cast<UINT>(capacityWidth);
	description.Height = static_cast<UINT>(capacityHeight);
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	description.SampleDesc.Count = samples;
	description.SampleDesc.Quality = 0;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

	HRESULT result = E_FAIL;

	if (samples > 1)
	{
		D3D11_TEXTURE2D_DESC msaaDescription = description;
		msaaDescription.BindFlags = D3D11_BIND_RENDER_TARGET;
		result = d3dDevice->CreateTexture2D(&msaaDescription, nullptr, &msaaTexture);
		if (FAILED(result))
			return false;

		result = d3dDevice->CreateRenderTargetView(msaaTexture, nullptr, &msaaRtv);
		if (FAILED(result))
			return false;

		D3D11_TEXTURE2D_DESC contentDescription = description;
		contentDescription.SampleDesc.Count = 1;
		result = d3dDevice->CreateTexture2D(&contentDescription, nullptr, &contentTexture);
		if (FAILED(result))
			return false;
	}
	else
	{
		result = d3dDevice->CreateTexture2D(&description, nullptr, &contentTexture);
		if (FAILED(result))
			return false;
	}

	result = d3dDevice->CreateRenderTargetView(contentTexture, nullptr, &contentRtv);
	if (FAILED(result))
		return false;

	D3D11_SHADER_RESOURCE_VIEW_DESC viewDescription{};
	viewDescription.Format = description.Format;
	viewDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	viewDescription.Texture2D.MipLevels = 1;
	result = d3dDevice->CreateShaderResourceView(contentTexture, &viewDescription, &contentSrv);
	if (FAILED(result))
		return false;

	D3D11_TEXTURE2D_DESC depthDescription{};
	depthDescription.Width = static_cast<UINT>(capacityWidth);
	depthDescription.Height = static_cast<UINT>(capacityHeight);
	depthDescription.MipLevels = 1;
	depthDescription.ArraySize = 1;
	depthDescription.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depthDescription.SampleDesc.Count = samples;
	depthDescription.Usage = D3D11_USAGE_DEFAULT;
	depthDescription.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	result = d3dDevice->CreateTexture2D(&depthDescription, nullptr, &depthTexture);
	if (FAILED(result))
		return false;

	result = d3dDevice->CreateDepthStencilView(depthTexture, nullptr, &dsv);
	if (FAILED(result))
		return false;

	// The CPU readable staging copy is created lazily in SyncToDib(): with the
	// swap chain present path nothing reads the frame back, so allocating a
	// window sized staging texture per context would only cost video memory.
	d3dReady = true;
	sampleCount = samples;
	surfaceWidth = capacityWidth;
	surfaceHeight = capacityHeight;
	msaaSeeded = true;
	textureDirty = false;
	return true;
}

bool RenderContext_D3D11::Impl::AcquireBackBuffer()
{
	if (!swapChain)
		return false;

	// Flip-model chains rotate their buffers on every Present: the texture behind
	// index 0 is only the current back buffer for the frame that follows. Holding
	// the first one and writing into it later writes the front buffer, and Present
	// then shows the previous frame - which is exactly the text/caret flicker.
	if (backBufferTexture)
	{
		backBufferTexture->Release();
		backBufferTexture = nullptr;
	}

	if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D),
		reinterpret_cast<void**>(&backBufferTexture))) || !backBufferTexture)
	{
		backBufferTexture = nullptr;
		return false;
	}
	return true;
}

void RenderContext_D3D11::Impl::ReleaseBackBufferView()
{
	if (backBufferTexture)
	{
		backBufferTexture->Release();
		backBufferTexture = nullptr;
	}
}

void RenderContext_D3D11::Impl::ReleaseSwapChain()
{
	ReleaseBackBufferView();
	if (swapChain)
	{
		swapChain->Release();
		swapChain = nullptr;
	}
	swapWidth = 0;
	swapHeight = 0;
	swapFlipModel = false;
}

bool RenderContext_D3D11::Impl::EnsureSwapChain()
{
	if (!hostWindow || !::IsWindow(hostWindow))
		return false;

	// A layered window is composited with per-pixel alpha via UpdateLayeredWindow;
	// a swap chain cannot be attached to it (Windows 7 has no composition path
	// that accepts one either), so the HDC path stays responsible.
	if (::GetWindowLongPtrW(hostWindow, GWL_EXSTYLE) & WS_EX_LAYERED)
		return false;

	if (swapChain)
	{
		if (swapWidth == width && swapHeight == height)
			return true;

		ReleaseBackBufferView();
		if (SUCCEEDED(swapChain->ResizeBuffers(0, static_cast<UINT>(width),
			static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, 0)))
		{
			swapWidth = width;
			swapHeight = height;
			if (AcquireBackBuffer())
				return true;
		}
		ReleaseSwapChain();
	}

	ID3D11Device* d3dDevice = D3D11Device::Instance().Device();
	if (!d3dDevice)
		return false;

	IDXGIDevice* dxgiDevice = nullptr;
	if (FAILED(d3dDevice->QueryInterface(__uuidof(IDXGIDevice),
		reinterpret_cast<void**>(&dxgiDevice))) || !dxgiDevice)
		return false;

	IDXGIAdapter* adapter = nullptr;
	IDXGIFactory* factory = nullptr;
	const bool factoryReady =
		SUCCEEDED(dxgiDevice->GetAdapter(&adapter)) && adapter != nullptr &&
		SUCCEEDED(adapter->GetParent(__uuidof(IDXGIFactory),
			reinterpret_cast<void**>(&factory))) && factory != nullptr;
	if (adapter)
		adapter->Release();
	dxgiDevice->Release();
	if (!factoryReady)
		return false;

	IDXGISwapChain* chain = nullptr;
	bool flipModel = false;

	// DUILIB_D3D11_LEGACY_SWAP=1 forces the Windows 7 style (bitblt model) swap
	// chain, so that path can be exercised on a newer system.
	bool allowFlipModel = true;
	wchar_t legacyValue[8] = {};
	if (::GetEnvironmentVariableW(L"DUILIB_D3D11_LEGACY_SWAP", legacyValue,
		_countof(legacyValue)) > 0 && legacyValue[0] == L'1')
	{
		allowFlipModel = false;
	}

	// Windows 8 and later: flip model, which presents without the GDI redirection
	// surface (better for DWM, especially on Windows 7-era drivers this path is
	// simply not taken).
	IDXGIFactory2* factory2 = nullptr;
	if (allowFlipModel && SUCCEEDED(factory->QueryInterface(__uuidof(IDXGIFactory2),
		reinterpret_cast<void**>(&factory2))) && factory2)
	{
		DXGI_SWAP_CHAIN_DESC1 description1{};
		description1.Width = static_cast<UINT>(width);
		description1.Height = static_cast<UINT>(height);
		description1.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		description1.SampleDesc.Count = 1;
		description1.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		description1.BufferCount = 2;
		description1.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
		description1.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
		description1.Scaling = DXGI_SCALING_STRETCH;

		IDXGISwapChain1* chain1 = nullptr;
		const HRESULT result = factory2->CreateSwapChainForHwnd(d3dDevice, hostWindow,
			&description1, nullptr, nullptr, &chain1);
		factory2->Release();
		if (SUCCEEDED(result) && chain1)
		{
			chain = chain1;
			flipModel = true;
		}
	}

	if (!chain)
	{
		// Windows 7 path: legacy bitblt swap chain, still presented by the GPU
		// instead of a GDI BitBlt.
		DXGI_SWAP_CHAIN_DESC description{};
		description.BufferDesc.Width = static_cast<UINT>(width);
		description.BufferDesc.Height = static_cast<UINT>(height);
		description.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		description.SampleDesc.Count = 1;
		description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		description.BufferCount = 2;
		description.OutputWindow = hostWindow;
		description.Windowed = TRUE;
		description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
		description.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
		if (FAILED(factory->CreateSwapChain(d3dDevice, &description, &chain)))
			chain = nullptr;
		flipModel = false;
	}
	factory->Release();

	if (!chain)
		return false;

	swapChain = chain;
	swapFlipModel = flipModel;
	swapWidth = width;
	swapHeight = height;
	if (!AcquireBackBuffer())
	{
		ReleaseSwapChain();
		return false;
	}
	return true;
}

bool RenderContext_D3D11::Impl::PresentToWindow()
{
	if (!hostWindow || !d3dReady || width <= 0 || height <= 0)
		return false;

	if (!EnsureSwapChain())
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context || !contentTexture)
		return false;

	// Controls that draw through GDI (the windowless RichEdit does) write into the
	// DIB after the last D3D draw. That content has to reach the texture before it
	// is copied to the back buffer, otherwise the presented frame misses it (the
	// text/caret alternates between visible and gone). The MSAA target must be
	// seeded from the uploaded content as well, or the resolve below would
	// overwrite it with the pre-upload frame.
	if (DibMayBeModified())
	{
		UploadDibToTexture();
		if (!msaaSeeded)
			SeedMsaa();
	}

	// Re-acquire the current back buffer every frame (flip-model chains rotate it
	// on Present).
	if (!AcquireBackBuffer())
		return false;

	// The back buffer has no MSAA: resolve the multisampled target into the
	// content texture, then copy the logical area into the back buffer. The
	// content texture is capacity sized, the back buffer is exactly the window.
	if (sampleCount > 1 && msaaTexture)
		context->ResolveSubresource(contentTexture, 0, msaaTexture, 0,
			DXGI_FORMAT_B8G8R8A8_UNORM);

	const D3D11_BOX box = { 0, 0, 0, static_cast<UINT>(width),
		static_cast<UINT>(height), 1 };
	context->CopySubresourceRegion(backBufferTexture, 0, 0, 0, 0, contentTexture, 0, &box);

	const HRESULT result = swapChain->Present(0, 0);
	if (result == DXGI_STATUS_OCCLUDED)
		return true;
	if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET)
	{
		// Let the next frame rebuild from scratch instead of presenting to a
		// broken chain.
		ReleaseSwapChain();
		return false;
	}
	return SUCCEEDED(result);
}

bool RenderContext_D3D11::Impl::DrawCachedContent(const UiRect& dst, Impl* source,
	const UiRect& src, BYTE alpha)
{
	if (!source || !source->d3dReady || !source->contentSrv || src.IsRectEmpty())
		return false;

	// The cached control may have drawn through GDI (CEF/RichEdit children blit
	// into its DC) after its last D3D draw; fold that into the source texture (and
	// reseed its MSAA target) before sampling it. SeedMsaa leaves the context on
	// the source target, BeginDraw() below restores ours.
	if (source->DibMayBeModified())
	{
		source->UploadDibToTexture();
		if (!source->msaaSeeded)
			source->SeedMsaa();
	}

	// The source is rendered offscreen with MSAA; resolve it so the shader reads
	// the finished frame (the resolve is cheap and only needed while sampling).
	if (source->sampleCount > 1 && source->msaaTexture && source->contentTexture)
	{
		ID3D11DeviceContext* resolveContext = D3D11Device::Instance().Context();
		if (!resolveContext)
			return false;
		resolveContext->ResolveSubresource(source->contentTexture, 0, source->msaaTexture, 0,
			DXGI_FORMAT_B8G8R8A8_UNORM);
	}

	if (!BeginDraw())
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return false;

	// Map the logical source rect into the capacity sized texture.
	float uMax = 1.0f;
	float vMax = 1.0f;
	D3D11_TEXTURE2D_DESC description{};
	if (source->contentTexture)
	{
		source->contentTexture->GetDesc(&description);
		if (description.Width > 0)
			uMax = static_cast<float>(source->width) / static_cast<float>(description.Width);
		if (description.Height > 0)
			vMax = static_cast<float>(source->height) / static_cast<float>(description.Height);
	}
	const float sourceWidth = static_cast<float>((std::max)(source->width, 1));
	const float sourceHeight = static_cast<float>((std::max)(source->height, 1));
	const float u0 = static_cast<float>(src.left) / sourceWidth * uMax;
	const float v0 = static_cast<float>(src.top) / sourceHeight * vMax;
	const float u1 = static_cast<float>(src.right) / sourceWidth * uMax;
	const float v1 = static_cast<float>(src.bottom) / sourceHeight * vMax;

	std::vector<Vertex> quad = BuildQuadVertices(dst, u0, v0, u1, v1);
	D3D11DrawConstants draw{};
	draw.color[0] = draw.color[1] = draw.color[2] = draw.color[3] = 1.0f;
	draw.opacity = static_cast<float>(alpha) / 255.0f;

	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	if (SubmitVertices(quad, pipeline.psTexture, source->contentSrv, pipeline.samplerClamp,
		draw, pipeline.blendPremultiplied, pipeline.depthDisabled, 0))
	{
		textureDirty = true;
		return true;
	}
	return false;
}

bool RenderContext_D3D11::Impl::Resize(int newWidth, int newHeight, bool flip)
{
	if (newWidth <= 0)
		newWidth = 1;
	if (newHeight <= 0)
		newHeight = 1;
	// The targets cannot exceed the D3D11 2D texture limit. Clamping keeps the
	// context usable (the last corner of an absurdly large window is simply not
	// rendered) instead of failing every allocation and going black.
	if (newWidth > kMaxTargetSize)
		newWidth = kMaxTargetSize;
	if (newHeight > kMaxTargetSize)
		newHeight = kMaxTargetSize;

	const bool sameBitmap = bitmap.GetWidth() == newWidth && bitmap.GetHeight() == newHeight &&
		flipBitmap == flip && width > 0 && height > 0;

	// Unchanged size with working surfaces: Window::Paint keeps its dirty rect.
	if (sameBitmap && d3dReady && surfacesInteractive == interactiveResize)
		return false;

	// A previous surface creation may have failed (for example when the window
	// grew past the video memory limit). Retrying it here is what recovers such
	// a window, so "same size" must not short-circuit the surface setup.
	if (!sameBitmap)
	{
		// The DIB mirror is allocated in the same 256px steps as the GPU
		// targets, so an interactive resize only copies the new logical rect
		// into the existing allocation instead of re-creating (and zeroing) a
		// multi-megabyte DIB on every step.
		const int capacityWidth = SurfaceCapacity(newWidth);
		const int capacityHeight = SurfaceCapacity(newHeight);
		const bool reuseBitmap = bitmap.GetStride() > 0 && bitmap.GetFlip() == flip &&
			bitmap.GetStride() >= newWidth && bitmap.GetCapacityHeight() >= newHeight &&
			bitmap.GetStride() <= capacityWidth * kSurfaceShrinkRatio &&
			bitmap.GetCapacityHeight() <= capacityHeight * kSurfaceShrinkRatio;

		if (!reuseBitmap)
		{
			if (oldBitmap && hdc)
			{
				::SelectObject(hdc, oldBitmap);
				oldBitmap = NULL;
			}

			ReleaseD3D();

			width = newWidth;
			height = newHeight;
			flipBitmap = flip;

			if (!bitmap.Init(hdc, width, height, flip, capacityWidth, capacityHeight))
			{
				width = 0;
				height = 0;
				return false;
			}

			oldBitmap = static_cast<HBITMAP>(::SelectObject(hdc, bitmap.GetBitmap()));
		}
		else
		{
			width = newWidth;
			height = newHeight;
			if (!bitmap.SetLogicalSize(width, height))
			{
				// Should not happen (the reuse test guarantees it fits); fall back
				// to a full allocation rather than leaving an inconsistent size.
				if (oldBitmap && hdc)
				{
					::SelectObject(hdc, oldBitmap);
					oldBitmap = NULL;
				}
				ReleaseD3D();
				if (!bitmap.Init(hdc, width, height, flip, capacityWidth, capacityHeight))
				{
					width = 0;
					height = 0;
					return false;
				}
				oldBitmap = static_cast<HBITMAP>(::SelectObject(hdc, bitmap.GetBitmap()));
			}
		}

		bitmap.Clear(UiRect(0, 0, width, height));

		clip = ClipState();
		clip.bounds = UiRect(0, 0, width, height);
		clipStack.clear();
		saveStack.clear();
		windowOrg = CPoint(0, 0);
		if (hdc)
		{
			::SetWindowOrgEx(hdc, 0, 0, nullptr);
			::SelectClipRgn(hdc, nullptr);
		}
	}

	// Reuses the current GPU surfaces whenever the new size fits them, so an
	// interactive resize does not destroy and recreate them for every WM_SIZE.
	CreateD3D();
	if (!d3dReady)
		ReleaseD3D();

	msaaSeeded = true;
	textureDirty = false;
	dibDirtyFull = false;
	dibDirtyRect = UiRect();
	pendingSeedRect = UiRect();
	// The targets are re-created empty: the whole logical area has to be copied
	// back to the DIB before the next present.
	frameRect = UiRect(0, 0, width, height);
	dibCoherent = false;

	if (d3dReady)
		ClearTargets();

	return true;
}

bool RenderContext_D3D11::Impl::ClearTargets(const UiRect& rcDirty)
{
	if (!d3dReady)
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return false;

	const float clearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	const bool fullClear = rcDirty.IsRectEmpty() ||
		(rcDirty.left <= 0 && rcDirty.top <= 0 && rcDirty.right >= width && rcDirty.bottom >= height);

	bool partialCleared = true;
	if (fullClear)
	{
		if (contentRtv)
			context->ClearRenderTargetView(contentRtv, clearColor);
		if (msaaRtv)
			context->ClearRenderTargetView(msaaRtv, clearColor);
	}
	else
	{
		UiRect rc = rcDirty;
		rc.left = (std::max)(static_cast<int>(rc.left), 0);
		rc.top = (std::max)(static_cast<int>(rc.top), 0);
		rc.right = (std::min)(static_cast<int>(rc.right), width);
		rc.bottom = (std::min)(static_cast<int>(rc.bottom), height);
		if (rc.right <= rc.left || rc.bottom <= rc.top)
			return true;

		ID3D11DeviceContext1* context1 = nullptr;
		if (SUCCEEDED(context->QueryInterface(__uuidof(ID3D11DeviceContext1),
			reinterpret_cast<void**>(&context1))) && context1)
		{
			D3D11_RECT rect = { rc.left, rc.top, rc.right, rc.bottom };
			if (contentRtv)
				context1->ClearView(contentRtv, clearColor, &rect, 1);
			if (msaaRtv)
				context1->ClearView(msaaRtv, clearColor, &rect, 1);
			context1->Release();
		}
		else
		{
			// Very old runtimes: ClearRenderTargetView has no rectangle form.
			// Window::Paint checks SupportsPartialClear() and falls back to a
			// full repaint when this path is needed.
			if (contentRtv)
				context->ClearRenderTargetView(contentRtv, clearColor);
			if (msaaRtv)
				context->ClearRenderTargetView(msaaRtv, clearColor);
			partialCleared = false;
		}
	}

	if (dsv)
		context->ClearDepthStencilView(dsv, D3D11_CLEAR_STENCIL, 1.0f, 0);

	// The cleared area of the content target has to be copied back to the DIB
	// before it is presented. When the DIB was coherent before this clear a new
	// paint begins and the area replaces the previous one instead of growing.
	if (fullClear)
	{
		MarkSyncPending(UiRect(0, 0, width, height), dibCoherent);
	}
	else
	{
		UiRect cleared = rcDirty;
		if (ClampToTarget(cleared))
			MarkSyncPending(cleared, dibCoherent);
	}
	return partialCleared;
}

bool RenderContext_D3D11::Impl::ClampToTarget(UiRect& rc) const
{
	rc.left = (std::max)(static_cast<int>(rc.left), 0);
	rc.top = (std::max)(static_cast<int>(rc.top), 0);
	rc.right = (std::min)(static_cast<int>(rc.right), width);
	rc.bottom = (std::min)(static_cast<int>(rc.bottom), height);
	return rc.right > rc.left && rc.bottom > rc.top;
}

void RenderContext_D3D11::Impl::MarkDibModifiedFull()
{
	dibDirtyFull = true;
	dibDirtyRect = UiRect();
}

void RenderContext_D3D11::Impl::MarkDibModified(const UiRect& rc)
{
	if (dibDirtyFull)
		return;
	if (rc.IsRectEmpty())
	{
		MarkDibModifiedFull();
		return;
	}
	if (dibDirtyRect.IsRectEmpty())
		dibDirtyRect = rc;
	else
		dibDirtyRect.Union(rc);
}

void RenderContext_D3D11::Impl::MarkDibModifiedLogical(const UiRect& rc)
{
	if (dibDirtyFull)
		return;
	if (rc.IsRectEmpty())
	{
		MarkDibModifiedFull();
		return;
	}
	// 逻辑坐标 -> 设备坐标：GDI 绘制时 DC 的窗口原点是 windowOrg。
	// 滚动容器（ScrollableBox::PaintChild）会平移窗口原点，漏掉这一步会把
	// 未画过的区域标记成已修改，上传后纹理上出现黑块/残影。
	UiRect device = rc;
	device.Offset(-windowOrg.x, -windowOrg.y);
	MarkDibModified(device);
}

void RenderContext_D3D11::Impl::MarkSyncPending(const UiRect& rc, bool startFrame)
{
	if (rc.IsRectEmpty() ||
		(rc.left <= 0 && rc.top <= 0 && rc.right >= width && rc.bottom >= height))
	{
		frameRect = UiRect(0, 0, width, height);
	}
	else if (startFrame || frameRect.IsRectEmpty())
	{
		frameRect = rc;
	}
	else
	{
		frameRect.Union(rc);
	}
	dibCoherent = false;
}

void RenderContext_D3D11::Impl::Clear(const UiRect& rcDirty)
{
	const bool fullClear = rcDirty.IsRectEmpty() ||
		(rcDirty.left <= 0 && rcDirty.top <= 0 && rcDirty.right >= width && rcDirty.bottom >= height);
	// Draws from before this clear may still sit in the texture outside the
	// cleared area; the clear itself makes both surfaces agree inside it, so only
	// pre-existing unsynced content has to be copied back by the next sync.
	const bool hadUnsyncedContent = !dibCoherent;

	// The DIB mirror is only touched when GDI actually wrote into it. With the
	// swap chain present path nothing reads it back, and the next sync refreshes
	// the painted area, so clearing the CPU mirror every frame would be a pure
	// copy of the texture that was just cleared on the GPU.
	if (bitmap.GetBits() && DibMayBeModified())
	{
		if (DibMayBeModified())
		{
			// GDI writes inside the area about to be cleared need no upload: the
			// clear overwrites both surfaces. Writes outside it must reach the
			// texture first. This is the normal layered paint pattern, where only
			// the alpha of the dirty rect was touched before the clear.
			bool insideClear = fullClear;
			if (!insideClear && !dibDirtyFull && !dibDirtyRect.IsRectEmpty())
			{
				insideClear = dibDirtyRect.left >= rcDirty.left && dibDirtyRect.top >= rcDirty.top &&
					dibDirtyRect.right <= rcDirty.right && dibDirtyRect.bottom <= rcDirty.bottom;
			}

			if (!insideClear)
			{
				UploadDibToTexture();
			}
			else
			{
				dibDirtyFull = false;
				dibDirtyRect = UiRect();
			}
		}

		bitmap.Clear(rcDirty);
	}

	const bool wasSeeded = msaaSeeded;
	const bool partialCleared = ClearTargets(rcDirty);
	if (rcDirty.IsRectEmpty())
	{
		msaaSeeded = true;
	}
	else
	{
		// Outside the dirty rectangle both targets still hold the old frame, so
		// suppressing the full MSAA reseed is valid only when they were seeded
		// and the runtime really cleared a sub-rect.
		msaaSeeded = sampleCount <= 1 || (wasSeeded && partialCleared);
	}
	textureDirty = hadUnsyncedContent;
	dibDirtyFull = false;
	dibDirtyRect = UiRect();
}

void RenderContext_D3D11::Impl::SyncToDib()
{
	if (!d3dReady || width <= 0 || height <= 0)
		return;

	if (!textureDirty)
	{
		// Nothing changed since the last sync, so the DIB already matches the
		// texture. Marking it coherent lets the next Clear() start a new frame
		// rect instead of unioning it with the previous ones - otherwise a run of
		// GDI-only frames (cached/alpha controls) grows the rect until every
		// later sync copies the whole window again.
		dibCoherent = true;
		return;
	}

	BYTE* destination = bitmap.GetBits();
	if (!destination)
		return;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return;

	// The staging copy is created on demand (the swap chain present path never
	// reads the frame back). It is re-created when the window grew.
	if (stagingTexture)
	{
		D3D11_TEXTURE2D_DESC stagingDescription{};
		stagingTexture->GetDesc(&stagingDescription);
		if (stagingDescription.Width < static_cast<UINT>(width) ||
			stagingDescription.Height < static_cast<UINT>(height))
		{
			stagingTexture->Release();
			stagingTexture = nullptr;
		}
	}
	if (!stagingTexture)
	{
		ID3D11Device* device = D3D11Device::Instance().Device();
		if (!device)
			return;

		D3D11_TEXTURE2D_DESC stagingDescription{};
		stagingDescription.Width = static_cast<UINT>(width);
		stagingDescription.Height = static_cast<UINT>(height);
		stagingDescription.MipLevels = 1;
		stagingDescription.ArraySize = 1;
		stagingDescription.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		stagingDescription.SampleDesc.Count = 1;
		stagingDescription.Usage = D3D11_USAGE_STAGING;
		stagingDescription.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (FAILED(device->CreateTexture2D(&stagingDescription, nullptr, &stagingTexture)) ||
			!stagingTexture)
		{
			stagingTexture = nullptr;
			return;
		}
	}

	// Only the area of the current paint may differ from the DIB; every draw is
	// clipped to it by the paint clip. A partial repaint therefore copies only
	// its dirty rect instead of the whole window.
	UiRect area = frameRect;
	if (!ClampToTarget(area))
		area = UiRect(0, 0, width, height);

	// The content texture may still be bound as a shader resource from the last
	// draw; unbind it before resolving/copying from it.
	ID3D11ShaderResourceView* nullView = nullptr;
	context->PSSetShaderResources(0, 1, &nullView);

	if (sampleCount > 1 && msaaTexture && contentTexture)
		context->ResolveSubresource(contentTexture, 0, msaaTexture, 0, DXGI_FORMAT_B8G8R8A8_UNORM);

	const D3D11_BOX box = { static_cast<UINT>(area.left), static_cast<UINT>(area.top), 0,
		static_cast<UINT>(area.right), static_cast<UINT>(area.bottom), 1 };
	context->CopySubresourceRegion(stagingTexture, 0, area.left, area.top, 0,
		contentTexture, 0, &box);

	D3D11_MAPPED_SUBRESOURCE mapped{};
	if (SUCCEEDED(context->Map(stagingTexture, 0, D3D11_MAP_READ, 0, &mapped)))
	{
		const BYTE* source = static_cast<const BYTE*>(mapped.pData);
		const int rowBytes = (area.right - area.left) * 4;
		const int destinationPitch = bitmap.GetStride() * 4;
		// Guard against a driver reporting a pitch smaller than one row; copying
		// then would read past the mapped surface.
		if (source != nullptr && mapped.RowPitch >= static_cast<UINT>(area.right * 4))
		{
			for (int y = area.top; y < area.bottom; ++y)
			{
				const int destinationY = flipBitmap ? y : (height - 1 - y);
				std::memcpy(destination + static_cast<size_t>(destinationY) * destinationPitch +
					static_cast<size_t>(area.left) * 4,
					source + static_cast<size_t>(y) * mapped.RowPitch + static_cast<size_t>(area.left) * 4,
					rowBytes);
			}
		}
		context->Unmap(stagingTexture, 0);
	}

	textureDirty = false;
	dibCoherent = true;
}

void RenderContext_D3D11::Impl::UploadDibToTexture()
{
	if (!d3dReady || !contentTexture)
		return;

	BYTE* source = bitmap.GetBits();
	if (!source || width <= 0 || height <= 0)
		return;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return;

	// Only the area GDI actually wrote has to be copied back; an unknown extent
	// (GetDC/GetBits handed the DIB out) falls back to the whole target.
	UiRect area = dibDirtyFull ? UiRect(0, 0, width, height) : dibDirtyRect;
	if (!ClampToTarget(area))
		area = UiRect(0, 0, width, height);

	ID3D11ShaderResourceView* nullView = nullptr;
	context->PSSetShaderResources(0, 1, &nullView);
	// UpdateSubresource must not target a resource that is still bound for output.
	context->OMSetRenderTargets(0, nullptr, nullptr);

	const int sourceStride = bitmap.GetStride() * 4;
	const int rowBytes = (area.right - area.left) * 4;
	const int rows = area.bottom - area.top;
	const D3D11_BOX box = { static_cast<UINT>(area.left), static_cast<UINT>(area.top), 0,
		static_cast<UINT>(area.right), static_cast<UINT>(area.bottom), 1 };
	if (flipBitmap)
	{
		const BYTE* first = source + static_cast<size_t>(area.top) * sourceStride +
			static_cast<size_t>(area.left) * 4;
		context->UpdateSubresource(contentTexture, 0, &box, first,
			static_cast<UINT>(sourceStride), static_cast<UINT>(sourceStride) * static_cast<UINT>(rows));
	}
	else
	{
		std::vector<BYTE> flipped(static_cast<size_t>(rowBytes) * rows);
		for (int y = area.top; y < area.bottom; ++y)
		{
			const int sourceY = height - 1 - y;
			std::memcpy(flipped.data() + static_cast<size_t>(y - area.top) * rowBytes,
				source + static_cast<size_t>(sourceY) * sourceStride + static_cast<size_t>(area.left) * 4,
				rowBytes);
		}
		context->UpdateSubresource(contentTexture, 0, &box, flipped.data(),
			static_cast<UINT>(rowBytes), static_cast<UINT>(rowBytes) * static_cast<UINT>(rows));
	}

	textureDirty = true;
	// The MSAA target now differs from the content texture in this box only; the
	// reseed can be restricted to it instead of a full-screen pass.
	pendingSeedRect = area;
	msaaSeeded = sampleCount <= 1;
	dibDirtyFull = false;
	dibDirtyRect = UiRect();
}

void RenderContext_D3D11::Impl::SeedMsaa()
{
	const UiRect requestedSeed = pendingSeedRect;
	pendingSeedRect = UiRect();

	if (sampleCount <= 1 || !msaaRtv)
	{
		msaaSeeded = true;
		return;
	}

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context || !contentSrv)
		return;

	UiRect seed = requestedSeed;
	const bool fullSeed = !ClampToTarget(seed);

	SetTarget(msaaRtv, dsv, width, height, true);
	if (fullSeed)
	{
		const float clearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		context->ClearRenderTargetView(msaaRtv, clearColor);
	}
	else
	{
		// Only this box of the content texture changed (a GDI interop upload);
		// the rest of the MSAA target is still valid, so restrict the copy pass
		// to the box instead of clearing and re-copying the whole target.
		D3D11_RECT scissor = { seed.left, seed.top, seed.right, seed.bottom };
		context->RSSetScissorRects(1, &scissor);
	}

	ApplyOffscreenFrameConstants(width, height);

	D3D11DrawConstants draw{};
	draw.color[0] = draw.color[1] = draw.color[2] = draw.color[3] = 1.0f;
	draw.opacity = 1.0f;

	// The content texture is allocated at the rounded-up surface capacity
	// (for example 768x512 for a 592x419 target). Sampling it with UV 0..1 would
	// copy the whole capacity texture, including the unused right/bottom area, and
	// shrink the logical frame by width/capacity on every MSAA re-seed. That shrink
	// accumulates until the UI appears as a small copy in the top-left corner.
	float uMax = 1.0f;
	float vMax = 1.0f;
	if (contentTexture)
	{
		D3D11_TEXTURE2D_DESC desc{};
		contentTexture->GetDesc(&desc);
		if (desc.Width > 0)
			uMax = static_cast<float>(width) / static_cast<float>(desc.Width);
		if (desc.Height > 0)
			vMax = static_cast<float>(height) / static_cast<float>(desc.Height);
	}

	std::vector<Vertex> quad = BuildQuadVertices(UiRect(0, 0, width, height),
		0.0f, 0.0f, uMax, vMax);
	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	SubmitVertices(quad, pipeline.psCopy, contentSrv, pipeline.samplerClamp, draw,
		pipeline.blendDisabled, pipeline.depthDisabled, 0);

	msaaSeeded = true;
}

void RenderContext_D3D11::Impl::ApplyFrameConstants()
{
	D3D11FrameConstants constants{};
	constants.originX = -static_cast<float>(windowOrg.x);
	constants.originY = -static_cast<float>(windowOrg.y);
	constants.targetWidth = static_cast<float>(width);
	constants.targetHeight = static_cast<float>(height);

	const size_t count = std::min<size_t>(clip.shapes.size(), kMaxClipShapes);
	constants.clipCount = static_cast<UINT>(count);
	for (size_t i = 0; i < count; ++i)
	{
		const ClipShape& shape = clip.shapes[i];
		constants.clipGeometry[i].center[0] = shape.centerX;
		constants.clipGeometry[i].center[1] = shape.centerY;
		constants.clipGeometry[i].half[0] = shape.halfWidth;
		constants.clipGeometry[i].half[1] = shape.halfHeight;
		constants.clipRadius[i].radius[0] = shape.radiusX;
		constants.clipRadius[i].radius[1] = shape.radiusY;
		constants.clipRadius[i].round = shape.round ? 1.0f : 0.0f;
	}

	D3D11Device::Instance().SetFrameConstants(constants);
}

void RenderContext_D3D11::Impl::ApplyOffscreenFrameConstants(int targetWidth, int targetHeight)
{
	D3D11FrameConstants constants{};
	constants.originX = 0.0f;
	constants.originY = 0.0f;
	constants.targetWidth = static_cast<float>(targetWidth);
	constants.targetHeight = static_cast<float>(targetHeight);
	constants.clipCount = 0;
	D3D11Device::Instance().SetFrameConstants(constants);
}

bool RenderContext_D3D11::Impl::ApplyViewportAndScissor()
{
	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return false;

	D3D11_VIEWPORT viewport{};
	viewport.Width = static_cast<float>(width);
	viewport.Height = static_cast<float>(height);
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	context->RSSetViewports(1, &viewport);

	UiRect bounds = clip.hasClip ? clip.bounds : UiRect(0, 0, width, height);
	int left = bounds.left;
	int top = bounds.top;
	int right = bounds.right;
	int bottom = bounds.bottom;

	left = std::max(0, left - 1);
	top = std::max(0, top - 1);
	right = std::min(width, right + 1);
	bottom = std::min(height, bottom + 1);

	if (right <= left || bottom <= top)
	{
		D3D11_RECT empty{ 0, 0, 0, 0 };
		context->RSSetScissorRects(1, &empty);
		return false;
	}

	D3D11_RECT scissor{ left, top, right, bottom };
	context->RSSetScissorRects(1, &scissor);
	return true;
}

void RenderContext_D3D11::Impl::SetTarget(ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* depthView,
	int targetWidth, int targetHeight, bool fullScissor)
{
	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return;

	ID3D11ShaderResourceView* nullView = nullptr;
	context->PSSetShaderResources(0, 1, &nullView);

	if (rtv)
		context->OMSetRenderTargets(1, &rtv, depthView);
	else
		context->OMSetRenderTargets(0, nullptr, nullptr);

	D3D11_VIEWPORT viewport{};
	viewport.Width = static_cast<float>(targetWidth);
	viewport.Height = static_cast<float>(targetHeight);
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	context->RSSetViewports(1, &viewport);

	if (fullScissor)
	{
		D3D11_RECT scissor{ 0, 0, targetWidth, targetHeight };
		context->RSSetScissorRects(1, &scissor);
	}
}

void RenderContext_D3D11::Impl::RestoreMainTarget()
{
	SetTarget(MainRtv(), dsv, width, height, false);
	ApplyFrameConstants();
	ApplyViewportAndScissor();
}

bool RenderContext_D3D11::Impl::BeginDraw()
{
	if (!d3dReady || width <= 0 || height <= 0)
		return false;

	if (DibMayBeModified())
		UploadDibToTexture();

	if (!msaaSeeded)
		SeedMsaa();

	// The target is about to change; the DIB is no longer fully in sync with it.
	dibCoherent = false;

	SetTarget(MainRtv(), dsv, width, height, false);
	ApplyFrameConstants();
	return ApplyViewportAndScissor();
}

D3D11DrawConstants RenderContext_D3D11::Impl::MakeDrawConstants(DWORD color, BYTE fade) const
{
	D3D11DrawConstants constants{};
	UnpackColor(color, constants.color);
	constants.opacity = static_cast<float>(fade) / 255.0f;
	return constants;
}

bool RenderContext_D3D11::Impl::EnsureVertexCapacity(UINT count)
{
	if (vertexBuffer && vertexCapacity >= count)
		return true;

	ID3D11Device* device = D3D11Device::Instance().Device();
	if (!device)
		return false;

	// A vertex buffer is limited to 128 MB and the size math must not overflow.
	const UINT maxVertices = 128u * 1024u * 1024u / sizeof(Vertex);
	if (count > maxVertices)
		return false;

	if (vertexBuffer)
	{
		vertexBuffer->Release();
		vertexBuffer = nullptr;
	}

	vertexCapacity = std::max<UINT>(count, 4096);
	D3D11_BUFFER_DESC description{};
	description.ByteWidth = vertexCapacity * sizeof(Vertex);
	description.Usage = D3D11_USAGE_DYNAMIC;
	description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

	if (FAILED(device->CreateBuffer(&description, nullptr, &vertexBuffer)))
	{
		vertexBuffer = nullptr;
		vertexCapacity = 0;
		return false;
	}

	return true;
}

bool RenderContext_D3D11::Impl::SubmitVertices(const std::vector<Vertex>& vertices,
	ID3D11PixelShader* pixelShader, ID3D11ShaderResourceView* srv, ID3D11SamplerState* sampler,
	const D3D11DrawConstants& drawConstants, ID3D11BlendState* blend,
	ID3D11DepthStencilState* depthStencil, UINT stencilRef)
{
	if (vertices.empty() || !pixelShader)
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	if (!context || !pipeline.vsMain || !pipeline.inputLayout)
		return false;

	if (!EnsureVertexCapacity(static_cast<UINT>(vertices.size())))
		return false;

	D3D11_MAPPED_SUBRESOURCE mapped{};
	if (FAILED(context->Map(vertexBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
		return false;

	std::memcpy(mapped.pData, vertices.data(), vertices.size() * sizeof(Vertex));
	context->Unmap(vertexBuffer, 0);

	D3D11Device::Instance().SetDrawConstants(drawConstants);

	UINT stride = sizeof(Vertex);
	UINT offset = 0;
	// The cached state lives in the shared immediate context: another context's
	// ClearState() (a combo popup closing, a cache context being destroyed)
	// unbinds it, so re-apply whenever the device state serial changed.
	const unsigned int stateSerial = D3D11Device::Instance().StateSerial();
	if (!pipelineStateSet || pipelineStateSerial != stateSerial)
	{
		context->IASetInputLayout(pipeline.inputLayout);
		context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		context->VSSetShader(pipeline.vsMain, nullptr, 0);
		context->RSSetState(pipeline.rasterizer);
		pipelineStateSet = true;
		pipelineStateSerial = stateSerial;
	}
	// The vertex buffer identity changes when it grows, so bind it every draw.
	context->IASetVertexBuffers(0, 1, &vertexBuffer, &stride, &offset);

	context->PSSetShader(pixelShader, nullptr, 0);

	ID3D11ShaderResourceView* views[1] = { srv };
	context->PSSetShaderResources(0, 1, views);
	context->PSSetSamplers(0, 1, &sampler);

	context->OMSetBlendState(blend ? blend : pipeline.blendPremultiplied, nullptr, 0xFFFFFFFF);
	context->OMSetDepthStencilState(depthStencil ? depthStencil : pipeline.depthDisabled, stencilRef);

	context->Draw(static_cast<UINT>(vertices.size()), 0);
	return true;
}

void RenderContext_D3D11::Impl::DrawSolidTriangles(const std::vector<d3d11::Vec2>& triangles,
	DWORD color, BYTE fade)
{
	if (triangles.empty())
		return;

	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	std::vector<Vertex> vertices = BuildTriangleVertices(triangles);
	if (SubmitVertices(vertices, pipeline.psSolid, nullptr, pipeline.samplerClamp,
		MakeDrawConstants(color, fade), pipeline.blendPremultiplied, pipeline.depthDisabled, 0))
	{
		textureDirty = true;
	}
}

void RenderContext_D3D11::Impl::FillTriangleSoup(const std::vector<d3d11::Vec2>& triangles,
	DWORD color, BYTE fade)
{
	if (triangles.empty() || !BeginDraw())
		return;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	if (!context || !dsv)
		return;

	context->ClearDepthStencilView(dsv, D3D11_CLEAR_STENCIL, 1.0f, 0);

	std::vector<Vertex> vertices = BuildTriangleVertices(triangles);
	D3D11DrawConstants markColor{};
	markColor.color[0] = markColor.color[1] = markColor.color[2] = markColor.color[3] = 1.0f;
	markColor.opacity = 1.0f;

	SubmitVertices(vertices, pipeline.psSolid, nullptr, pipeline.samplerClamp, markColor,
		pipeline.blendNoColor, pipeline.stencilMarkIncr, 0);

	d3d11::Vec2 minimum(triangles[0].x, triangles[0].y);
	d3d11::Vec2 maximum = minimum;
	for (const d3d11::Vec2& point : triangles)
	{
		minimum.x = std::min(minimum.x, point.x);
		minimum.y = std::min(minimum.y, point.y);
		maximum.x = std::max(maximum.x, point.x);
		maximum.y = std::max(maximum.y, point.y);
	}

	UiRect cover;
	cover.left = static_cast<LONG>(std::floor(minimum.x)) - 1;
	cover.top = static_cast<LONG>(std::floor(minimum.y)) - 1;
	cover.right = static_cast<LONG>(std::ceil(maximum.x)) + 1;
	cover.bottom = static_cast<LONG>(std::ceil(maximum.y)) + 1;

	std::vector<Vertex> coverVertices = BuildQuadVertices(cover, 0.0f, 0.0f, 0.0f, 0.0f);
	if (SubmitVertices(coverVertices, pipeline.psSolid, nullptr, pipeline.samplerClamp,
		MakeDrawConstants(color, fade), pipeline.blendPremultiplied,
		pipeline.stencilCoverNonZero, 0))
	{
		textureDirty = true;
	}
}

void RenderContext_D3D11::Impl::StrokeContours(const std::vector<d3d11::Contour>& contours,
	float strokeWidth, IPen::LineCap startCap, IPen::LineCap endCap, IPen::LineCap dashCap,
	IPen::LineJoin join, IPen::DashStyle dash, DWORD color, BYTE fade)
{
	if (contours.empty() || strokeWidth <= 0.0f)
		return;

	std::vector<d3d11::Vec2> triangles;
	d3d11::BuildStrokeTriangles(contours, strokeWidth, startCap, endCap, dashCap, join, dash, triangles);
	FillTriangleSoup(triangles, color, fade);
}

void RenderContext_D3D11::Impl::FillPathStencil(const std::vector<d3d11::Contour>& contours,
	bool winding, DWORD color, BYTE fade, ID3D11ShaderResourceView* texture,
	int textureWidth, int textureHeight)
{
	if (contours.empty() || !BeginDraw())
		return;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	if (!context || !dsv)
		return;

	std::vector<d3d11::Vec2> edges;
	d3d11::BuildPathEdges(contours, edges);
	if (edges.empty())
		return;

	UiRect bounds;
	if (!d3d11::ComputeBounds(contours, bounds))
		return;

	context->ClearDepthStencilView(dsv, D3D11_CLEAR_STENCIL, 1.0f, 0);

	const d3d11::Vec2 farPoint(bounds.left - kFarPointDistance, bounds.top - kFarPointDistance);

	D3D11DrawConstants markColor{};
	markColor.color[0] = markColor.color[1] = markColor.color[2] = markColor.color[3] = 1.0f;
	markColor.opacity = 1.0f;

	if (!winding)
	{
		std::vector<Vertex> vertices;
		vertices.reserve(edges.size() / 2 * 3);
		for (size_t i = 0; i + 1 < edges.size(); i += 2)
		{
			vertices.push_back(Vertex{ edges[i].x, edges[i].y, 0.0f, 0.0f });
			vertices.push_back(Vertex{ edges[i + 1].x, edges[i + 1].y, 0.0f, 0.0f });
			vertices.push_back(Vertex{ farPoint.x, farPoint.y, 0.0f, 0.0f });
		}

		SubmitVertices(vertices, pipeline.psSolid, nullptr, pipeline.samplerClamp, markColor,
			pipeline.blendNoColor, pipeline.stencilMarkInvert, 0);
	}
	else
	{
		std::vector<Vertex> incrementVertices;
		std::vector<Vertex> decrementVertices;
		incrementVertices.reserve(edges.size() / 2 * 3);
		decrementVertices.reserve(edges.size() / 2 * 3);

		for (size_t i = 0; i + 1 < edges.size(); i += 2)
		{
			const d3d11::Vec2& a = edges[i];
			const d3d11::Vec2& b = edges[i + 1];
			float orientation = d3d11::Cross(b - a, farPoint - a);
			std::vector<Vertex>& target = orientation >= 0.0f ? incrementVertices : decrementVertices;
			target.push_back(Vertex{ a.x, a.y, 0.0f, 0.0f });
			target.push_back(Vertex{ b.x, b.y, 0.0f, 0.0f });
			target.push_back(Vertex{ farPoint.x, farPoint.y, 0.0f, 0.0f });
		}

		if (!incrementVertices.empty())
		{
			SubmitVertices(incrementVertices, pipeline.psSolid, nullptr, pipeline.samplerClamp,
				markColor, pipeline.blendNoColor, pipeline.stencilMarkIncr, 0);
		}
		if (!decrementVertices.empty())
		{
			SubmitVertices(decrementVertices, pipeline.psSolid, nullptr, pipeline.samplerClamp,
				markColor, pipeline.blendNoColor, pipeline.stencilMarkDecr, 0);
		}
	}

	UiRect cover = bounds;
	cover.left -= 1;
	cover.top -= 1;
	cover.right += 1;
	cover.bottom += 1;

	if (texture && textureWidth > 0 && textureHeight > 0)
	{
		float u0 = static_cast<float>(cover.left) / textureWidth;
		float v0 = static_cast<float>(cover.top) / textureHeight;
		float u1 = static_cast<float>(cover.right) / textureWidth;
		float v1 = static_cast<float>(cover.bottom) / textureHeight;
		std::vector<Vertex> vertices = BuildQuadVertices(cover, u0, v0, u1, v1);
		SubmitVertices(vertices, pipeline.psTexture, texture, pipeline.samplerWrap,
			MakeDrawConstants(0xFFFFFFFF, 255), pipeline.blendPremultiplied,
			winding ? pipeline.stencilCoverNonZero : pipeline.stencilCoverEvenOdd, 0);
	}
	else
	{
		std::vector<Vertex> vertices = BuildQuadVertices(cover, 0.0f, 0.0f, 0.0f, 0.0f);
		SubmitVertices(vertices, pipeline.psSolid, nullptr, pipeline.samplerClamp,
			MakeDrawConstants(color, fade), pipeline.blendPremultiplied,
			winding ? pipeline.stencilCoverNonZero : pipeline.stencilCoverEvenOdd, 0);
	}

	textureDirty = true;
}

bool RenderContext_D3D11::Impl::GetImageTexture(HBITMAP hBitmap, bool alphaChannel,
	ID3D11ShaderResourceView** view, int& imageWidth, int& imageHeight)
{
	*view = nullptr;
	imageWidth = 0;
	imageHeight = 0;
	if (!hBitmap || !d3dReady)
		return false;

	// Invalidate before lookup so a view returned below cannot be freed by a
	// later image-cache generation check in the same frame.
	unsigned int currentGeneration = GlobalManager::GetResourceGeneration();
	if (currentGeneration != imageGeneration)
	{
		ReleaseImageCache();
		imageGeneration = currentGeneration;
	}

	BITMAP bitmapInfo{};
	if (!::GetObject(hBitmap, sizeof(bitmapInfo), &bitmapInfo))
		return false;

	imageWidth = bitmapInfo.bmWidth;
	imageHeight = bitmapInfo.bmHeight;
	if (imageWidth <= 0 || imageHeight <= 0)
		return false;
	// A damaged or hostile HBITMAP can describe an enormous surface; refuse it
	// before the width*height*4 byte sizes below overflow or exhaust memory.
	if (static_cast<size_t>(imageWidth) * static_cast<size_t>(imageHeight) >
		static_cast<size_t>(64) * 1024 * 1024)
	{
		return false;
	}

	auto found = imageCache.find(hBitmap);
	if (found != imageCache.end())
	{
		ImageEntry& entry = found->second;
		if (entry.width == imageWidth && entry.height == imageHeight &&
			entry.bits == bitmapInfo.bmBits && entry.alpha == alphaChannel)
		{
			entry.lastUsed = ++imageTick;
			*view = entry.view;
			return true;
		}

		if (entry.view)
			entry.view->Release();
		if (entry.texture)
			entry.texture->Release();
		imageCache.erase(found);
	}

	// Normalize every HBITMAP through GetDIBits with a negative height. GDI+
	// returns bottom-up DIBs while SVG/GdiBitmap sections are top-down, and the
	// DIB header does not reliably preserve the sign, so this is the one path
	// that produces consistent top-down rows (and 32bpp BGRA) for both.
	std::vector<BYTE> converted;
	BITMAPINFO dibInfo{};
	dibInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	dibInfo.bmiHeader.biWidth = imageWidth;
	dibInfo.bmiHeader.biHeight = -imageHeight;
	dibInfo.bmiHeader.biPlanes = 1;
	dibInfo.bmiHeader.biBitCount = 32;
	dibInfo.bmiHeader.biCompression = BI_RGB;

	converted.resize(static_cast<size_t>(imageWidth) * imageHeight * 4);
	HDC screenDc = ::GetDC(NULL);
	int lines = ::GetDIBits(screenDc, hBitmap, 0, static_cast<UINT>(imageHeight),
		converted.data(), &dibInfo, DIB_RGB_COLORS);
	::ReleaseDC(NULL, screenDc);
	if (lines == 0)
		return false;

	const BYTE* pixels = converted.data();
	UINT sourcePitch = static_cast<UINT>(imageWidth) * 4;

	if (!alphaChannel)
	{
		// Make sure an opaque source is treated as fully opaque even when a
		// decoder left the alpha channel zero.
		converted.resize(static_cast<size_t>(imageWidth) * imageHeight * 4);
		for (int y = 0; y < imageHeight; ++y)
		{
			const BYTE* sourceRow = pixels + static_cast<size_t>(y) * sourcePitch;
			BYTE* destinationRow = converted.data() + static_cast<size_t>(y) * imageWidth * 4;
			std::memcpy(destinationRow, sourceRow, static_cast<size_t>(imageWidth) * 4);
			for (int x = 0; x < imageWidth; ++x)
				destinationRow[x * 4 + 3] = 255;
		}
		pixels = converted.data();
		sourcePitch = static_cast<UINT>(imageWidth) * 4;
	}

	D3D11_TEXTURE2D_DESC description{};
	description.Width = static_cast<UINT>(imageWidth);
	description.Height = static_cast<UINT>(imageHeight);
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

	D3D11_SUBRESOURCE_DATA initial{};
	initial.pSysMem = pixels;
	initial.SysMemPitch = sourcePitch;

	ID3D11Texture2D* texture = nullptr;
	ID3D11Device* device = D3D11Device::Instance().Device();
	if (!device || FAILED(device->CreateTexture2D(&description, &initial, &texture)))
		return false;

	D3D11_SHADER_RESOURCE_VIEW_DESC viewDescription{};
	viewDescription.Format = description.Format;
	viewDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	viewDescription.Texture2D.MipLevels = 1;

	ID3D11ShaderResourceView* textureView = nullptr;
	if (FAILED(device->CreateShaderResourceView(texture, &viewDescription, &textureView)))
	{
		texture->Release();
		return false;
	}

	if (imageCache.size() >= kMaxImageCacheEntries)
	{
		auto oldest = imageCache.begin();
		for (auto it = imageCache.begin(); it != imageCache.end(); ++it)
		{
			if (it->second.lastUsed < oldest->second.lastUsed)
				oldest = it;
		}
		if (oldest->second.view)
			oldest->second.view->Release();
		if (oldest->second.texture)
			oldest->second.texture->Release();
		imageCache.erase(oldest);
	}

	ImageEntry entry;
	entry.texture = texture;
	entry.view = textureView;
	entry.width = imageWidth;
	entry.height = imageHeight;
	entry.bits = bitmapInfo.bmBits;
	entry.alpha = alphaChannel;
	entry.lastUsed = ++imageTick;
	imageCache[hBitmap] = entry;

	*view = textureView;
	return true;
}

void RenderContext_D3D11::Impl::DrawImagePiece(const UiRect& dest, const UiRect& source,
	int imageWidth, int imageHeight, ID3D11ShaderResourceView* view, float opacity)
{
	if (IsRectEmpty(dest) || IsRectEmpty(source) || !view || imageWidth <= 0 || imageHeight <= 0)
		return;

	UiRect clamped = source;
	clamped.left = (std::max)(0, static_cast<int>(clamped.left));
	clamped.top = (std::max)(0, static_cast<int>(clamped.top));
	clamped.right = (std::min)(imageWidth, static_cast<int>(clamped.right));
	clamped.bottom = (std::min)(imageHeight, static_cast<int>(clamped.bottom));
	if (IsRectEmpty(clamped))
		return;

	float u0 = static_cast<float>(clamped.left) / imageWidth;
	float v0 = static_cast<float>(clamped.top) / imageHeight;
	float u1 = static_cast<float>(clamped.right) / imageWidth;
	float v1 = static_cast<float>(clamped.bottom) / imageHeight;

	std::vector<Vertex> vertices = BuildQuadVertices(dest, u0, v0, u1, v1);
	D3D11DrawConstants draw{};
	draw.color[0] = draw.color[1] = draw.color[2] = draw.color[3] = 1.0f;
	draw.opacity = opacity;
	SubmitVertices(vertices, D3D11Device::Instance().Pipeline().psTexture, view,
		D3D11Device::Instance().Pipeline().samplerClamp, draw,
		D3D11Device::Instance().Pipeline().blendPremultiplied,
		D3D11Device::Instance().Pipeline().depthDisabled, 0);
	textureDirty = true;
}

void RenderContext_D3D11::Impl::SetClipShape(const UiRect& rc, bool round,
	int roundWidth, int roundHeight, bool push, bool applyToHdc)
{
	if (push)
		clipStack.push_back(clip);

	// GDI/GDI+ clips are device space and do not move when the window origin
	// changes afterwards (Control::AlphaPaint and ScrollableBox both rely on
	// that). Store the shape in device space and compare SV_Position directly.
	UiRect device = rc;
	device.Offset(-windowOrg.x, -windowOrg.y);

	ClipShape shape;
	shape.bounds = device;
	shape.centerX = (device.left + device.right) * 0.5f;
	shape.centerY = (device.top + device.bottom) * 0.5f;
	shape.halfWidth = (device.right - device.left) * 0.5f;
	shape.halfHeight = (device.bottom - device.top) * 0.5f;
	shape.round = round && roundWidth > 0 && roundHeight > 0;
	shape.radiusX = shape.round ? roundWidth * 0.5f : 0.0f;
	shape.radiusY = shape.round ? roundHeight * 0.5f : 0.0f;

	if (clip.shapes.size() < kMaxClipShapes)
		clip.shapes.push_back(shape);

	UiRect newBounds = device;
	if (clip.hasClip)
		newBounds = IntersectRect(clip.bounds, newBounds);
	clip.bounds = newBounds;
	clip.hasClip = true;

	if (applyToHdc && hdc)
	{
		if (push)
			::SaveDC(hdc);

		if (shape.round)
		{
			HRGN region = ::CreateRoundRectRgn(device.left, device.top, device.right + 1,
				device.bottom + 1, roundWidth, roundHeight);
			if (region)
			{
				::ExtSelectClipRgn(hdc, region, RGN_AND);
				::DeleteObject(region);
			}
		}
		else
		{
			// A rectangle clip needs no region object. IntersectClipRect works in
			// logical coordinates while the clip is computed in device space, so
			// the logical rect (device + window origin) is passed; passing the
			// device rect directly shifted the clip whenever the window origin was
			// not zero (cache/alpha controls paint with the control position as
			// origin), which clipped their content away.
			::IntersectClipRect(hdc, rc.left, rc.top, rc.right, rc.bottom);
		}
	}
}

void RenderContext_D3D11::Impl::SaveState()
{
	SavedState state;
	state.clip = clip;
	state.clipStack = clipStack;
	state.windowOrg = windowOrg;
	state.transparent = transparent;
	if (hdc)
		state.dc = ::SaveDC(hdc);
	saveStack.push_back(state);
}

void RenderContext_D3D11::Impl::RestoreState()
{
	if (saveStack.empty())
		return;

	SavedState state = saveStack.back();
	saveStack.pop_back();
	clip = state.clip;
	clipStack = state.clipStack;
	windowOrg = state.windowOrg;
	transparent = state.transparent;
	if (hdc)
	{
		if (state.dc != 0)
			::RestoreDC(hdc, state.dc);
		::SetWindowOrgEx(hdc, windowOrg.x, windowOrg.y, nullptr);
	}
}

bool RenderContext_D3D11::Impl::EnsureShadowSurfaces(int targetWidth, int targetHeight)
{
	if (targetWidth <= 0 || targetHeight <= 0)
		return false;

	if (shadowTextureA && shadowTextureB &&
		shadowCapacityWidth >= targetWidth && shadowCapacityHeight >= targetHeight)
		return true;

	ReleaseShadowSurfaces();

	ID3D11Device* device = D3D11Device::Instance().Device();
	if (!device)
		return false;

	shadowCapacityWidth = std::max(targetWidth, 64);
	shadowCapacityHeight = std::max(targetHeight, 64);

	D3D11_TEXTURE2D_DESC description{};
	description.Width = static_cast<UINT>(shadowCapacityWidth);
	description.Height = static_cast<UINT>(shadowCapacityHeight);
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

	auto create = [&](ID3D11Texture2D** texture, ID3D11RenderTargetView** rtv,
		ID3D11ShaderResourceView** srv) -> bool {
		if (FAILED(device->CreateTexture2D(&description, nullptr, texture)))
			return false;
		if (FAILED(device->CreateRenderTargetView(*texture, nullptr, rtv)))
			return false;
		D3D11_SHADER_RESOURCE_VIEW_DESC viewDescription{};
		viewDescription.Format = description.Format;
		viewDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		viewDescription.Texture2D.MipLevels = 1;
		return SUCCEEDED(device->CreateShaderResourceView(*texture, &viewDescription, srv));
	};

	if (!create(&shadowTextureA, &shadowRtvA, &shadowSrvA) ||
		!create(&shadowTextureB, &shadowRtvB, &shadowSrvB))
	{
		ReleaseShadowSurfaces();
		return false;
	}

	return true;
}

void RenderContext_D3D11::Impl::DrawBoxShadowInternal(const UiRect& rc, const CSize& roundSize,
	const CPoint& offset, int blurRadius, int blurSize, int spreadSize, DWORD color, bool exclude)
{
	if (!BeginDraw() || width <= 0 || height <= 0)
		return;

	UiRect dest = rc;
	dest.Offset(offset.x, offset.y);
	dest.left -= blurSize;
	dest.top -= blurSize;
	dest.right += blurSize;
	dest.bottom += blurSize;

	if (IsRectEmpty(dest))
		return;

	int targetWidth = dest.GetWidth();
	int targetHeight = dest.GetHeight();
	if (!EnsureShadowSurfaces(targetWidth, targetHeight))
		return;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	if (!context)
		return;

	D3D11DrawConstants white{};
	white.color[0] = white.color[1] = white.color[2] = white.color[3] = 1.0f;
	white.opacity = 1.0f;

	// The shadow texture only depends on the target size, the corner radius, the
	// blur parameters and the color; the offset only moves the composite quad.
	// Regenerating ring + two blur passes on every frame for an unchanging shadow
	// is pure GPU work, so cache the blurred result until one of those changes.
	const bool cacheHit = shadowCacheValid &&
		shadowCacheWidth == targetWidth && shadowCacheHeight == targetHeight &&
		shadowCacheRoundX == roundSize.cx && shadowCacheRoundY == roundSize.cy &&
		shadowCacheBlurRadius == blurRadius && shadowCacheBlurSize == blurSize &&
		shadowCacheColor == color && shadowCacheExclude == exclude;

	if (!cacheHit)
	{
		D3D11PassConstants pass{};
		pass.a[0] = 0.0f;
		pass.a[1] = 0.0f;
		pass.a[2] = static_cast<float>(targetWidth);
		pass.a[3] = static_cast<float>(targetHeight);
		if (exclude)
		{
			pass.b[0] = static_cast<float>(blurSize);
			pass.b[1] = static_cast<float>(blurSize);
			pass.b[2] = static_cast<float>(targetWidth - blurSize);
			pass.b[3] = static_cast<float>(targetHeight - blurSize);
		}
		pass.c[0] = std::max(0.0f, roundSize.cx * 0.5f);
		pass.c[1] = std::max(0.0f, roundSize.cy * 0.5f);
		pass.c[2] = static_cast<float>(blurRadius);
		UnpackColor(color, pass.d);

		SetTarget(shadowRtvA, nullptr, targetWidth, targetHeight, true);
		const float clearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		context->ClearRenderTargetView(shadowRtvA, clearColor);
		ApplyOffscreenFrameConstants(targetWidth, targetHeight);
		D3D11Device::Instance().SetPassConstants(pass);

		std::vector<Vertex> fullscreen = BuildQuadVertices(
			UiRect(0, 0, targetWidth, targetHeight), 0.0f, 0.0f, 1.0f, 1.0f);
		SubmitVertices(fullscreen, pipeline.psShadowRing, nullptr, pipeline.samplerClamp, white,
			pipeline.blendDisabled, pipeline.depthDisabled, 0);

		if (blurRadius > 0)
		{
			pass.a[0] = static_cast<float>(blurRadius);
			pass.a[1] = 1.0f / static_cast<float>(shadowCapacityWidth);
			pass.a[2] = 1.0f / static_cast<float>(shadowCapacityHeight);
			pass.a[3] = 0.0f;

			SetTarget(shadowRtvB, nullptr, targetWidth, targetHeight, true);
			context->ClearRenderTargetView(shadowRtvB, clearColor);
			ApplyOffscreenFrameConstants(targetWidth, targetHeight);
			D3D11Device::Instance().SetPassConstants(pass);
			SubmitVertices(fullscreen, pipeline.psBlurH, shadowSrvA, pipeline.samplerClamp, white,
				pipeline.blendDisabled, pipeline.depthDisabled, 0);

			SetTarget(shadowRtvA, nullptr, targetWidth, targetHeight, true);
			ApplyOffscreenFrameConstants(targetWidth, targetHeight);
			D3D11Device::Instance().SetPassConstants(pass);
			SubmitVertices(fullscreen, pipeline.psBlurV, shadowSrvB, pipeline.samplerClamp, white,
				pipeline.blendDisabled, pipeline.depthDisabled, 0);
		}

		shadowCacheWidth = targetWidth;
		shadowCacheHeight = targetHeight;
		shadowCacheRoundX = roundSize.cx;
		shadowCacheRoundY = roundSize.cy;
		shadowCacheBlurRadius = blurRadius;
		shadowCacheBlurSize = blurSize;
		shadowCacheColor = color;
		shadowCacheExclude = exclude;
		shadowCacheValid = true;
	}

	RestoreMainTarget();

	float u1 = static_cast<float>(targetWidth) / static_cast<float>(shadowCapacityWidth);
	float v1 = static_cast<float>(targetHeight) / static_cast<float>(shadowCapacityHeight);
	std::vector<Vertex> composite = BuildQuadVertices(dest, 0.0f, 0.0f, u1, v1);
	SubmitVertices(composite, pipeline.psCopy, shadowSrvA, pipeline.samplerClamp, white,
		pipeline.blendPremultiplied, pipeline.depthDisabled, 0);
	textureDirty = true;
}

// ---------------------------------------------------------------------------
// Public context forwarding
// ---------------------------------------------------------------------------

RenderContext_D3D11::RenderContext_D3D11()
	: impl_(new Impl())
{
}

RenderContext_D3D11::~RenderContext_D3D11() = default;

HDC RenderContext_D3D11::GetDC()
{
	if (!impl_->hdc || impl_->bitmap.GetWidth() <= 0 || impl_->bitmap.GetHeight() <= 0)
		return NULL;

	impl_->SyncToDib();
	::SetWindowOrgEx(impl_->hdc, impl_->windowOrg.x, impl_->windowOrg.y, nullptr);
	// The caller may draw anywhere on the DC, so the whole DIB has to be
	// uploaded before the next D3D draw.
	impl_->MarkDibModifiedFull();
	return impl_->hdc;
}

HDC RenderContext_D3D11::GetPresentDC()
{
	if (!impl_->hdc || impl_->bitmap.GetWidth() <= 0 || impl_->bitmap.GetHeight() <= 0)
		return NULL;

	// Presenting only reads the DIB; do not mark it as GDI-modified, otherwise
	// the next partial paint would upload the whole window again.
	impl_->SyncToDib();
	::SetWindowOrgEx(impl_->hdc, impl_->windowOrg.x, impl_->windowOrg.y, nullptr);
	return impl_->hdc;
}

void RenderContext_D3D11::SetHostWindow(HWND hWnd)
{
	if (impl_->hostWindow == hWnd)
		return;

	// The chain belongs to the previous window; recreate it for the new one.
	impl_->ReleaseSwapChain();
	impl_->hostWindow = hWnd;
}

bool RenderContext_D3D11::PresentToWindow()
{
	return impl_->PresentToWindow();
}

bool RenderContext_D3D11::DrawCachedContent(const UiRect& dst, IRenderContext* source,
	const UiRect& src, BYTE alpha)
{
	RenderContext_D3D11* d3dSource = dynamic_cast<RenderContext_D3D11*>(source);
	if (!d3dSource)
		return false;

	return impl_->DrawCachedContent(dst, d3dSource->impl_.get(), src, alpha);
}

bool RenderContext_D3D11::Resize(int width, int height, bool flipBItmap)
{
	return impl_->Resize(width, height, flipBItmap);
}

void RenderContext_D3D11::SetInteractiveResize(bool bInteractive)
{
	if (impl_->interactiveResize == bInteractive)
		return;

	impl_->interactiveResize = bInteractive;
	// The surfaces are rebuilt on the next Resize()/paint, which also reports a
	// size change so the window repaints completely with the new quality.
}

UINT RenderContext_D3D11::TargetSampleCount() const
{
	return impl_->d3dReady ? impl_->sampleCount : 1;
}

void RenderContext_D3D11::Clear(const UiRect& rcDirty)
{
	impl_->Clear(rcDirty);
}

bool RenderContext_D3D11::SupportsPartialClear() const
{
	if (!impl_->d3dReady)
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return false;

	ID3D11DeviceContext1* context1 = nullptr;
	HRESULT hr = context->QueryInterface(__uuidof(ID3D11DeviceContext1),
		reinterpret_cast<void**>(&context1));
	if (SUCCEEDED(hr) && context1)
	{
		context1->Release();
		return true;
	}
	return false;
}

std::unique_ptr<IRenderContext> RenderContext_D3D11::Clone()
{
	std::unique_ptr<RenderContext_D3D11> clone(new RenderContext_D3D11());
	if (impl_->width > 0 && impl_->height > 0)
	{
		clone->Resize(impl_->width, impl_->height, impl_->flipBitmap);
		clone->SetRenderTransparent(impl_->transparent);
		HDC source = GetPresentDC();
		if (source != NULL)
			clone->BitBlt(0, 0, impl_->width, impl_->height, source);
	}
	return clone;
}

HBITMAP RenderContext_D3D11::DetachBitmap()
{
	impl_->SyncToDib();
	if (impl_->oldBitmap && impl_->hdc)
	{
		::SelectObject(impl_->hdc, impl_->oldBitmap);
		impl_->oldBitmap = NULL;
	}

	impl_->width = 0;
	impl_->height = 0;
	impl_->d3dReady = false;
	impl_->ReleaseD3D();
	impl_->ReleaseImageCache();
	return impl_->bitmap.DetachBitmap();
}

BYTE* RenderContext_D3D11::GetBits()
{
	impl_->SyncToDib();
	// The caller gets raw pixel access and may write anywhere.
	impl_->MarkDibModifiedFull();
	return impl_->bitmap.GetBits();
}

HBITMAP RenderContext_D3D11::GetBitmap()
{
	impl_->SyncToDib();
	impl_->MarkDibModifiedFull();
	return impl_->bitmap.GetBitmap();
}

int RenderContext_D3D11::GetWidth()
{
	return impl_->bitmap.GetWidth();
}

int RenderContext_D3D11::GetHeight()
{
	return impl_->bitmap.GetHeight();
}

void RenderContext_D3D11::ClearAlpha(const UiRect& rcDirty, int alpha)
{
	impl_->SyncToDib();
	impl_->bitmap.ClearAlpha(rcDirty, alpha);
	impl_->MarkDibModified(rcDirty);
}

void RenderContext_D3D11::RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding, int alpha)
{
	impl_->SyncToDib();
	impl_->bitmap.RestoreAlpha(rcDirty, rcShadowPadding, alpha);
	impl_->MarkDibModified(rcDirty);
}

void RenderContext_D3D11::RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding)
{
	impl_->SyncToDib();
	impl_->bitmap.RestoreAlpha(rcDirty, rcShadowPadding);
	impl_->MarkDibModified(rcDirty);
}

bool RenderContext_D3D11::IsRenderTransparent() const
{
	return impl_->transparent;
}

bool RenderContext_D3D11::SetRenderTransparent(bool bTransparent)
{
	bool oldValue = impl_->transparent;
	impl_->transparent = bTransparent;
	return oldValue;
}

void RenderContext_D3D11::Save()
{
	impl_->SaveState();
}

void RenderContext_D3D11::Restore()
{
	impl_->RestoreState();
}

CPoint RenderContext_D3D11::OffsetWindowOrg(CPoint ptOffset)
{
	CPoint old = impl_->windowOrg;
	impl_->windowOrg.x += ptOffset.x;
	impl_->windowOrg.y += ptOffset.y;
	if (impl_->hdc)
		::SetWindowOrgEx(impl_->hdc, impl_->windowOrg.x, impl_->windowOrg.y, nullptr);
	return old;
}

CPoint RenderContext_D3D11::SetWindowOrg(CPoint ptOffset)
{
	CPoint old = impl_->windowOrg;
	impl_->windowOrg = ptOffset;
	if (impl_->hdc)
		::SetWindowOrgEx(impl_->hdc, impl_->windowOrg.x, impl_->windowOrg.y, nullptr);
	return old;
}

CPoint RenderContext_D3D11::GetWindowOrg() const
{
	return impl_->windowOrg;
}

void RenderContext_D3D11::SetClip(const UiRect& rc)
{
	impl_->SetClipShape(rc, false, 0, 0, true, true);
}

void RenderContext_D3D11::SetRoundClip(const UiRect& rc, int width, int height)
{
	impl_->SetClipShape(rc, true, width, height, true, true);
}

void RenderContext_D3D11::ClearClip()
{
	if (!impl_->clipStack.empty())
	{
		impl_->clip = impl_->clipStack.back();
		impl_->clipStack.pop_back();
		if (impl_->hdc)
			::RestoreDC(impl_->hdc, -1);
	}
	else
	{
		impl_->clip = ClipState();
		impl_->clip.bounds = UiRect(0, 0, impl_->width, impl_->height);
	}
}

HRESULT RenderContext_D3D11::BitBlt(int x, int y, int cx, int cy, HDC hdcSrc,
	int xSrc, int yScr, DWORD rop)
{
	impl_->SyncToDib();
	if (!impl_->hdc || !hdcSrc)
		return E_FAIL;
	::SetWindowOrgEx(impl_->hdc, impl_->windowOrg.x, impl_->windowOrg.y, nullptr);
	BOOL result = ::BitBlt(impl_->hdc, x, y, cx, cy, hdcSrc, xSrc, yScr, rop);
	if (result)
		impl_->MarkDibModifiedLogical(UiRect(x, y, x + cx, y + cy));
	return result ? S_OK : HRESULT_FROM_WIN32(::GetLastError());
}

bool RenderContext_D3D11::StretchBlt(int xDest, int yDest, int widthDest, int heightDest,
	HDC hdcSrc, int xSrc, int yScr, int widthSrc, int heightSrc, DWORD rop)
{
	impl_->SyncToDib();
	if (!impl_->hdc || !hdcSrc)
		return false;
	::SetWindowOrgEx(impl_->hdc, impl_->windowOrg.x, impl_->windowOrg.y, nullptr);
	int oldMode = ::SetStretchBltMode(impl_->hdc, HALFTONE);
	BOOL result = ::StretchBlt(impl_->hdc, xDest, yDest, widthDest, heightDest,
		hdcSrc, xSrc, yScr, widthSrc, heightSrc, rop);
	::SetStretchBltMode(impl_->hdc, oldMode);
	if (result)
		impl_->MarkDibModifiedLogical(UiRect(xDest, yDest, xDest + widthDest, yDest + heightDest));
	return result == TRUE;
}

bool RenderContext_D3D11::AlphaBlend(int xDest, int yDest, int widthDest, int heightDest,
	HDC hdcSrc, int xSrc, int yScr, int widthSrc, int heightSrc, BYTE uFade)
{
	impl_->SyncToDib();
	if (!impl_->hdc || !hdcSrc)
		return false;
	::SetWindowOrgEx(impl_->hdc, impl_->windowOrg.x, impl_->windowOrg.y, nullptr);
	BLENDFUNCTION blend = { AC_SRC_OVER, 0, uFade, AC_SRC_ALPHA };
	BOOL result = ::AlphaBlend(impl_->hdc, xDest, yDest, widthDest, heightDest,
		hdcSrc, xSrc, yScr, widthSrc, heightSrc, blend);
	if (result)
		impl_->MarkDibModifiedLogical(UiRect(xDest, yDest, xDest + widthDest, yDest + heightDest));
	return result == TRUE;
}

void RenderContext_D3D11::DrawImage(const UiRect& rcPaint, HBITMAP hBitmap, bool bAlphaChannel,
	const UiRect& rcImageDest, const UiRect& rcImageSource, UiRect rcCorners,
	bool bBitmapDpiScale, BYTE uFade, bool xtiled, bool ytiled,
	bool fullxtiled, bool fullytiled, int nTiledMargin)
{
	UiRect intersection;
	if (!::IntersectRect(&intersection, &rcImageDest, &rcPaint))
		return;

	ID3D11ShaderResourceView* view = nullptr;
	int imageWidth = 0;
	int imageHeight = 0;
	if (!impl_->GetImageTexture(hBitmap, bAlphaChannel, &view, imageWidth, imageHeight))
		return;

	if (!impl_->BeginDraw())
		return;

	float opacity = static_cast<float>(uFade) / 255.0f;

	UiRect dpiCorners = rcCorners;
	DpiManager::GetInstance()->ScaleRect(dpiCorners);
	if (bBitmapDpiScale)
		rcCorners = dpiCorners;

	const LONG middleDestLeft = rcImageDest.left + dpiCorners.left;
	const LONG middleDestTop = rcImageDest.top + dpiCorners.top;
	const LONG middleDestRight = rcImageDest.right - dpiCorners.right;
	const LONG middleDestBottom = rcImageDest.bottom - dpiCorners.bottom;

	const LONG middleSourceLeft = rcImageSource.left + rcCorners.left;
	const LONG middleSourceTop = rcImageSource.top + rcCorners.top;
	const LONG middleSourceRight = rcImageSource.right - rcCorners.right;
	const LONG middleSourceBottom = rcImageSource.bottom - rcCorners.bottom;

	UiRect middleDest(middleDestLeft, middleDestTop, middleDestRight, middleDestBottom);
	UiRect middleSource(middleSourceLeft, middleSourceTop, middleSourceRight, middleSourceBottom);

	if (::IntersectRect(&intersection, &rcPaint, &middleDest))
	{
		const int tileWidth = middleSource.GetWidth();
		const int tileHeight = middleSource.GetHeight();

		if (!xtiled && !ytiled)
		{
			impl_->DrawImagePiece(middleDest, middleSource, imageWidth, imageHeight, view, opacity);
		}
		else if (tileWidth > 0 && tileHeight > 0)
		{
			int countX = 1;
			int countY = 1;
			if (xtiled)
				countX = std::max(1, (middleDest.GetWidth() + tileWidth - 1) / tileWidth);
			if (ytiled)
			{
				int step = tileHeight + std::max(0, nTiledMargin);
				int height = middleDest.GetHeight();
				if (fullytiled)
					countY = std::max(1, (height + std::max(0, nTiledMargin) + step - 1) / step);
				else
					countY = std::max(1, (height + std::max(0, nTiledMargin)) / step);
			}

			for (int j = 0; j < countY; ++j)
			{
				int destTop = middleDest.top + j * (tileHeight + std::max(0, nTiledMargin));
				int destBottom = (std::min)(destTop + tileHeight, static_cast<int>(middleDest.bottom));
				if (destBottom <= destTop)
					break;

				for (int i = 0; i < countX; ++i)
				{
					int destLeft = middleDest.left + i * tileWidth;
					int destRight = (std::min)(destLeft + tileWidth, static_cast<int>(middleDest.right));
					if (destRight <= destLeft)
						break;

					UiRect tileDest(destLeft, destTop, destRight, destBottom);
					UiRect tileSource(middleSource.left, middleSource.top,
						middleSource.left + (destRight - destLeft),
						middleSource.top + (destBottom - destTop));
					impl_->DrawImagePiece(tileDest, tileSource, imageWidth, imageHeight, view, opacity);
				}
			}
		}
	}

	// Corners and edges.
	auto drawPiece = [&](LONG destLeft, LONG destTop, LONG destRight, LONG destBottom,
		LONG sourceLeft, LONG sourceTop, LONG sourceRight, LONG sourceBottom) {
		UiRect dest(destLeft, destTop, destRight, destBottom);
		if (::IntersectRect(&intersection, &rcPaint, &dest))
		{
			UiRect source(sourceLeft, sourceTop, sourceRight, sourceBottom);
			impl_->DrawImagePiece(dest, source, imageWidth, imageHeight, view, opacity);
		}
	};

	if (rcCorners.left > 0 && rcCorners.top > 0)
		drawPiece(rcImageDest.left, rcImageDest.top,
			rcImageDest.left + dpiCorners.left, rcImageDest.top + dpiCorners.top,
			rcImageSource.left, rcImageSource.top,
			rcImageSource.left + rcCorners.left, rcImageSource.top + rcCorners.top);

	if (rcCorners.top > 0)
		drawPiece(rcImageDest.left + dpiCorners.left, rcImageDest.top,
			rcImageDest.right - dpiCorners.right, rcImageDest.top + dpiCorners.top,
			rcImageSource.left + rcCorners.left, rcImageSource.top,
			rcImageSource.right - rcCorners.right, rcImageSource.top + rcCorners.top);

	if (rcCorners.right > 0 && rcCorners.top > 0)
		drawPiece(rcImageDest.right - dpiCorners.right, rcImageDest.top,
			rcImageDest.right, rcImageDest.top + dpiCorners.top,
			rcImageSource.right - rcCorners.right, rcImageSource.top,
			rcImageSource.right, rcImageSource.top + rcCorners.top);

	if (rcCorners.left > 0)
		drawPiece(rcImageDest.left, rcImageDest.top + dpiCorners.top,
			rcImageDest.left + dpiCorners.left, rcImageDest.bottom - dpiCorners.bottom,
			rcImageSource.left, rcImageSource.top + rcCorners.top,
			rcImageSource.left + rcCorners.left, rcImageSource.bottom - rcCorners.bottom);

	if (rcCorners.right > 0)
		drawPiece(rcImageDest.right - dpiCorners.right, rcImageDest.top + dpiCorners.top,
			rcImageDest.right, rcImageDest.bottom - dpiCorners.bottom,
			rcImageSource.right - rcCorners.right, rcImageSource.top + rcCorners.top,
			rcImageSource.right, rcImageSource.bottom - rcCorners.bottom);

	if (rcCorners.left > 0 && rcCorners.bottom > 0)
		drawPiece(rcImageDest.left, rcImageDest.bottom - dpiCorners.bottom,
			rcImageDest.left + dpiCorners.left, rcImageDest.bottom,
			rcImageSource.left, rcImageSource.bottom - rcCorners.bottom,
			rcImageSource.left + rcCorners.left, rcImageSource.bottom);

	if (rcCorners.bottom > 0)
		drawPiece(rcImageDest.left + dpiCorners.left, rcImageDest.bottom - dpiCorners.bottom,
			rcImageDest.right - dpiCorners.right, rcImageDest.bottom,
			rcImageSource.left + rcCorners.left, rcImageSource.bottom - rcCorners.bottom,
			rcImageSource.right - rcCorners.right, rcImageSource.bottom);

	if (rcCorners.right > 0 && rcCorners.bottom > 0)
		drawPiece(rcImageDest.right - dpiCorners.right, rcImageDest.bottom - dpiCorners.bottom,
			rcImageDest.right, rcImageDest.bottom,
			rcImageSource.right - rcCorners.right, rcImageSource.bottom - rcCorners.bottom,
			rcImageSource.right, rcImageSource.bottom);
}

void RenderContext_D3D11::DrawColor(const UiRect& rc, DWORD dwColor, BYTE uFade)
{
	if (IsRectEmpty(rc) || !impl_->BeginDraw())
		return;

	std::vector<d3d11::Vec2> triangles = {
		{ static_cast<float>(rc.left), static_cast<float>(rc.top) },
		{ static_cast<float>(rc.right), static_cast<float>(rc.top) },
		{ static_cast<float>(rc.right), static_cast<float>(rc.bottom) },
		{ static_cast<float>(rc.left), static_cast<float>(rc.top) },
		{ static_cast<float>(rc.right), static_cast<float>(rc.bottom) },
		{ static_cast<float>(rc.left), static_cast<float>(rc.bottom) },
	};
	impl_->DrawSolidTriangles(triangles, dwColor, uFade);
}

void RenderContext_D3D11::DrawColor(const UiRect& rc, const std::wstring& colorStr, BYTE uFade)
{
	if (colorStr.empty())
		return;
	DrawColor(rc, GlobalManager::GetTextColor(colorStr), uFade);
}

void RenderContext_D3D11::DrawLine(const UiRect& rc, int nSize, DWORD dwPenColor)
{
	std::vector<d3d11::Contour> contours(1);
	contours[0].points.push_back(d3d11::Vec2(static_cast<float>(rc.left), static_cast<float>(rc.top)));
	contours[0].points.push_back(d3d11::Vec2(static_cast<float>(rc.right), static_cast<float>(rc.bottom)));
	impl_->StrokeContours(contours, static_cast<float>(nSize), IPen::LineCapFlat, IPen::LineCapFlat,
		IPen::LineCapFlat, IPen::LineJoinMiter, IPen::DashStyleSolid, dwPenColor, 255);
}

void RenderContext_D3D11::DrawLine(const IPen* pen, int x1, int y1, int x2, int y2)
{
	if (!pen)
		return;
	const Pen_D3D11* d3dPen = static_cast<const Pen_D3D11*>(pen);
	std::vector<d3d11::Contour> contours(1);
	contours[0].points.push_back(d3d11::Vec2(static_cast<float>(x1), static_cast<float>(y1)));
	contours[0].points.push_back(d3d11::Vec2(static_cast<float>(x2), static_cast<float>(y2)));
	impl_->StrokeContours(contours, static_cast<float>(d3dPen->WidthValue()),
		d3dPen->StartCapValue(), d3dPen->EndCapValue(), d3dPen->DashCapValue(),
		d3dPen->LineJoinValue(), d3dPen->DashStyleValue(), d3dPen->ColorValue(), 255);
}

void RenderContext_D3D11::DrawBezier(const IPen* pen, int x1, int y1, int x2, int y2,
	int x3, int y3, int x4, int y4)
{
	if (!pen)
		return;
	const Pen_D3D11* d3dPen = static_cast<const Pen_D3D11*>(pen);

	d3d11::Vec2 p0(static_cast<float>(x1), static_cast<float>(y1));
	d3d11::Vec2 p1(static_cast<float>(x2), static_cast<float>(y2));
	d3d11::Vec2 p2(static_cast<float>(x3), static_cast<float>(y3));
	d3d11::Vec2 p3(static_cast<float>(x4), static_cast<float>(y4));

	std::vector<d3d11::Contour> contours(1);
	contours[0].points.push_back(p0);
	d3d11::FlattenCubic(p0, p1, p2, p3, contours[0].points);

	impl_->StrokeContours(contours, static_cast<float>(d3dPen->WidthValue()),
		d3dPen->StartCapValue(), d3dPen->EndCapValue(), d3dPen->DashCapValue(),
		d3dPen->LineJoinValue(), d3dPen->DashStyleValue(), d3dPen->ColorValue(), 255);
}

void RenderContext_D3D11::DrawRect(const UiRect& rc, int nSize, DWORD dwPenColor)
{
	std::vector<d3d11::Contour> contours(1);
	contours[0].points = {
		{ static_cast<float>(rc.left), static_cast<float>(rc.top) },
		{ static_cast<float>(rc.right), static_cast<float>(rc.top) },
		{ static_cast<float>(rc.right), static_cast<float>(rc.bottom) },
		{ static_cast<float>(rc.left), static_cast<float>(rc.bottom) },
	};
	contours[0].closed = true;
	impl_->StrokeContours(contours, static_cast<float>(nSize), IPen::LineCapFlat, IPen::LineCapFlat,
		IPen::LineCapFlat, IPen::LineJoinMiter, IPen::DashStyleSolid, dwPenColor, 255);
}

void RenderContext_D3D11::DrawRoundRect(const UiRect& rc, const CSize& roundSize,
	int nSize, DWORD dwPenColor)
{
	std::vector<d3d11::Contour> contours(1);
	d3d11::BuildRoundRectContour(static_cast<float>(rc.left), static_cast<float>(rc.top),
		static_cast<float>(rc.right), static_cast<float>(rc.bottom),
		roundSize.cx * 0.5f, roundSize.cy * 0.5f, contours[0]);
	impl_->StrokeContours(contours, static_cast<float>(nSize), IPen::LineCapFlat, IPen::LineCapFlat,
		IPen::LineCapFlat, IPen::LineJoinMiter, IPen::DashStyleSolid, dwPenColor, 255);
}

void RenderContext_D3D11::DrawText(const UiRect& rc, const std::wstring& strText,
	DWORD dwTextColor, const std::wstring& strFontId, UINT uStyle, BYTE uFade,
	bool bLineLimit, bool bFillPath)
{
	if (strText.empty())
		return;

	D3D11TextEngine* textEngine = D3D11Device::Instance().TextEngine();
	if (!textEngine)
		return;

	HFONT font = GlobalManager::GetFont(strFontId);
	if (!font)
		font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));

	const bool singleLine = (uStyle & DT_SINGLELINE) != 0;
	const bool ellipsis = (uStyle & DT_END_ELLIPSIS) != 0;
	int maxWidth = singleLine ? rc.GetWidth() : rc.GetWidth();
	if (maxWidth < 0)
		maxWidth = 0;

	D3D11TextLayout layout;
	if (!textEngine->Layout(strText, font, uStyle, maxWidth, ellipsis, bLineLimit, layout))
		return;

	ClipState savedClip;
	int savedDc = 0;
	bool clipChanged = false;
	if ((uStyle & DT_NOCLIP) == 0)
	{
		savedClip = impl_->clip;
		if (impl_->hdc)
			savedDc = ::SaveDC(impl_->hdc);
		impl_->SetClipShape(rc, false, 0, 0, false, true);
		clipChanged = true;
	}

	if (!impl_->BeginDraw())
	{
		if (clipChanged)
		{
			impl_->clip = savedClip;
			if (savedDc != 0)
				::RestoreDC(impl_->hdc, savedDc);
		}
		return;
	}

	int totalHeight = static_cast<int>(layout.height + 0.5f);
	int top = rc.top;
	if ((uStyle & DT_VCENTER) != 0)
		top = rc.top + (rc.GetHeight() - totalHeight) / 2;
	else if ((uStyle & DT_BOTTOM) != 0)
		top = rc.bottom - totalHeight;

	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	D3D11DrawConstants draw = impl_->MakeDrawConstants(dwTextColor, uFade);

	int currentPage = -1;
	std::vector<Vertex> batch;

	auto flushBatch = [&]() {
		if (batch.empty() || currentPage < 0)
			return;
		impl_->SubmitVertices(batch, pipeline.psGlyph, textEngine->AtlasView(currentPage),
			pipeline.samplerClamp, draw, pipeline.blendPremultiplied, pipeline.depthDisabled, 0);
		batch.clear();
	};

	for (size_t lineIndex = 0; lineIndex < layout.lines.size(); ++lineIndex)
	{
		const D3D11TextLine& line = layout.lines[lineIndex];
		int lineHeight = static_cast<int>(layout.lineHeight + 0.5f);
		int lineTop = top + static_cast<int>(lineIndex) * lineHeight;
		if (bLineLimit && lineTop + lineHeight > rc.bottom + 1)
			break;

		int lineX = rc.left;
		if ((uStyle & DT_CENTER) != 0)
			lineX = rc.left + (rc.GetWidth() - static_cast<int>(line.width + 0.5f)) / 2;
		else if ((uStyle & DT_RIGHT) != 0)
			lineX = rc.right - static_cast<int>(line.width + 0.5f);

		for (const D3D11TextChar& character : line.chars)
		{
			D3D11Glyph glyph;
			if (!textEngine->GetGlyph(font, character.ch, character.low, glyph) || glyph.width <= 0)
				continue;

			if (glyph.page != currentPage)
			{
				flushBatch();
				currentPage = glyph.page;
			}

			int left = lineX + static_cast<int>(character.x + 0.5f) + glyph.offsetX;
			int topPosition = lineTop + glyph.offsetY;
			int right = left + glyph.width;
			int bottom = topPosition + glyph.height;

			batch.push_back(Vertex{ static_cast<float>(left), static_cast<float>(topPosition), glyph.u0, glyph.v0 });
			batch.push_back(Vertex{ static_cast<float>(right), static_cast<float>(topPosition), glyph.u1, glyph.v0 });
			batch.push_back(Vertex{ static_cast<float>(right), static_cast<float>(bottom), glyph.u1, glyph.v1 });
			batch.push_back(Vertex{ static_cast<float>(left), static_cast<float>(topPosition), glyph.u0, glyph.v0 });
			batch.push_back(Vertex{ static_cast<float>(right), static_cast<float>(bottom), glyph.u1, glyph.v1 });
			batch.push_back(Vertex{ static_cast<float>(left), static_cast<float>(bottom), glyph.u0, glyph.v1 });
		}

		if (layout.underline || layout.strikeout)
		{
			flushBatch();
			currentPage = -1;

			int thickness = std::max(1, static_cast<int>(layout.lineHeight / 14.0f));
			if (layout.underline)
			{
				UiRect underline(static_cast<LONG>(lineX), static_cast<LONG>(lineTop + layout.ascent + 1),
					static_cast<LONG>(lineX + line.width),
					static_cast<LONG>(lineTop + layout.ascent + 1 + thickness));
				std::vector<d3d11::Vec2> triangles = {
					{ static_cast<float>(underline.left), static_cast<float>(underline.top) },
					{ static_cast<float>(underline.right), static_cast<float>(underline.top) },
					{ static_cast<float>(underline.right), static_cast<float>(underline.bottom) },
					{ static_cast<float>(underline.left), static_cast<float>(underline.top) },
					{ static_cast<float>(underline.right), static_cast<float>(underline.bottom) },
					{ static_cast<float>(underline.left), static_cast<float>(underline.bottom) },
				};
				impl_->DrawSolidTriangles(triangles, dwTextColor, uFade);
			}
			if (layout.strikeout)
			{
				int strikeY = static_cast<int>(lineTop + layout.ascent - layout.ascent * 0.5f);
				UiRect strike(static_cast<LONG>(lineX), strikeY,
					static_cast<LONG>(lineX + line.width), strikeY + thickness);
				std::vector<d3d11::Vec2> triangles = {
					{ static_cast<float>(strike.left), static_cast<float>(strike.top) },
					{ static_cast<float>(strike.right), static_cast<float>(strike.top) },
					{ static_cast<float>(strike.right), static_cast<float>(strike.bottom) },
					{ static_cast<float>(strike.left), static_cast<float>(strike.top) },
					{ static_cast<float>(strike.right), static_cast<float>(strike.bottom) },
					{ static_cast<float>(strike.left), static_cast<float>(strike.bottom) },
				};
				impl_->DrawSolidTriangles(triangles, dwTextColor, uFade);
			}
		}
	}

	flushBatch();
	impl_->textureDirty = true;

	if (clipChanged)
	{
		impl_->clip = savedClip;
		if (savedDc != 0)
			::RestoreDC(impl_->hdc, savedDc);
	}
	(void)bFillPath;
}

void RenderContext_D3D11::DrawEllipse(const UiRect& rc, int nSize, DWORD dwColor)
{
	std::vector<d3d11::Contour> contours(1);
	d3d11::BuildEllipseContour(static_cast<float>(rc.left), static_cast<float>(rc.top),
		static_cast<float>(rc.right), static_cast<float>(rc.bottom), contours[0]);
	impl_->StrokeContours(contours, static_cast<float>(nSize), IPen::LineCapFlat, IPen::LineCapFlat,
		IPen::LineCapFlat, IPen::LineJoinMiter, IPen::DashStyleSolid, dwColor, 255);
}

void RenderContext_D3D11::FillEllipse(const UiRect& rc, DWORD dwColor)
{
	d3d11::Contour contour;
	d3d11::BuildEllipseContour(static_cast<float>(rc.left), static_cast<float>(rc.top),
		static_cast<float>(rc.right), static_cast<float>(rc.bottom), contour);
	std::vector<d3d11::Vec2> triangles;
	d3d11::BuildConvexFill(contour, triangles);
	if (triangles.empty() || !impl_->BeginDraw())
		return;
	impl_->DrawSolidTriangles(triangles, dwColor, 255);
}

UiRect RenderContext_D3D11::MeasureText(const std::wstring& strText,
	const std::wstring& strFontId, UINT uStyle, int width)
{
	D3D11TextEngine* textEngine = D3D11Device::Instance().TextEngine();
	if (!textEngine)
		return UiRect(0, 0, 0, 0);

	HFONT font = GlobalManager::GetFont(strFontId);
	if (!font)
		font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));

	int maxWidth = width == DUI_NOSET_VALUE ? 0 : width;
	D3D11TextLayout layout;
	if (!textEngine->Layout(strText, font, uStyle, maxWidth, false, false, layout))
		return UiRect(0, 0, 0, 0);

	return UiRect(0, 0, static_cast<LONG>(std::ceil(layout.width)) + 1,
		static_cast<LONG>(std::ceil(layout.height)) + 1);
}

void RenderContext_D3D11::DrawPath(const IPath* path, const IPen* pen)
{
	if (!path || !pen)
		return;
	const Path_D3D11* d3dPath = static_cast<const Path_D3D11*>(path);
	const Pen_D3D11* d3dPen = static_cast<const Pen_D3D11*>(pen);
	if (d3dPath->GetContours().empty())
		return;

	impl_->StrokeContours(d3dPath->GetContours(), static_cast<float>(d3dPen->WidthValue()),
		d3dPen->StartCapValue(), d3dPen->EndCapValue(), d3dPen->DashCapValue(),
		d3dPen->LineJoinValue(), d3dPen->DashStyleValue(), d3dPen->ColorValue(), 255);
}

void RenderContext_D3D11::FillPath(const IPath* path, const IBrush* brush)
{
	if (!path || !brush)
		return;
	const Path_D3D11* d3dPath = static_cast<const Path_D3D11*>(path);
	const Brush_D3D11* d3dBrush = static_cast<const Brush_D3D11*>(brush);
	if (d3dPath->GetContours().empty())
		return;

	bool winding = d3dPath->GetFillModeValue() == IPath::FillModeWinding;

	if (d3dBrush->IsBitmap())
	{
		ID3D11ShaderResourceView* view = nullptr;
		int imageWidth = 0;
		int imageHeight = 0;
		if (!impl_->GetImageTexture(d3dBrush->GetBitmapHandle(), true, &view, imageWidth, imageHeight))
			return;
		impl_->FillPathStencil(d3dPath->GetContours(), winding, 0xFFFFFFFF, 255,
			view, imageWidth, imageHeight);
	}
	else
	{
		impl_->FillPathStencil(d3dPath->GetContours(), winding, d3dBrush->ColorValue(), 255,
			nullptr, 0, 0);
	}
}

void RenderContext_D3D11::DrawBoxShadow(const UiRect& rc, const CSize& roundSize,
	const CPoint& cpOffset, int nBlurRadius, int nBlurSize, int nSpreadSize,
	DWORD dwColor, bool bExclude)
{
	impl_->DrawBoxShadowInternal(rc, roundSize, cpOffset, nBlurRadius, nBlurSize,
		nSpreadSize, dwColor, bExclude);
}

} // namespace ui

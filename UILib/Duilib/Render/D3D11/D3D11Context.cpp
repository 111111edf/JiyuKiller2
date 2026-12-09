#include "StdAfx.h"

#include <d3d11_1.h>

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
#include <map>
#include <tuple>
#include <vector>

namespace ui
{

namespace
{

constexpr int kMaxClipShapes = 8;
constexpr float kFarPointDistance = 100000.0f;
constexpr size_t kMaxImageCacheEntries = 256;
constexpr size_t kMaxPixelEntries = 8;

// GPU render targets are allocated in steps instead of tracking the window size
// one pixel at a time. An interactive resize delivers a WM_SIZE per pixel, and
// recreating every surface (content + MSAA + depth + staging) that often stalls
// the GPU and spikes video memory.
constexpr int kSurfaceGranularity = 256;
constexpr int kSurfaceShrinkRatio = 2;
constexpr int kMaxTargetSize = 16384;

int SurfaceCapacity(int size)
{
	if (size <= 0)
		return kSurfaceGranularity;
	if (size >= kMaxTargetSize)
		return kMaxTargetSize;
	return (size + kSurfaceGranularity - 1) / kSurfaceGranularity * kSurfaceGranularity;
}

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

IDXGIFactory2* GetDXGIFactory2(ID3D11Device* device)
{
	if (!device)
		return nullptr;

	IDXGIDevice* dxgiDevice = nullptr;
	if (FAILED(device->QueryInterface(__uuidof(IDXGIDevice),
		reinterpret_cast<void**>(&dxgiDevice))) || !dxgiDevice)
		return nullptr;

	IDXGIAdapter* adapter = nullptr;
	IDXGIFactory* factory = nullptr;
	IDXGIFactory2* factory2 = nullptr;
	if (SUCCEEDED(dxgiDevice->GetAdapter(&adapter)) && adapter)
	{
		if (SUCCEEDED(adapter->GetParent(__uuidof(IDXGIFactory),
			reinterpret_cast<void**>(&factory))) && factory)
		{
			if (FAILED(factory->QueryInterface(__uuidof(IDXGIFactory2),
				reinterpret_cast<void**>(&factory2))))
			{
				factory2 = nullptr;
			}
		}
	}

	if (factory)
		factory->Release();
	if (adapter)
		adapter->Release();
	dxgiDevice->Release();
	return factory2;
}

/** Quad rotated clockwise around the centre of dest. */
std::vector<Vertex> BuildRotatedQuadVertices(const UiRect& dest, float angleDegrees,
	float u0, float v0, float u1, float v1)
{
	const float centerX = (dest.left + dest.right) * 0.5f;
	const float centerY = (dest.top + dest.bottom) * 0.5f;
	const float halfWidth = (dest.right - dest.left) * 0.5f;
	const float halfHeight = (dest.bottom - dest.top) * 0.5f;

	const float radians = angleDegrees * 3.14159265358979323846f / 180.0f;
	const float cosine = std::cos(radians);
	const float sine = std::sin(radians);

	auto map = [&](float x, float y) -> Vertex {
		const float offsetX = x * cosine - y * sine;
		const float offsetY = x * sine + y * cosine;
		return Vertex{ centerX + offsetX, centerY + offsetY, 0.0f, 0.0f };
	};

	Vertex topLeft = map(-halfWidth, -halfHeight);
	Vertex topRight = map(halfWidth, -halfHeight);
	Vertex bottomRight = map(halfWidth, halfHeight);
	Vertex bottomLeft = map(-halfWidth, halfHeight);

	topLeft.u = u0; topLeft.v = v0;
	topRight.u = u1; topRight.v = v0;
	bottomRight.u = u1; bottomRight.v = v1;
	bottomLeft.u = u0; bottomLeft.v = v1;

	return { topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft };
}

// Display affinity（防截屏）的 API 只在 Win7+ 存在，而本工程的 _WIN32_WINNT 是
// XP，头文件里没有声明这些常量与函数，只能自己补上并运行时取入口。
#ifndef WDA_NONE
#define WDA_NONE 0x00000000
#endif
#ifndef WDA_MONITOR
#define WDA_MONITOR 0x00000001
#endif
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

using GetWindowDisplayAffinityFn = BOOL(WINAPI*)(HWND, DWORD*);

GetWindowDisplayAffinityFn DisplayAffinityEntry()
{
	static const GetWindowDisplayAffinityFn entry = []() -> GetWindowDisplayAffinityFn {
		HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
		if (!user32)
			return nullptr;
		return reinterpret_cast<GetWindowDisplayAffinityFn>(
			::GetProcAddress(user32, "GetWindowDisplayAffinity"));
	}();
	return entry;
}

// 窗口当前的显示亲和性；系统或进程不支持这项能力时按 WDA_NONE 处理。
DWORD QueryDisplayAffinity(HWND window)
{
	GetWindowDisplayAffinityFn entry = DisplayAffinityEntry();
	DWORD affinity = WDA_NONE;
	if (!entry || !window || !entry(window, &affinity))
		return WDA_NONE;
	return affinity;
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
	};

	struct ImageEntry
	{
		ID3D11Texture2D* texture = nullptr;
		ID3D11ShaderResourceView* view = nullptr;
		int width = 0;
		int height = 0;
	};

	struct PixelEntry
	{
		ID3D11Texture2D* texture = nullptr;
		ID3D11ShaderResourceView* view = nullptr;
		int width = 0;
		int height = 0;
	};

	int width = 0;
	int height = 0;
	int surfaceWidth = 0;
	int surfaceHeight = 0;

	bool d3dReady = false;
	UINT sampleCount = 1;
	bool interactiveResize = false;
	bool surfacesInteractive = false;

	ID3D11Texture2D* contentTexture = nullptr;
	ID3D11Texture2D* msaaTexture = nullptr;
	ID3D11Texture2D* depthTexture = nullptr;
	mutable ID3D11Texture2D* stagingTexture = nullptr;
	ID3D11RenderTargetView* contentRtv = nullptr;
	ID3D11RenderTargetView* msaaRtv = nullptr;
	ID3D11ShaderResourceView* contentSrv = nullptr;
	ID3D11DepthStencilView* dsv = nullptr;
	mutable int stagingWidth = 0;
	mutable int stagingHeight = 0;

	HWND hostWindow = nullptr;
	IDXGISwapChain* swapChain = nullptr;
	ID3D11Texture2D* backBufferTexture = nullptr;
	int swapWidth = 0;
	int swapHeight = 0;
	bool swapFlipModel = false;
	// 建链时的显示亲和性。DWM 在切换亲和性时不发任何消息，只能每帧查询后与它比对
	DWORD swapAffinity = WDA_NONE;

	// 受保护内容窗口的绘制补偿：DWM 的受保护路径不应用自定义非客户区（WM_NCCALCSIZE
	// 内缩）的偏移，会按“整窗”合成交换链缓冲。所以缓冲要盖住整个窗口，界面内容按
	// 非客户区厚度平移，把这份错位抵消掉。
	int bufferWidth = 0;   // 交换链缓冲尺寸：未受保护时等于客户区，受保护时等于整窗
	int bufferHeight = 0;
	int drawOffsetX = 0;   // 界面内容在缓冲里的平移量：受保护时等于非客户区的左/上厚度
	int drawOffsetY = 0;
	int swapOffsetX = 0;   // 当前交换链是按哪个偏移建的（与现状不一致就重建）
	int swapOffsetY = 0;

	// Per-pixel alpha presentation through DirectComposition (Windows 8+).
	bool compositionMode = false;
	bool directFrameActive = false;
	IDCompositionDevice* compositionDevice = nullptr;
	IDCompositionTarget* compositionTarget = nullptr;
	IDCompositionVisual* compositionVisual = nullptr;
	IDCompositionEffectGroup* compositionEffect = nullptr;
	float compositionOpacity = -1.0f;
	ID3D11RenderTargetView* backBufferRtv = nullptr;

	bool transparent = false;
	CPoint windowOrg;

	ClipState clip;
	std::vector<ClipState> clipStack;
	std::vector<SavedState> saveStack;

	ID3D11Buffer* vertexBuffer = nullptr;
	UINT vertexCapacity = 0;
	bool pipelineStateSet = false;
	unsigned int pipelineStateSerial = 0;

	std::map<std::tuple<const IImageSource*, int, bool>, ImageEntry> imageCache;
	std::map<uint64_t, PixelEntry> pixelCache;
	unsigned int imageGeneration = 0;

	ID3D11Texture2D* shadowTextureA = nullptr;
	ID3D11Texture2D* shadowTextureB = nullptr;
	ID3D11RenderTargetView* shadowRtvA = nullptr;
	ID3D11RenderTargetView* shadowRtvB = nullptr;
	ID3D11ShaderResourceView* shadowSrvA = nullptr;
	ID3D11ShaderResourceView* shadowSrvB = nullptr;
	int shadowCapacityWidth = 0;
	int shadowCapacityHeight = 0;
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

	bool Resize(int newWidth, int newHeight);
	void Clear(const UiRect& rcDirty);
	void ReleaseD3D();
	void ReleaseImageCache();
	void ReleasePixelCache();
	bool CreateD3D();
	bool CreateSurfaces(UINT samples, int capacityWidth, int capacityHeight);
	bool ClearTargets(const UiRect& rcDirty = UiRect());

	bool PresentToWindow(BYTE windowAlpha);
	bool EnsureSwapChain();
	bool EnsureCompositionSwapChain();
	/** 窗口当前是否处于显示亲和性（防截屏）保护下 */
	bool IsCaptureProtected() const;
	/** 计算缓冲尺寸与内容偏移（受保护时 = 整窗缓冲 + 非客户区厚度平移） */
	void QueryDrawOffset(int& offsetX, int& offsetY, int& targetWidth, int& targetHeight) const;
	/** Ordinary windows render straight into the swap-chain back buffer. */
	bool UsesBackBuffer() const;
	/** Acquires the current back buffer once per presented frame. */
	bool BeginFrame();
	bool AcquireBackBuffer();
	void ReleaseBackBufferView();
	void ReleaseSwapChain();
	bool DrawCachedContent(const UiRect& dst, Impl* source, const UiRect& src, BYTE alpha);

	bool ReadPixels(const UiRect& rc, BYTE* destination, int destinationStride) const;
	bool DrawPixels(const UiRect& rcDest, const UiRect& rcSource,
		const BYTE* pixels, int width, int height, int stride, bool alphaChannel, BYTE fade);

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

	bool GetImageTexture(const IImageSource* image, int frame, bool alphaChannel,
		ID3D11ShaderResourceView** view, int& imageWidth, int& imageHeight);
	ID3D11ShaderResourceView* GetPixelTexture(int width, int height);
	void DrawImagePiece(const UiRect& dest, const UiRect& source,
		int imageWidth, int imageHeight, ID3D11ShaderResourceView* view, float opacity);
	void DrawImageInternal(const UiRect& rcPaint, const IImageSource* image, int frame,
		bool alphaChannel, const UiRect& dest, const UiRect& source, UiRect corners,
		bool dpiScale, BYTE fade, bool xtiled, bool ytiled, bool fullxtiled,
		bool fullytiled, int tiledMargin);

	void SetClipShape(const UiRect& rc, bool round, int roundWidth, int roundHeight, bool push);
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
	imageGeneration = GlobalManager::GetResourceGeneration();
}

RenderContext_D3D11::Impl::~Impl()
{
	ReleaseSwapChain();
	ReleaseD3D();
	ReleaseImageCache();
	ReleasePixelCache();
}

bool RenderContext_D3D11::Impl::UsesBackBuffer() const
{
	// Every HWND context renders straight into the swap-chain back buffer. Cache
	// contexts have no host window and keep an offscreen color target.
	return hostWindow != nullptr;
}

ID3D11RenderTargetView* RenderContext_D3D11::Impl::MainRtv() const
{
	if (UsesBackBuffer())
		return sampleCount > 1 ? msaaRtv : backBufferRtv;
	return sampleCount > 1 ? msaaRtv : contentRtv;
}

bool RenderContext_D3D11::Impl::BeginFrame()
{
	if (!UsesBackBuffer())
		return true;
	if (directFrameActive && backBufferTexture && backBufferRtv)
		return true;

	if (!EnsureSwapChain())
		return false;
	if (!AcquireBackBuffer())
		return false;
	directFrameActive = true;
	return true;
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
}

void RenderContext_D3D11::Impl::ReleasePixelCache()
{
	for (auto& item : pixelCache)
	{
		if (item.second.view)
			item.second.view->Release();
		if (item.second.texture)
			item.second.texture->Release();
	}
	pixelCache.clear();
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
		// (input layout, shaders, rasterizer) is unbound now.
		D3D11Device::Instance().InvalidateDeviceState();
	}

	ReleaseShadowSurfaces();
	release(dsv);
	release(contentSrv);
	release(msaaRtv);
	release(contentRtv);
	release(stagingTexture);
	stagingWidth = 0;
	stagingHeight = 0;
	release(depthTexture);
	release(msaaTexture);
	release(contentTexture);
	release(vertexBuffer);
	vertexCapacity = 0;
	pipelineStateSet = false;
	d3dReady = false;
	sampleCount = 1;
	surfacesInteractive = false;
	surfaceWidth = 0;
	surfaceHeight = 0;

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

	// 受保护内容窗口的缓冲比客户区大（整窗），容量按两者较大值算
	const int capacityWidth = SurfaceCapacity((std::max)(width, bufferWidth));
	const int capacityHeight = SurfaceCapacity((std::max)(height, bufferHeight));
	if (d3dReady && surfacesInteractive == interactiveResize &&
		surfaceWidth >= width && surfaceHeight >= height &&
		surfaceWidth <= capacityWidth * kSurfaceShrinkRatio &&
		surfaceHeight <= capacityHeight * kSurfaceShrinkRatio &&
		(!UsesBackBuffer() || sampleCount == 1))
	{
		return true;
	}

	ReleaseD3D();

	UINT candidates[4] = { 0, 0, 0, 0 };
	UINT candidateCount = 0;
	// A direct back-buffer window cannot resolve a larger MSAA surface into the
	// exact-size swap-chain buffer; keep it single-sample and copy-free. Cache
	// and composition contexts still use MSAA.
	if (!interactiveResize && !UsesBackBuffer())
	{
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
	}

	// Ordinary windows draw directly into the swap-chain back buffer; the
	// offscreen color target is only needed for composition and for cache
	// contexts that have no host window.
	if (!UsesBackBuffer())
	{
		D3D11_TEXTURE2D_DESC contentDescription = description;
		contentDescription.SampleDesc.Count = 1;
		result = d3dDevice->CreateTexture2D(&contentDescription, nullptr, &contentTexture);
		if (FAILED(result))
			return false;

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
	}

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

	d3dReady = true;
	sampleCount = samples;
	surfaceWidth = capacityWidth;
	surfaceHeight = capacityHeight;
	return true;
}

bool RenderContext_D3D11::Impl::AcquireBackBuffer()
{
	if (!swapChain)
		return false;

	// Flip-model chains rotate their buffers on every Present: the texture behind
	// index 0 is only the current back buffer for the frame that follows.
	ReleaseBackBufferView();

	if (FAILED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D),
		reinterpret_cast<void**>(&backBufferTexture))) || !backBufferTexture)
	{
		backBufferTexture = nullptr;
		return false;
	}

	// Ordinary windows render into the back buffer; composition windows only
	// draw into it when window opacity has to be applied.
	if (UsesBackBuffer() || compositionMode)
	{
		ID3D11Device* device = D3D11Device::Instance().Device();
		if (device && FAILED(device->CreateRenderTargetView(backBufferTexture, nullptr,
			&backBufferRtv)))
		{
			backBufferRtv = nullptr;
		}
	}
	return true;
}

void RenderContext_D3D11::Impl::ReleaseBackBufferView()
{
	directFrameActive = false;
	if (backBufferRtv)
	{
		backBufferRtv->Release();
		backBufferRtv = nullptr;
	}
	if (backBufferTexture)
	{
		backBufferTexture->Release();
		backBufferTexture = nullptr;
	}
}

void RenderContext_D3D11::Impl::ReleaseSwapChain()
{
	ReleaseBackBufferView();

	if (compositionVisual)
	{
		compositionVisual->SetContent(nullptr);
		compositionVisual->SetEffect(nullptr);
		compositionVisual->Release();
		compositionVisual = nullptr;
	}
	if (compositionEffect)
	{
		compositionEffect->Release();
		compositionEffect = nullptr;
	}
	if (compositionTarget)
	{
		compositionTarget->SetRoot(nullptr);
		compositionTarget->Release();
		compositionTarget = nullptr;
	}
	if (compositionDevice)
	{
		compositionDevice->Release();
		compositionDevice = nullptr;
	}
	compositionMode = false;
	compositionOpacity = -1.0f;

	if (swapChain)
	{
		swapChain->Release();
		swapChain = nullptr;
	}
	swapWidth = 0;
	swapHeight = 0;
	swapFlipModel = false;
}

bool RenderContext_D3D11::Impl::IsCaptureProtected() const
{
	return QueryDisplayAffinity(hostWindow) != WDA_NONE;
}

void RenderContext_D3D11::Impl::QueryDrawOffset(int& offsetX, int& offsetY,
	int& targetWidth, int& targetHeight) const
{
	offsetX = 0;
	offsetY = 0;
	targetWidth = width;
	targetHeight = height;

	if (!IsCaptureProtected() || !hostWindow || !::IsWindow(hostWindow))
		return;
	// 最小化时窗口矩形是 -32000 一类的占位值，不能用来算偏移
	if (::IsIconic(hostWindow))
		return;

	RECT window = {};
	RECT client = {};
	if (!::GetWindowRect(hostWindow, &window) || !::GetClientRect(hostWindow, &client))
		return;

	POINT clientOrigin = { 0, 0 };
	::ClientToScreen(hostWindow, &clientOrigin);

	const int windowWidth = static_cast<int>(window.right - window.left);
	const int windowHeight = static_cast<int>(window.bottom - window.top);
	const int clientWidth = static_cast<int>(client.right - client.left);
	const int clientHeight = static_cast<int>(client.bottom - client.top);

	// 客户区原点相对窗口原点的偏移就是这层非客户区边框的厚度；偏出去的部分正好被
	// DWM 的受保护路径漏掉，把它加回绘制坐标即可抵消。
	const int left = clientOrigin.x - window.left;
	const int top = clientOrigin.y - window.top;
	if (left < 0 || top < 0 || windowWidth <= 0 || windowHeight <= 0 ||
		windowWidth > kMaxTargetSize || windowHeight > kMaxTargetSize ||
		left + clientWidth > windowWidth || top + clientHeight > windowHeight)
	{
		// 取不到可靠的非客户区厚度：放弃补偿，保持未受保护时的行为
		return;
	}

	offsetX = left;
	offsetY = top;
	targetWidth = windowWidth;
	targetHeight = windowHeight;
}

bool RenderContext_D3D11::Impl::EnsureSwapChain()
{
	if (!hostWindow || !::IsWindow(hostWindow))
		return false;

	const LONG_PTR exStyle = ::GetWindowLongPtrW(hostWindow, GWL_EXSTYLE);
	if ((exStyle & WS_EX_LAYERED) != 0)
		return false;

	// A window without a redirection surface is composed by DirectComposition;
	// it needs a composition swap chain instead of a window swap chain.
	if ((exStyle & WS_EX_NOREDIRECTIONBITMAP) != 0)
		return EnsureCompositionSwapChain();

	// 显示亲和性（防截屏）一切换，DWM 就改走“受保护内容”的合成路径：该路径不应用
	// 自定义非客户区（WM_NCCALCSIZE 内缩）的偏移，会按整窗合成缓冲，画面因此整体
	// 偏 (-left,-top)。系统不为这次切换发送任何消息，只能每帧查一次。
	// 抵消办法：受保护时把缓冲扩到整窗、内容按边框厚度平移；恢复后回到客户区缓冲。
	const DWORD affinity = QueryDisplayAffinity(hostWindow);

	int offsetX = 0;
	int offsetY = 0;
	int targetWidth = 0;
	int targetHeight = 0;
	QueryDrawOffset(offsetX, offsetY, targetWidth, targetHeight);
	drawOffsetX = offsetX;
	drawOffsetY = offsetY;
	bufferWidth = targetWidth;
	bufferHeight = targetHeight;

	if (swapChain && (affinity != swapAffinity ||
		swapOffsetX != offsetX || swapOffsetY != offsetY))
	{
		ReleaseSwapChain();
	}

	if (compositionMode)
		ReleaseSwapChain();

	if (swapChain)
	{
		if (swapWidth == targetWidth && swapHeight == targetHeight)
			return true;

		ReleaseBackBufferView();
		if (SUCCEEDED(swapChain->ResizeBuffers(0, static_cast<UINT>(targetWidth),
			static_cast<UINT>(targetHeight), DXGI_FORMAT_UNKNOWN, 0)))
		{
			swapWidth = targetWidth;
			swapHeight = targetHeight;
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

	bool allowFlipModel = true;
	wchar_t legacyValue[8] = {};
	if (::GetEnvironmentVariableW(L"DUILIB_D3D11_LEGACY_SWAP", legacyValue,
		_countof(legacyValue)) > 0 && legacyValue[0] == L'1')
	{
		allowFlipModel = false;
	}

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
		// DXGI_SWAP_EFFECT_DISCARD：Win7 没有 flip 模型；受保护内容窗口也走这里，
		// 仍由 GPU 呈现，只是经重定向表面交给 DWM。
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
	swapAffinity = affinity;
	swapOffsetX = offsetX;
	swapOffsetY = offsetY;
	swapWidth = targetWidth;
	swapHeight = targetHeight;
	if (!AcquireBackBuffer())
	{
		ReleaseSwapChain();
		return false;
	}
	return true;
}

bool RenderContext_D3D11::Impl::EnsureCompositionSwapChain()
{
	if (!hostWindow || !::IsWindow(hostWindow))
		return false;
	if (!D3D11Device::Instance().SupportsComposition())
		return false;

	// 合成（无重定向表面）路径不走受保护内容的偏移补偿：缓冲就是客户区
	bufferWidth = width;
	bufferHeight = height;
	drawOffsetX = 0;
	drawOffsetY = 0;

	ID3D11Device* d3dDevice = D3D11Device::Instance().Device();
	if (!d3dDevice)
		return false;

	if (compositionMode && swapChain)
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
	else if (swapChain)
	{
		ReleaseSwapChain();
	}

	if (!compositionDevice)
	{
		compositionDevice = D3D11Device::Instance().CreateCompositionDevice();
		if (!compositionDevice)
			return false;
		if (FAILED(compositionDevice->CreateTargetForHwnd(hostWindow, TRUE, &compositionTarget)) ||
			!compositionTarget)
		{
			ReleaseSwapChain();
			return false;
		}
		if (FAILED(compositionDevice->CreateVisual(&compositionVisual)) || !compositionVisual)
		{
			ReleaseSwapChain();
			return false;
		}
		if (SUCCEEDED(compositionDevice->CreateEffectGroup(&compositionEffect)) &&
			compositionEffect)
		{
			compositionVisual->SetEffect(compositionEffect);
		}
	}

	IDXGIFactory2* factory2 = GetDXGIFactory2(d3dDevice);
	if (!factory2)
	{
		ReleaseSwapChain();
		return false;
	}

	DXGI_SWAP_CHAIN_DESC1 description{};
	description.Width = static_cast<UINT>(width);
	description.Height = static_cast<UINT>(height);
	description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	description.SampleDesc.Count = 1;
	description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	description.BufferCount = 2;
	description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
	description.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
	description.Scaling = DXGI_SCALING_STRETCH;

	IDXGISwapChain1* chain = nullptr;
	const HRESULT created = factory2->CreateSwapChainForComposition(d3dDevice,
		&description, nullptr, &chain);
	factory2->Release();
	if (FAILED(created) || !chain)
	{
		ReleaseSwapChain();
		return false;
	}

	swapChain = chain;
	compositionMode = true;
	swapWidth = width;
	swapHeight = height;
	swapFlipModel = true;

	if (FAILED(compositionVisual->SetContent(chain)) ||
		FAILED(compositionTarget->SetRoot(compositionVisual)) ||
		FAILED(compositionDevice->Commit()))
	{
		ReleaseSwapChain();
		return false;
	}

	if (!AcquireBackBuffer())
	{
		ReleaseSwapChain();
		return false;
	}
	return true;
}

bool RenderContext_D3D11::Impl::PresentToWindow(BYTE windowAlpha)
{
	if (!hostWindow || !d3dReady || width <= 0 || height <= 0)
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return false;

	// The frame was rendered straight into the swap-chain back buffer; presenting
	// it needs no copy. Window opacity for composition windows is applied by the
	// DirectComposition effect below, not by re-blitting the frame.
	if (!BeginFrame())
		return false;
	if (sampleCount > 1 && msaaTexture)
		context->ResolveSubresource(backBufferTexture, 0, msaaTexture, 0,
			DXGI_FORMAT_B8G8R8A8_UNORM);

	if (compositionMode && compositionEffect)
	{
		const float opacity = static_cast<float>(windowAlpha) / 255.0f;
		if (opacity != compositionOpacity)
		{
			compositionEffect->SetOpacity(opacity);
			compositionOpacity = opacity;
		}
	}

	// The swap chain cannot be presented while its back buffer is still bound as
	// a render target.
	context->OMSetRenderTargets(0, nullptr, nullptr);
	ID3D11ShaderResourceView* nullView = nullptr;
	context->PSSetShaderResources(0, 1, &nullView);

	const HRESULT result = swapChain->Present(0, 0);
	if (compositionMode && compositionDevice)
		compositionDevice->Commit();
	directFrameActive = false;

	if (result == DXGI_STATUS_OCCLUDED)
		return true;
	if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET)
	{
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
	return SubmitVertices(quad, pipeline.psTexture, source->contentSrv, pipeline.samplerClamp,
		draw, pipeline.blendPremultiplied, pipeline.depthDisabled, 0);
}

bool RenderContext_D3D11::Impl::Resize(int newWidth, int newHeight)
{
	if (newWidth <= 0)
		newWidth = 1;
	if (newHeight <= 0)
		newHeight = 1;
	if (newWidth > kMaxTargetSize)
		newWidth = kMaxTargetSize;
	if (newHeight > kMaxTargetSize)
		newHeight = kMaxTargetSize;

	const bool sizeChanged = newWidth != width || newHeight != height;

	// Unchanged size with working surfaces: Window::Paint keeps its dirty rect.
	if (!sizeChanged && d3dReady && surfacesInteractive == interactiveResize)
		return false;

	if (sizeChanged)
	{
		directFrameActive = false;
		width = newWidth;
		height = newHeight;
		// 缺省（未受保护、非窗口上下文）：缓冲就是客户区，无偏移
		bufferWidth = width;
		bufferHeight = height;
		drawOffsetX = 0;
		drawOffsetY = 0;
		clip = ClipState();
		clip.bounds = UiRect(0, 0, width, height);
		clipStack.clear();
		saveStack.clear();
		windowOrg = CPoint(0, 0);
	}

	// Reuses the current GPU surfaces whenever the new size fits them, so an
	// interactive resize does not destroy and recreate them for every WM_SIZE.
	CreateD3D();
	if (!d3dReady)
	{
		ReleaseD3D();
		return sizeChanged;
	}

	ClearTargets();
	return true;
}

bool RenderContext_D3D11::Impl::ClearTargets(const UiRect& rcDirty)
{
	if (!d3dReady)
		return false;
	if (UsesBackBuffer() && !BeginFrame())
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return false;

	// Ordinary windows clear the MSAA target or the back buffer directly;
	// composition and cache contexts clear the offscreen color target.
	ID3D11RenderTargetView* targets[2] = { nullptr, nullptr };
	UINT targetCount = 0;
	if (UsesBackBuffer())
	{
		if (msaaRtv)
			targets[targetCount++] = msaaRtv;
		else if (backBufferRtv)
			targets[targetCount++] = backBufferRtv;
	}
	else
	{
		if (contentRtv)
			targets[targetCount++] = contentRtv;
		if (msaaRtv)
			targets[targetCount++] = msaaRtv;
	}

	const float clearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	// 带偏移的缓冲要把边框也清掉（首次和每帧整清），所以有偏移就整缓冲清。
	const bool fullClear = drawOffsetX != 0 || drawOffsetY != 0 ||
		rcDirty.IsRectEmpty() ||
		(rcDirty.left <= 0 && rcDirty.top <= 0 &&
		 rcDirty.right >= bufferWidth && rcDirty.bottom >= bufferHeight);

	bool partialCleared = true;
	if (fullClear)
	{
		for (UINT i = 0; i < targetCount; ++i)
			context->ClearRenderTargetView(targets[i], clearColor);
	}
	else
	{
		UiRect rc = rcDirty;
		rc.left = (std::max)(static_cast<int>(rc.left), 0);
		rc.top = (std::max)(static_cast<int>(rc.top), 0);
		rc.right = (std::min)(static_cast<int>(rc.right), bufferWidth);
		rc.bottom = (std::min)(static_cast<int>(rc.bottom), bufferHeight);
		if (rc.right <= rc.left || rc.bottom <= rc.top)
			return true;

		ID3D11DeviceContext1* context1 = nullptr;
		if (SUCCEEDED(context->QueryInterface(__uuidof(ID3D11DeviceContext1),
			reinterpret_cast<void**>(&context1))) && context1)
		{
			D3D11_RECT rect = { rc.left, rc.top, rc.right, rc.bottom };
			for (UINT i = 0; i < targetCount; ++i)
				context1->ClearView(targets[i], clearColor, &rect, 1);
			context1->Release();
		}
		else
		{
			// Very old runtimes: ClearRenderTargetView has no rectangle form.
			// Window::Paint checks SupportsPartialClear() and falls back to a
			// full repaint when this path is needed.
			for (UINT i = 0; i < targetCount; ++i)
				context->ClearRenderTargetView(targets[i], clearColor);
			partialCleared = false;
		}
	}

	if (dsv)
		context->ClearDepthStencilView(dsv, D3D11_CLEAR_STENCIL, 1.0f, 0);

	return partialCleared;
}

void RenderContext_D3D11::Impl::Clear(const UiRect& rcDirty)
{
	ClearTargets(rcDirty);
}

bool RenderContext_D3D11::Impl::ReadPixels(const UiRect& rc, BYTE* destination,
	int destinationStride) const
{
	if (!d3dReady || !destination || destinationStride <= 0)
		return false;
	if (UsesBackBuffer())
	{
		// The last presented back buffer stays alive until the next frame starts,
		// so ReadPixels after Present() still returns the visible frame. During a
		// frame it is the buffer currently being drawn into.
		if (!backBufferTexture || !backBufferRtv)
			return false;
	}
	else if (!contentTexture)
	{
		return false;
	}

	UiRect area = rc;
	area.left = (std::max)(static_cast<int>(area.left), 0);
	area.top = (std::max)(static_cast<int>(area.top), 0);
	area.right = (std::min)(static_cast<int>(area.right), width);
	area.bottom = (std::min)(static_cast<int>(area.bottom), height);
	if (IsRectEmpty(area))
		return false;
	// 受保护时缓冲是整窗、内容按边框厚度平移过，读回像素要按同一位移取
	area.Offset(drawOffsetX, drawOffsetY);
	area.left = (std::max)(static_cast<int>(area.left), 0);
	area.top = (std::max)(static_cast<int>(area.top), 0);
	area.right = (std::min)(static_cast<int>(area.right), bufferWidth);
	area.bottom = (std::min)(static_cast<int>(area.bottom), bufferHeight);
	if (IsRectEmpty(area))
		return false;
	const int rowBytes = area.GetWidth() * 4;
	if (destinationStride < rowBytes)
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	ID3D11Device* device = D3D11Device::Instance().Device();
	if (!context || !device)
		return false;

	ID3D11Texture2D* source = contentTexture;
	if (UsesBackBuffer())
	{
		source = backBufferTexture;
	}
	else if (sampleCount > 1 && msaaTexture)
	{
		context->ResolveSubresource(contentTexture, 0, msaaTexture, 0,
			DXGI_FORMAT_B8G8R8A8_UNORM);
	}

	// The source texture must not be bound for output while it is copied.
	context->OMSetRenderTargets(0, nullptr, nullptr);
	ID3D11ShaderResourceView* nullView = nullptr;
	context->PSSetShaderResources(0, 1, &nullView);

	if (stagingTexture && (stagingWidth < bufferWidth || stagingHeight < bufferHeight))
	{
		stagingTexture->Release();
		stagingTexture = nullptr;
		stagingWidth = 0;
		stagingHeight = 0;
	}
	if (!stagingTexture)
	{
		D3D11_TEXTURE2D_DESC stagingDescription{};
		stagingDescription.Width = static_cast<UINT>(bufferWidth);
		stagingDescription.Height = static_cast<UINT>(bufferHeight);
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
			return false;
		}
		stagingWidth = width;
		stagingHeight = height;
	}

	const D3D11_BOX box = { static_cast<UINT>(area.left), static_cast<UINT>(area.top), 0,
		static_cast<UINT>(area.right), static_cast<UINT>(area.bottom), 1 };
	context->CopySubresourceRegion(stagingTexture, 0, 0, 0, 0, source, 0, &box);

	D3D11_MAPPED_SUBRESOURCE mapped{};
	if (FAILED(context->Map(stagingTexture, 0, D3D11_MAP_READ, 0, &mapped)))
		return false;

	bool copied = false;
	if (mapped.pData && mapped.RowPitch >= static_cast<UINT>(area.GetWidth() * 4))
	{
		for (int y = 0; y < area.GetHeight(); ++y)
		{
			::memcpy(destination + static_cast<size_t>(y) * destinationStride,
				static_cast<const BYTE*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch,
				static_cast<size_t>(rowBytes));
		}
		copied = true;
	}
	context->Unmap(stagingTexture, 0);
	return copied;
}

bool RenderContext_D3D11::Impl::DrawPixels(const UiRect& rcDest, const UiRect& rcSource,
	const BYTE* pixels, int imageWidth, int imageHeight, int stride, bool alphaChannel, BYTE fade)
{
	if (!pixels || imageWidth <= 0 || imageHeight <= 0 || stride < imageWidth * 4)
		return false;
	if (IsRectEmpty(rcDest))
		return false;

	UiRect source = rcSource;
	if (source.IsRectEmpty())
		source = UiRect(0, 0, imageWidth, imageHeight);
	source.left = (std::max)(static_cast<int>(source.left), 0);
	source.top = (std::max)(static_cast<int>(source.top), 0);
	source.right = (std::min)(static_cast<int>(source.right), imageWidth);
	source.bottom = (std::min)(static_cast<int>(source.bottom), imageHeight);
	if (IsRectEmpty(source))
		return false;

	if (!d3dReady)
		return false;

	ID3D11ShaderResourceView* view = GetPixelTexture(imageWidth, imageHeight);
	if (!view)
		return false;

	ID3D11DeviceContext* context = D3D11Device::Instance().Context();
	if (!context)
		return false;

	// Update the cached texture with this frame's pixels. The texture must not be
	// bound as a shader resource while it is updated.
	ID3D11ShaderResourceView* nullView = nullptr;
	context->PSSetShaderResources(0, 1, &nullView);

	const auto found = pixelCache.find((static_cast<uint64_t>(imageWidth) << 32) |
		static_cast<uint32_t>(imageHeight));
	if (found == pixelCache.end() || !found->second.texture)
		return false;

	const bool needsOpaqueCopy = !alphaChannel;
	std::vector<BYTE> opaque;
	const BYTE* upload = pixels;
	int uploadStride = stride;
	if (needsOpaqueCopy)
	{
		opaque.resize(static_cast<size_t>(imageWidth) * imageHeight * 4);
		uploadStride = imageWidth * 4;
		for (int y = 0; y < imageHeight; ++y)
		{
			BYTE* row = opaque.data() + static_cast<size_t>(y) * uploadStride;
			::memcpy(row, pixels + static_cast<size_t>(y) * stride, static_cast<size_t>(uploadStride));
			for (int x = 0; x < imageWidth; ++x)
				row[x * 4 + 3] = 255;
		}
		upload = opaque.data();
	}

	context->UpdateSubresource(found->second.texture, 0, nullptr, upload,
		static_cast<UINT>(uploadStride), 0);

	if (!BeginDraw())
		return false;

	const float u0 = static_cast<float>(source.left) / imageWidth;
	const float v0 = static_cast<float>(source.top) / imageHeight;
	const float u1 = static_cast<float>(source.right) / imageWidth;
	const float v1 = static_cast<float>(source.bottom) / imageHeight;

	std::vector<Vertex> quad = BuildQuadVertices(rcDest, u0, v0, u1, v1);
	D3D11DrawConstants draw{};
	draw.color[0] = draw.color[1] = draw.color[2] = draw.color[3] = 1.0f;
	draw.opacity = static_cast<float>(fade) / 255.0f;

	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	return SubmitVertices(quad, pipeline.psTexture, view, pipeline.samplerClamp, draw,
		pipeline.blendPremultiplied, pipeline.depthDisabled, 0);
}

void RenderContext_D3D11::Impl::ApplyFrameConstants()
{
	D3D11FrameConstants constants{};
	// 受保护内容窗口：内容整体平移 (drawOffsetX, drawOffsetY)，裁剪形状也要跟着平移
	constants.originX = static_cast<float>(drawOffsetX - windowOrg.x);
	constants.originY = static_cast<float>(drawOffsetY - windowOrg.y);
	constants.targetWidth = static_cast<float>(bufferWidth);
	constants.targetHeight = static_cast<float>(bufferHeight);

	const size_t count = std::min<size_t>(clip.shapes.size(), kMaxClipShapes);
	constants.clipCount = static_cast<UINT>(count);
	for (size_t i = 0; i < count; ++i)
	{
		const ClipShape& shape = clip.shapes[i];
		constants.clipGeometry[i].center[0] = shape.centerX + drawOffsetX;
		constants.clipGeometry[i].center[1] = shape.centerY + drawOffsetY;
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
	viewport.Width = static_cast<float>(bufferWidth);
	viewport.Height = static_cast<float>(bufferHeight);
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	context->RSSetViewports(1, &viewport);

	// 客户区坐标的裁剪区平移到缓冲坐标（受保护时整窗缓冲有 (drawOffsetX, drawOffsetY) 的位移）
	UiRect bounds = clip.hasClip ? clip.bounds : UiRect(0, 0, width, height);
	int left = bounds.left + drawOffsetX;
	int top = bounds.top + drawOffsetY;
	int right = bounds.right + drawOffsetX;
	int bottom = bounds.bottom + drawOffsetY;

	left = std::max(0, left - 1);
	top = std::max(0, top - 1);
	right = std::min(bufferWidth, right + 1);
	bottom = std::min(bufferHeight, bottom + 1);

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

void RenderContext_D3D11::Impl::SetTarget(ID3D11RenderTargetView* rtv,
	ID3D11DepthStencilView* depthView, int targetWidth, int targetHeight, bool fullScissor)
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
	if (!BeginFrame())
		return;
	ID3D11RenderTargetView* target = MainRtv();
	if (!target)
		return;
	SetTarget(target, dsv, bufferWidth, bufferHeight, false);
	ApplyFrameConstants();
	ApplyViewportAndScissor();
}

bool RenderContext_D3D11::Impl::BeginDraw()
{
	if (!d3dReady || width <= 0 || height <= 0)
		return false;
	if (!BeginFrame())
		return false;

	ID3D11RenderTargetView* target = MainRtv();
	if (!target)
		return false;
	SetTarget(target, dsv, bufferWidth, bufferHeight, false);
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
	SubmitVertices(vertices, pipeline.psSolid, nullptr, pipeline.samplerClamp,
		MakeDrawConstants(color, fade), pipeline.blendPremultiplied, pipeline.depthDisabled, 0);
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
	SubmitVertices(coverVertices, pipeline.psSolid, nullptr, pipeline.samplerClamp,
		MakeDrawConstants(color, fade), pipeline.blendPremultiplied,
		pipeline.stencilCoverNonZero, 0);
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
}

bool RenderContext_D3D11::Impl::GetImageTexture(const IImageSource* image, int frame,
	bool alphaChannel, ID3D11ShaderResourceView** view, int& imageWidth, int& imageHeight)
{
	*view = nullptr;
	imageWidth = 0;
	imageHeight = 0;
	if (!image || !d3dReady)
		return false;

	const unsigned int currentGeneration = GlobalManager::GetResourceGeneration();
	if (currentGeneration != imageGeneration)
	{
		ReleaseImageCache();
		imageGeneration = currentGeneration;
	}

	if (frame < 0 || frame >= image->GetFrameCount())
		return false;

	imageWidth = image->GetFrameWidth(frame);
	imageHeight = image->GetFrameHeight(frame);
	const int sourceStride = image->GetFrameStride(frame);
	const BYTE* pixels = image->GetFramePixels(frame);
	if (imageWidth <= 0 || imageHeight <= 0 || !pixels || sourceStride < imageWidth * 4)
		return false;
	if (static_cast<size_t>(imageWidth) * static_cast<size_t>(imageHeight) >
		static_cast<size_t>(64) * 1024 * 1024)
	{
		return false;
	}

	const auto key = std::make_tuple(image, frame, alphaChannel);
	auto found = imageCache.find(key);
	if (found != imageCache.end())
	{
		*view = found->second.view;
		return true;
	}

	const bool needsOpaqueCopy = !alphaChannel;
	std::vector<BYTE> opaque;
	UINT sourcePitch = static_cast<UINT>(sourceStride);
	const BYTE* upload = pixels;
	if (needsOpaqueCopy)
	{
		opaque.resize(static_cast<size_t>(imageWidth) * imageHeight * 4);
		sourcePitch = static_cast<UINT>(imageWidth) * 4;
		for (int y = 0; y < imageHeight; ++y)
		{
			BYTE* row = opaque.data() + static_cast<size_t>(y) * sourcePitch;
			::memcpy(row, pixels + static_cast<size_t>(y) * sourceStride, sourcePitch);
			for (int x = 0; x < imageWidth; ++x)
				row[x * 4 + 3] = 255;
		}
		upload = opaque.data();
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
	initial.pSysMem = upload;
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
		ReleaseImageCache();

	ImageEntry entry;
	entry.texture = texture;
	entry.view = textureView;
	entry.width = imageWidth;
	entry.height = imageHeight;
	imageCache[key] = entry;

	*view = textureView;
	return true;
}

ID3D11ShaderResourceView* RenderContext_D3D11::Impl::GetPixelTexture(int imageWidth, int imageHeight)
{
	if (imageWidth <= 0 || imageHeight <= 0)
		return nullptr;

	const uint64_t key = (static_cast<uint64_t>(imageWidth) << 32) |
		static_cast<uint32_t>(imageHeight);
	auto found = pixelCache.find(key);
	if (found != pixelCache.end())
		return found->second.view;

	if (pixelCache.size() >= kMaxPixelEntries)
		ReleasePixelCache();

	ID3D11Device* device = D3D11Device::Instance().Device();
	if (!device)
		return nullptr;

	D3D11_TEXTURE2D_DESC description{};
	description.Width = static_cast<UINT>(imageWidth);
	description.Height = static_cast<UINT>(imageHeight);
	description.MipLevels = 1;
	description.ArraySize = 1;
	description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
	description.SampleDesc.Count = 1;
	description.Usage = D3D11_USAGE_DEFAULT;
	description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

	ID3D11Texture2D* texture = nullptr;
	if (FAILED(device->CreateTexture2D(&description, nullptr, &texture)))
		return nullptr;

	D3D11_SHADER_RESOURCE_VIEW_DESC viewDescription{};
	viewDescription.Format = description.Format;
	viewDescription.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	viewDescription.Texture2D.MipLevels = 1;

	ID3D11ShaderResourceView* view = nullptr;
	if (FAILED(device->CreateShaderResourceView(texture, &viewDescription, &view)))
	{
		texture->Release();
		return nullptr;
	}

	PixelEntry entry;
	entry.texture = texture;
	entry.view = view;
	entry.width = imageWidth;
	entry.height = imageHeight;
	pixelCache[key] = entry;
	return view;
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
}

void RenderContext_D3D11::Impl::DrawImageInternal(const UiRect& rcPaint,
	const IImageSource* image, int frame, bool alphaChannel,
	const UiRect& rcImageDest, const UiRect& rcImageSource, UiRect rcCorners,
	bool dpiScale, BYTE uFade, bool xtiled, bool ytiled, bool fullxtiled,
	bool fullytiled, int nTiledMargin)
{
	UiRect intersection;
	if (!::IntersectRect(&intersection, &rcImageDest, &rcPaint))
		return;

	ID3D11ShaderResourceView* view = nullptr;
	int imageWidth = 0;
	int imageHeight = 0;
	if (!GetImageTexture(image, frame, alphaChannel, &view, imageWidth, imageHeight))
		return;

	if (!BeginDraw())
		return;

	float opacity = static_cast<float>(uFade) / 255.0f;

	UiRect dpiCorners = rcCorners;
	DpiManager::GetInstance()->ScaleRect(dpiCorners);
	if (dpiScale)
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
			DrawImagePiece(middleDest, middleSource, imageWidth, imageHeight, view, opacity);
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
					DrawImagePiece(tileDest, tileSource, imageWidth, imageHeight, view, opacity);
				}
			}
		}
	}

	auto drawPiece = [&](LONG destLeft, LONG destTop, LONG destRight, LONG destBottom,
		LONG sourceLeft, LONG sourceTop, LONG sourceRight, LONG sourceBottom) {
		UiRect dest(destLeft, destTop, destRight, destBottom);
		if (::IntersectRect(&intersection, &rcPaint, &dest))
		{
			UiRect source(sourceLeft, sourceTop, sourceRight, sourceBottom);
			DrawImagePiece(dest, source, imageWidth, imageHeight, view, opacity);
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

void RenderContext_D3D11::Impl::SetClipShape(const UiRect& rc, bool round,
	int roundWidth, int roundHeight, bool push)
{
	if (push)
		clipStack.push_back(clip);

	// Clips are device space and do not move when the window origin changes
	// afterwards.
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
}

void RenderContext_D3D11::Impl::SaveState()
{
	SavedState state;
	state.clip = clip;
	state.clipStack = clipStack;
	state.windowOrg = windowOrg;
	state.transparent = transparent;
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
}

// ---------------------------------------------------------------------------
// Public context forwarding
// ---------------------------------------------------------------------------

RenderContext_D3D11::RenderContext_D3D11()
	: impl_(new Impl())
{
}

RenderContext_D3D11::~RenderContext_D3D11() = default;

void RenderContext_D3D11::SetHostWindow(HWND hWnd)
{
	if (impl_->hostWindow == hWnd)
		return;

	impl_->ReleaseSwapChain();
	// The target strategy (back buffer vs offscreen) depends on the window
	// style; recreate the surfaces for the new host.
	impl_->ReleaseD3D();
	impl_->hostWindow = hWnd;
}

bool RenderContext_D3D11::PresentToWindow(const UiRect& dirtyRect, BYTE windowAlpha)
{
	(void)dirtyRect;
	return impl_->PresentToWindow(windowAlpha);
}

bool RenderContext_D3D11::DrawCachedContent(const UiRect& dst, IRenderContext* source,
	const UiRect& src, BYTE alpha)
{
	RenderContext_D3D11* d3dSource = dynamic_cast<RenderContext_D3D11*>(source);
	if (!d3dSource)
		return false;

	return impl_->DrawCachedContent(dst, d3dSource->impl_.get(), src, alpha);
}

bool RenderContext_D3D11::Resize(int width, int height)
{
	return impl_->Resize(width, height);
}

void RenderContext_D3D11::SetInteractiveResize(bool bInteractive)
{
	if (impl_->interactiveResize == bInteractive)
		return;

	impl_->interactiveResize = bInteractive;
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

bool RenderContext_D3D11::RequiresFullRepaint() const
{
	// A DISCARD swap chain (Windows 7) leaves the new back buffer undefined;
	// only a flip-model chain can reuse the previous frame's pixels.
	// 带偏移的缓冲（受保护内容窗口）每帧整窗重绘：缓冲要整块清掉（含边框），且
	// 换链那一帧的尺寸/偏移都对不上，不能只补脏区。
	if (!impl_->UsesBackBuffer())
		return false;
	const bool chainOffset = impl_->swapOffsetX != 0 || impl_->swapOffsetY != 0;
	const bool switching = impl_->IsCaptureProtected() != chainOffset;
	return !impl_->swapFlipModel || chainOffset || switching;
}

int RenderContext_D3D11::GetBackBufferAge() const
{
	// Flip-model chains use two buffers: the current back buffer was presented
	// two frames ago. 带偏移的缓冲和换链那一帧都按 0 处理，避免按轮换规则补绘。
	const bool chainOffset = impl_->swapOffsetX != 0 || impl_->swapOffsetY != 0;
	const bool switching = impl_->IsCaptureProtected() != chainOffset;
	return impl_->UsesBackBuffer() && impl_->swapFlipModel && !chainOffset && !switching
		? 2 : 0;
}

std::unique_ptr<IRenderContext> RenderContext_D3D11::Clone()
{
	std::unique_ptr<RenderContext_D3D11> clone(new RenderContext_D3D11());
	if (impl_->width > 0 && impl_->height > 0)
	{
		clone->Resize(impl_->width, impl_->height);
		clone->SetRenderTransparent(impl_->transparent);
		clone->impl_->DrawCachedContent(UiRect(0, 0, impl_->width, impl_->height),
			impl_.get(), UiRect(0, 0, impl_->width, impl_->height), 255);
	}
	return clone;
}

bool RenderContext_D3D11::ReadPixels(const UiRect& rc, BYTE* destination,
	int destinationStride) const
{
	return impl_->ReadPixels(rc, destination, destinationStride);
}

bool RenderContext_D3D11::DrawPixels(const UiRect& rcDest, const UiRect& rcSource,
	const BYTE* pixels, int width, int height, int stride,
	bool alphaChannel, BYTE uFade)
{
	return impl_->DrawPixels(rcDest, rcSource, pixels, width, height, stride, alphaChannel, uFade);
}

int RenderContext_D3D11::GetWidth()
{
	return impl_->width;
}

int RenderContext_D3D11::GetHeight()
{
	return impl_->height;
}

void RenderContext_D3D11::ClearAlpha(const UiRect& rcDirty, int alpha)
{
	if (!impl_->BeginDraw())
		return;

	UiRect area = rcDirty;
	if (area.IsRectEmpty())
		area = UiRect(0, 0, impl_->width, impl_->height);
	if (area.IsRectEmpty())
		return;

	// Clearing alpha only: write transparent black with the requested alpha.
	const DWORD color = static_cast<DWORD>(static_cast<BYTE>(alpha)) << 24;
	std::vector<Vertex> vertices = BuildQuadVertices(area, 0.0f, 0.0f, 0.0f, 0.0f);
	impl_->SubmitVertices(vertices, D3D11Device::Instance().Pipeline().psSolid, nullptr,
		D3D11Device::Instance().Pipeline().samplerClamp, impl_->MakeDrawConstants(color, 255),
		D3D11Device::Instance().Pipeline().blendDisabled,
		D3D11Device::Instance().Pipeline().depthDisabled, 0);
}

void RenderContext_D3D11::RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding, int alpha)
{
	(void)alpha;
	if (!impl_->BeginDraw())
		return;
	if (rcDirty.IsRectEmpty())
		return;

	const int left = (std::max)(static_cast<int>(rcDirty.left) + static_cast<int>(rcShadowPadding.left), static_cast<int>(rcDirty.left));
	const int right = (std::min)(static_cast<int>(rcDirty.right) - static_cast<int>(rcShadowPadding.right), static_cast<int>(rcDirty.right));
	const int top = (std::max)(static_cast<int>(rcDirty.top) + static_cast<int>(rcShadowPadding.top), static_cast<int>(rcDirty.top));
	const int bottom = (std::min)(static_cast<int>(rcDirty.bottom) - static_cast<int>(rcShadowPadding.bottom), static_cast<int>(rcDirty.bottom));

	// Force the interior alpha to opaque while the shadow padding corners stay
	// untouched. The two bands form the same union as ClearAlpha/RestoreAlpha.
	auto drawAlpha = [&](const UiRect& band) {
		if (band.IsRectEmpty())
			return;
		std::vector<Vertex> vertices = BuildQuadVertices(band, 0.0f, 0.0f, 0.0f, 0.0f);
		impl_->SubmitVertices(vertices, D3D11Device::Instance().Pipeline().psSolid, nullptr,
			D3D11Device::Instance().Pipeline().samplerClamp,
			impl_->MakeDrawConstants(0xFFFFFFFF, 255),
			D3D11Device::Instance().Pipeline().blendAlphaOnly,
			D3D11Device::Instance().Pipeline().depthDisabled, 0);
	};

	if (right > left)
		drawAlpha(UiRect(left, rcDirty.top, right, rcDirty.bottom));
	if (bottom > top)
		drawAlpha(UiRect(rcDirty.left, top, rcDirty.right, bottom));
}

void RenderContext_D3D11::RestoreAlpha(const UiRect& rcDirty, const UiRect& rcShadowPadding)
{
	RestoreAlpha(rcDirty, rcShadowPadding, 255);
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
	return old;
}

CPoint RenderContext_D3D11::SetWindowOrg(CPoint ptOffset)
{
	CPoint old = impl_->windowOrg;
	impl_->windowOrg = ptOffset;
	return old;
}

CPoint RenderContext_D3D11::GetWindowOrg() const
{
	return impl_->windowOrg;
}

void RenderContext_D3D11::SetClip(const UiRect& rc)
{
	impl_->SetClipShape(rc, false, 0, 0, true);
}

void RenderContext_D3D11::SetRoundClip(const UiRect& rc, int width, int height)
{
	impl_->SetClipShape(rc, true, width, height, true);
}

void RenderContext_D3D11::ClearClip()
{
	if (!impl_->clipStack.empty())
	{
		impl_->clip = impl_->clipStack.back();
		impl_->clipStack.pop_back();
	}
	else
	{
		impl_->clip = ClipState();
		impl_->clip.bounds = UiRect(0, 0, impl_->width, impl_->height);
	}
}

void RenderContext_D3D11::DrawImage(const UiRect& rcPaint, const IImageSource* image, int frame,
	bool bAlphaChannel, const UiRect& rcImageDest, const UiRect& rcImageSource, UiRect rcCorners,
	bool bBitmapDpiScale, BYTE uFade, bool xtiled, bool ytiled,
	bool fullxtiled, bool fullytiled, int nTiledMargin)
{
	impl_->DrawImageInternal(rcPaint, image, frame, bAlphaChannel, rcImageDest, rcImageSource,
		rcCorners, bBitmapDpiScale, uFade, xtiled, ytiled, fullxtiled, fullytiled, nTiledMargin);
}

void RenderContext_D3D11::DrawImageRotated(const UiRect& rcPaint, const IImageSource* image,
	int frame, const UiRect& rcDest, float angleDegrees, bool bAlphaChannel, BYTE uFade)
{
	UiRect intersection;
	if (!::IntersectRect(&intersection, &rcDest, &rcPaint))
		return;
	if (IsRectEmpty(rcDest))
		return;

	ID3D11ShaderResourceView* view = nullptr;
	int imageWidth = 0;
	int imageHeight = 0;
	if (!impl_->GetImageTexture(image, frame, bAlphaChannel, &view, imageWidth, imageHeight))
		return;
	if (!impl_->BeginDraw())
		return;

	std::vector<Vertex> quad = BuildRotatedQuadVertices(rcDest, angleDegrees, 0.0f, 0.0f, 1.0f, 1.0f);
	D3D11DrawConstants draw{};
	draw.color[0] = draw.color[1] = draw.color[2] = draw.color[3] = 1.0f;
	draw.opacity = static_cast<float>(uFade) / 255.0f;

	const D3D11Pipeline& pipeline = D3D11Device::Instance().Pipeline();
	impl_->SubmitVertices(quad, pipeline.psTexture, view, pipeline.samplerClamp, draw,
		pipeline.blendPremultiplied, pipeline.depthDisabled, 0);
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

	const FontSpec& spec = GlobalManager::GetFontSpec(strFontId);
	D3D11TextFormat format;
	format.family = spec.family;
	format.emSize = static_cast<float>(spec.pixelSize);
	format.weight = spec.weight;
	format.italic = spec.italic;
	format.underline = spec.underline;
	format.strikeout = spec.strikeout;

	const bool singleLine = (uStyle & DT_SINGLELINE) != 0;
	const bool ellipsis = (uStyle & DT_END_ELLIPSIS) != 0;
	int maxWidth = rc.GetWidth();
	if (maxWidth < 0)
		maxWidth = 0;

	D3D11TextLayout layout;
	if (!textEngine->Layout(strText, format, uStyle, maxWidth, ellipsis, bLineLimit, layout))
		return;

	ClipState savedClip;
	bool clipChanged = false;
	if ((uStyle & DT_NOCLIP) == 0)
	{
		savedClip = impl_->clip;
		impl_->SetClipShape(rc, false, 0, 0, false);
		clipChanged = true;
	}

	if (!impl_->BeginDraw())
	{
		if (clipChanged)
			impl_->clip = savedClip;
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

	float lineTop = static_cast<float>(top);
	for (size_t lineIndex = 0; lineIndex < layout.lines.size(); ++lineIndex)
	{
		const D3D11TextLine& line = layout.lines[lineIndex];
		float baseline = lineTop + line.baseline;
		if (bLineLimit && baseline + layout.descent > rc.bottom + 1)
			break;

		int lineX = rc.left;
		if ((uStyle & DT_CENTER) != 0)
			lineX = rc.left + (rc.GetWidth() - static_cast<int>(line.width + 0.5f)) / 2;
		else if ((uStyle & DT_RIGHT) != 0)
			lineX = rc.right - static_cast<int>(line.width + 0.5f);

		for (const D3D11TextGlyph& character : line.glyphs)
		{
			D3D11Glyph glyph;
			if (!textEngine->GetGlyph(character.face, character.index, glyph) || glyph.width <= 0)
				continue;

			if (glyph.page != currentPage)
			{
				flushBatch();
				currentPage = glyph.page;
			}

			int left = lineX + static_cast<int>(character.x + 0.5f) + glyph.offsetX;
			int topPosition = static_cast<int>(baseline + 0.5f) + glyph.offsetY;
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

			if (layout.underline)
			{
				int underlineY = static_cast<int>(baseline + layout.underlineOffset + 0.5f);
				UiRect underline(static_cast<LONG>(lineX), underlineY,
					static_cast<LONG>(lineX + line.width),
					underlineY + static_cast<int>(layout.underlineThickness + 0.5f));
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
				int strikeY = static_cast<int>(baseline + layout.strikeoutOffset + 0.5f);
				UiRect strike(static_cast<LONG>(lineX), strikeY,
					static_cast<LONG>(lineX + line.width),
					strikeY + static_cast<int>(layout.strikeoutThickness + 0.5f));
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

		lineTop += layout.lineHeight;
	}

	flushBatch();

	if (clipChanged)
		impl_->clip = savedClip;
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

	const FontSpec& spec = GlobalManager::GetFontSpec(strFontId);
	D3D11TextFormat format;
	format.family = spec.family;
	format.emSize = static_cast<float>(spec.pixelSize);
	format.weight = spec.weight;
	format.italic = spec.italic;
	format.underline = spec.underline;
	format.strikeout = spec.strikeout;

	int maxWidth = width == DUI_NOSET_VALUE ? 0 : width;
	D3D11TextLayout layout;
	if (!textEngine->Layout(strText, format, uStyle, maxWidth, false, false, layout))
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
	impl_->FillPathStencil(d3dPath->GetContours(), winding, d3dBrush->ColorValue(), 255,
		nullptr, 0, 0);
}

void RenderContext_D3D11::DrawBoxShadow(const UiRect& rc, const CSize& roundSize,
	const CPoint& cpOffset, int nBlurRadius, int nBlurSize, int nSpreadSize,
	DWORD dwColor, bool bExclude)
{
	impl_->DrawBoxShadowInternal(rc, roundSize, cpOffset, nBlurRadius, nBlurSize,
		nSpreadSize, dwColor, bExclude);
}

} // namespace ui

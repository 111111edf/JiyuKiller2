#ifndef UI_RENDER_D3D11_DEVICE_H_
#define UI_RENDER_D3D11_DEVICE_H_

#pragma once

#include <d3d11.h>
#include <dxgi.h>
#include "Render/D3D11/D3D11Composition.h"
#include <memory>
#include <mutex>
#include <string>

namespace ui
{

class D3D11TextEngine;

struct D3D11ClipGeometry
{
	float center[2] = { 0.0f, 0.0f };
	float half[2] = { 0.0f, 0.0f };
};

struct D3D11ClipRadius
{
	float radius[2] = { 0.0f, 0.0f };
	float round = 0.0f;
	float pad = 0.0f;
};

struct D3D11FrameConstants
{
	float originX = 0.0f;
	float originY = 0.0f;
	float targetWidth = 1.0f;
	float targetHeight = 1.0f;
	UINT clipCount = 0;
	UINT pad[3] = { 0, 0, 0 };
	// Matches the HLSL cbuffer layout: eight float4 center/half vectors followed
	// by eight float4 radius/round vectors.
	D3D11ClipGeometry clipGeometry[8];
	D3D11ClipRadius clipRadius[8];
};

struct D3D11DrawConstants
{
	float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float opacity = 1.0f;
	float pad[3] = { 0.0f, 0.0f, 0.0f };
};

struct D3D11PassConstants
{
	float a[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float b[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float c[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float d[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
};

struct D3D11Pipeline
{
	ID3D11VertexShader* vsMain = nullptr;
	ID3D11PixelShader* psSolid = nullptr;
	ID3D11PixelShader* psTexture = nullptr;
	ID3D11PixelShader* psGlyph = nullptr;
	ID3D11PixelShader* psCopy = nullptr;
	ID3D11PixelShader* psShadowRing = nullptr;
	ID3D11PixelShader* psBlurH = nullptr;
	ID3D11PixelShader* psBlurV = nullptr;

	ID3D11InputLayout* inputLayout = nullptr;

	ID3D11Buffer* cbFrame = nullptr;
	ID3D11Buffer* cbDraw = nullptr;
	ID3D11Buffer* cbPass = nullptr;

	ID3D11BlendState* blendPremultiplied = nullptr;
	ID3D11BlendState* blendDisabled = nullptr;
	ID3D11BlendState* blendNoColor = nullptr;
	/** Writes the destination alpha only; used by the window alpha fixes. */
	ID3D11BlendState* blendAlphaOnly = nullptr;
	ID3D11RasterizerState* rasterizer = nullptr;

	ID3D11DepthStencilState* depthDisabled = nullptr;
	ID3D11DepthStencilState* stencilMarkInvert = nullptr;
	ID3D11DepthStencilState* stencilMarkIncr = nullptr;
	ID3D11DepthStencilState* stencilMarkDecr = nullptr;
	ID3D11DepthStencilState* stencilCoverEvenOdd = nullptr;
	ID3D11DepthStencilState* stencilCoverNonZero = nullptr;

	ID3D11SamplerState* samplerClamp = nullptr;
	ID3D11SamplerState* samplerWrap = nullptr;
};

/**
 * Process wide D3D11 device and pipeline owner.
 *
 * The device is deliberately not tied to a swap chain: every render context
 * owns an offscreen render target and presents it through its own swap chain.
 * A single device is shared by every render context of the process.
 */
class D3D11Device
{
public:
	static D3D11Device& Instance();

	/** Creates the device, compiles shaders and creates pipeline state. */
	bool Initialize();

	/** Returns true when Initialize() already succeeded. */
	bool IsReady() const { return ready_; }

	/** Releases every device resource. Contexts must be destroyed first. */
	void Shutdown();

	ID3D11Device* Device() const { return device_; }
	ID3D11DeviceContext* Context() const { return context_; }
	UINT SampleCount() const { return sampleCount_; }
	const D3D11Pipeline& Pipeline() const { return pipeline_; }

	D3D11TextEngine* TextEngine() const { return textEngine_.get(); }

	/** Uploads the per draw call constants and binds the three constant buffers. */
	void SetFrameConstants(const D3D11FrameConstants& constants);
	void SetDrawConstants(const D3D11DrawConstants& constants);
	void SetPassConstants(const D3D11PassConstants& constants);

	/**
	 * True when this system exposes DirectComposition for the device, i.e. the
	 * backend can present a per-pixel alpha window without a redirection
	 * surface. Windows 7 has no DirectComposition and returns false.
	 */
	bool SupportsComposition();

	/**
	 * Creates a DirectComposition device for the rendering device. The caller
	 * owns the returned object. Returns NULL when composition is unavailable.
	 */
	IDCompositionDevice* CreateCompositionDevice();

	/** For diagnostics: last initialization error. */
	const std::wstring& GetLastError() const { return lastError_; }

	/**
	 * Bumped whenever the shared immediate context state is reset (ClearState in
	 * a context's ReleaseD3D). Contexts cache pipeline state across draws; the
	 * cache is device-wide, so it must be re-applied when this changes.
	 */
	unsigned int StateSerial() const { return stateSerial_; }
	void InvalidateDeviceState();

private:
	D3D11Device() = default;
	~D3D11Device();
	D3D11Device(const D3D11Device&) = delete;
	D3D11Device& operator=(const D3D11Device&) = delete;

	bool CreateDevice();
	bool CreatePipeline();
	bool CompileShader(const char* entry, const char* target, ID3DBlob** blob);
	void ReleasePipeline();
	void SetError(const std::wstring& error);

private:
	std::mutex mutex_;
	bool attempted_ = false;
	bool ready_ = false;

	ID3D11Device* device_ = nullptr;
	ID3D11DeviceContext* context_ = nullptr;
	UINT sampleCount_ = 1;

	D3D11Pipeline pipeline_;
	std::unique_ptr<D3D11TextEngine> textEngine_;
	std::wstring lastError_;

	// The draw constant buffer only has to be uploaded when its content actually
	// changes; consecutive quads of the same control (and glyph batches) usually
	// share the same color/opacity.
	D3D11DrawConstants lastDrawConstants_{};
	bool drawConstantsValid_ = false;
	unsigned int stateSerial_ = 0;

	bool compositionChecked_ = false;
	bool compositionSupported_ = false;
};

} // namespace ui

#endif // UI_RENDER_D3D11_DEVICE_H_

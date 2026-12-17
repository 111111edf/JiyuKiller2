#include "StdAfx.h"

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

#include "Render/D3D11/D3D11Device.h"
#include "Render/D3D11/D3D11Shaders.h"
#include "Render/D3D11/D3D11Text.h"
#include "Base/win32/platform_string_util.h"
#include <d3dcompiler.h>
#include <dcomp.h>
#include <cstring>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

namespace ui
{

namespace
{

typedef HRESULT(WINAPI* D3DCompileFn)(LPCVOID pSrcData, SIZE_T SrcDataSize, LPCSTR pSourceName,
	const D3D_SHADER_MACRO* pDefines, ID3DInclude* pInclude, LPCSTR pEntrypoint, LPCSTR pTarget,
	UINT Flags1, UINT Flags2, ID3DBlob** ppCode, ID3DBlob** ppErrorMsgs);

D3DCompileFn LoadCompiler()
{
	static D3DCompileFn compiler = []() -> D3DCompileFn {
		const wchar_t* candidates[] = {
			L"d3dcompiler_47.dll",
			L"d3dcompiler_46.dll",
			L"d3dcompiler_43.dll",
		};
		for (const wchar_t* name : candidates)
		{
			HMODULE module = ::LoadLibraryW(name);
			if (!module)
				continue;
			auto fn = reinterpret_cast<D3DCompileFn>(::GetProcAddress(module, "D3DCompile"));
			if (fn)
				return fn;
		}
		return nullptr;
	}();
	return compiler;
}

template <typename T>
void SafeRelease(T*& pointer)
{
	if (pointer)
	{
		pointer->Release();
		pointer = nullptr;
	}
}

using DCompositionCreateDeviceFn = HRESULT(WINAPI*)(IDXGIDevice*, REFIID, void**);

DCompositionCreateDeviceFn LoadDCompositionCreateDevice()
{
	static DCompositionCreateDeviceFn function = []() -> DCompositionCreateDeviceFn {
		HMODULE module = ::LoadLibraryW(L"dcomp.dll");
		if (!module)
			return nullptr;
		return reinterpret_cast<DCompositionCreateDeviceFn>(
			::GetProcAddress(module, "DCompositionCreateDevice"));
	}();
	return function;
}

bool CreateConstantBuffer(ID3D11Device* device, UINT size, ID3D11Buffer** buffer)
{
	D3D11_BUFFER_DESC description{};
	description.ByteWidth = size;
	description.Usage = D3D11_USAGE_DYNAMIC;
	description.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	return SUCCEEDED(device->CreateBuffer(&description, nullptr, buffer));
}

} // namespace

D3D11Device& D3D11Device::Instance()
{
	static D3D11Device instance;
	return instance;
}

D3D11Device::~D3D11Device()
{
	Shutdown();
}

bool D3D11Device::Initialize()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (ready_)
		return true;
	if (attempted_)
		return false;

	attempted_ = true;

	if (!CreateDevice())
		return false;

	if (!CreatePipeline())
	{
		ReleasePipeline();
		SafeRelease(device_);
		SafeRelease(context_);
		return false;
	}

	textEngine_.reset(new D3D11TextEngine());
	if (!textEngine_->Initialize())
	{
		textEngine_.reset();
		ReleasePipeline();
		SafeRelease(device_);
		SafeRelease(context_);
		SetError(L"D3D11 text engine initialization failed");
		return false;
	}

	ready_ = true;
	return true;
}

void D3D11Device::Shutdown()
{
	std::lock_guard<std::mutex> lock(mutex_);

	if (textEngine_)
	{
		textEngine_->Shutdown();
		textEngine_.reset();
	}

	ReleasePipeline();
	SafeRelease(device_);
	SafeRelease(context_);
	SafeRelease(context1_);
	context1Checked_ = false;
	ResetImmediateState();

	ready_ = false;
	attempted_ = false;
	sampleCount_ = 1;
	compositionChecked_ = false;
	compositionSupported_ = false;
	++stateSerial_;
	++generation_;
	++frameConstantsSerial_;
}

void D3D11Device::ResetDevice()
{
	std::lock_guard<std::mutex> lock(mutex_);

	if (textEngine_)
	{
		textEngine_->Shutdown();
		textEngine_.reset();
	}

	ReleasePipeline();
	SafeRelease(device_);
	SafeRelease(context_);
	SafeRelease(context1_);
	context1Checked_ = false;
	ResetImmediateState();

	ready_ = false;
	attempted_ = false;
	sampleCount_ = 1;
	compositionChecked_ = false;
	compositionSupported_ = false;
	lastError_.clear();
	++stateSerial_;
	++generation_;
	++frameConstantsSerial_;
}

bool D3D11Device::SupportsComposition()
{
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (compositionChecked_)
			return compositionSupported_;
		compositionChecked_ = true;
	}

	IDCompositionDevice* compositionDevice = CreateCompositionDevice();
	if (!compositionDevice)
		return false;

	compositionDevice->Release();
	{
		std::lock_guard<std::mutex> lock(mutex_);
		compositionSupported_ = true;
	}
	return true;
}

IDCompositionDevice* D3D11Device::CreateCompositionDevice()
{
	if (!Initialize())
		return nullptr;

	DCompositionCreateDeviceFn createDevice = LoadDCompositionCreateDevice();
	if (!createDevice || !device_)
		return nullptr;

	IDXGIDevice* dxgiDevice = nullptr;
	if (FAILED(device_->QueryInterface(__uuidof(IDXGIDevice),
		reinterpret_cast<void**>(&dxgiDevice))) || !dxgiDevice)
		return nullptr;

	IDCompositionDevice* compositionDevice = nullptr;
	const HRESULT result = createDevice(dxgiDevice, __uuidof(IDCompositionDevice),
		reinterpret_cast<void**>(&compositionDevice));
	dxgiDevice->Release();
	if (FAILED(result))
		return nullptr;
	return compositionDevice;
}

bool D3D11Device::CreateDevice()
{
	UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;

	D3D_FEATURE_LEVEL levels[] = {
		D3D_FEATURE_LEVEL_11_1,
		D3D_FEATURE_LEVEL_11_0,
		D3D_FEATURE_LEVEL_10_1,
		D3D_FEATURE_LEVEL_10_0,
	};

	D3D_FEATURE_LEVEL obtained = D3D_FEATURE_LEVEL_10_0;

	auto createDevice = [&](D3D_DRIVER_TYPE driverType) -> HRESULT {
		HRESULT result = ::D3D11CreateDevice(nullptr, driverType, nullptr, flags,
			levels, _countof(levels), D3D11_SDK_VERSION, &device_, &obtained, &context_);
		if (result == E_INVALIDARG)
		{
			// D3D_FEATURE_LEVEL_11_1 is not understood by older runtimes.
			result = ::D3D11CreateDevice(nullptr, driverType, nullptr, flags,
				levels + 1, _countof(levels) - 1, D3D11_SDK_VERSION, &device_, &obtained, &context_);
		}
		return result;
	};

	HRESULT result = createDevice(D3D_DRIVER_TYPE_HARDWARE);
	if (FAILED(result))
	{
		SafeRelease(device_);
		SafeRelease(context_);
		result = createDevice(D3D_DRIVER_TYPE_WARP);
	}

	if (FAILED(result) || !device_ || !context_)
	{
		SetError(L"D3D11CreateDevice failed");
		return false;
	}

	// A single sample fallback is always valid; prefer the highest MSAA level.
	sampleCount_ = 1;
	const UINT candidates[] = { 8, 4, 2 };
	for (UINT candidate : candidates)
	{
		UINT quality = 0;
		if (SUCCEEDED(device_->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, candidate, &quality))
			&& quality > 0)
		{
			sampleCount_ = candidate;
			break;
		}
	}

	return true;
}

bool D3D11Device::CompileShader(const char* entry, const char* target, ID3DBlob** blob)
{
	using namespace nbase::win32;
	D3DCompileFn compiler = LoadCompiler();
	if (!compiler)
	{
		SetError(L"d3dcompiler_47.dll (D3DCompile) is not available");
		return false;
	}

	ID3DBlob* errorBlob = nullptr;
	UINT flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3;
	HRESULT result = compiler(d3d11::kShaderSource, ::strlen(d3d11::kShaderSource),
		"duilib_d3d11", nullptr, nullptr, entry, target, flags, 0, blob, &errorBlob);

	if (FAILED(result))
	{
		std::wstring message = L"shader compile failed: ";
		message += MBCSToUnicode(entry);
		if (errorBlob)
		{
			message += L"\n";
			message += MBCSToUnicode(static_cast<const char*>(errorBlob->GetBufferPointer()));
			errorBlob->Release();
		}
		SetError(message);
		return false;
	}

	if (errorBlob)
		errorBlob->Release();
	return true;
}

bool D3D11Device::CreatePipeline()
{
	ID3DBlob* vertexBlob = nullptr;
	ID3DBlob* pixelBlob = nullptr;

	if (!CompileShader("VSMain", "vs_4_0", &vertexBlob))
		return false;
	// Defensive: a compiler that reports success without returning a blob would
	// otherwise be dereferenced below.
	if (vertexBlob == nullptr)
	{
		SetError(L"vertex shader compiler returned no blob");
		return false;
	}
	if (FAILED(device_->CreateVertexShader(vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(),
		nullptr, &pipeline_.vsMain)))
	{
		SetError(L"CreateVertexShader failed");
		vertexBlob->Release();
		return false;
	}

	D3D11_INPUT_ELEMENT_DESC layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};

	HRESULT result = device_->CreateInputLayout(layout, _countof(layout),
		vertexBlob->GetBufferPointer(), vertexBlob->GetBufferSize(), &pipeline_.inputLayout);
	vertexBlob->Release();
	if (FAILED(result))
	{
		SetError(L"CreateInputLayout failed");
		return false;
	}

	auto createPixelShader = [this, &pixelBlob](const char* entry, ID3D11PixelShader** shader) -> bool {
		if (!CompileShader(entry, "ps_4_0", &pixelBlob))
			return false;
		if (pixelBlob == nullptr)
		{
			SetError(L"pixel shader compiler returned no blob");
			return false;
		}
		HRESULT hr = device_->CreatePixelShader(pixelBlob->GetBufferPointer(), pixelBlob->GetBufferSize(),
			nullptr, shader);
		pixelBlob->Release();
		pixelBlob = nullptr;
		if (FAILED(hr))
		{
			SetError(L"CreatePixelShader failed");
			return false;
		}
		return true;
	};

	if (!createPixelShader("PSSolid", &pipeline_.psSolid) ||
		!createPixelShader("PSTexture", &pipeline_.psTexture) ||
		!createPixelShader("PSGlyph", &pipeline_.psGlyph) ||
		!createPixelShader("PSCopy", &pipeline_.psCopy) ||
		!createPixelShader("PSShadowRing", &pipeline_.psShadowRing) ||
		!createPixelShader("PSBlurHorizontal", &pipeline_.psBlurH) ||
		!createPixelShader("PSBlurVertical", &pipeline_.psBlurV))
	{
		return false;
	}

	if (!CreateConstantBuffer(device_, sizeof(D3D11FrameConstants), &pipeline_.cbFrame) ||
		!CreateConstantBuffer(device_, sizeof(D3D11DrawConstants), &pipeline_.cbDraw) ||
		!CreateConstantBuffer(device_, sizeof(D3D11PassConstants), &pipeline_.cbPass))
	{
		SetError(L"CreateConstantBuffer failed");
		return false;
	}

	D3D11_BLEND_DESC blendDescription{};
	blendDescription.RenderTarget[0].BlendEnable = TRUE;
	blendDescription.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
	blendDescription.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
	blendDescription.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	blendDescription.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	blendDescription.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
	blendDescription.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	blendDescription.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	if (FAILED(device_->CreateBlendState(&blendDescription, &pipeline_.blendPremultiplied)))
	{
		SetError(L"CreateBlendState failed");
		return false;
	}

	blendDescription.RenderTarget[0].BlendEnable = FALSE;
	if (FAILED(device_->CreateBlendState(&blendDescription, &pipeline_.blendDisabled)))
	{
		SetError(L"CreateBlendState failed");
		return false;
	}

	blendDescription.RenderTarget[0].RenderTargetWriteMask = 0;
	if (FAILED(device_->CreateBlendState(&blendDescription, &pipeline_.blendNoColor)))
	{
		SetError(L"CreateBlendState failed");
		return false;
	}

	blendDescription.RenderTarget[0].BlendEnable = TRUE;
	blendDescription.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
	blendDescription.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO;
	blendDescription.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	blendDescription.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
	blendDescription.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALPHA;
	if (FAILED(device_->CreateBlendState(&blendDescription, &pipeline_.blendAlphaOnly)))
	{
		SetError(L"CreateBlendState failed");
		return false;
	}

	D3D11_RASTERIZER_DESC rasterizerDescription{};
	rasterizerDescription.FillMode = D3D11_FILL_SOLID;
	rasterizerDescription.CullMode = D3D11_CULL_NONE;
	rasterizerDescription.FrontCounterClockwise = FALSE;
	rasterizerDescription.DepthClipEnable = TRUE;
	rasterizerDescription.ScissorEnable = TRUE;
	rasterizerDescription.MultisampleEnable = TRUE;
	rasterizerDescription.AntialiasedLineEnable = FALSE;
	if (FAILED(device_->CreateRasterizerState(&rasterizerDescription, &pipeline_.rasterizer)))
	{
		SetError(L"CreateRasterizerState failed");
		return false;
	}

	D3D11_DEPTH_STENCIL_DESC depthDescription{};
	depthDescription.DepthEnable = FALSE;
	depthDescription.StencilEnable = FALSE;
	if (FAILED(device_->CreateDepthStencilState(&depthDescription, &pipeline_.depthDisabled)))
	{
		SetError(L"CreateDepthStencilState failed");
		return false;
	}

	auto createStencilState = [this, &depthDescription](D3D11_STENCIL_OP passOperation,
		D3D11_COMPARISON_FUNC comparison, UINT8 readMask, UINT8 writeMask,
		ID3D11DepthStencilState** state) -> bool {
		depthDescription.DepthEnable = FALSE;
		depthDescription.StencilEnable = TRUE;
		depthDescription.StencilReadMask = readMask;
		depthDescription.StencilWriteMask = writeMask;
		depthDescription.FrontFace.StencilFunc = comparison;
		depthDescription.FrontFace.StencilFailOp = D3D11_STENCIL_OP_KEEP;
		depthDescription.FrontFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
		depthDescription.FrontFace.StencilPassOp = passOperation;
		depthDescription.BackFace = depthDescription.FrontFace;
		return SUCCEEDED(device_->CreateDepthStencilState(&depthDescription, state));
	};

	if (!createStencilState(D3D11_STENCIL_OP_INVERT, D3D11_COMPARISON_ALWAYS, 0xFF, 0xFF,
			&pipeline_.stencilMarkInvert) ||
		!createStencilState(D3D11_STENCIL_OP_INCR, D3D11_COMPARISON_ALWAYS, 0xFF, 0xFF,
			&pipeline_.stencilMarkIncr) ||
		!createStencilState(D3D11_STENCIL_OP_DECR, D3D11_COMPARISON_ALWAYS, 0xFF, 0xFF,
			&pipeline_.stencilMarkDecr) ||
		!createStencilState(D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_NOT_EQUAL, 0x01, 0x00,
			&pipeline_.stencilCoverEvenOdd) ||
		!createStencilState(D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_NOT_EQUAL, 0xFF, 0x00,
			&pipeline_.stencilCoverNonZero))
	{
		SetError(L"CreateDepthStencilState failed");
		return false;
	}

	D3D11_SAMPLER_DESC samplerDescription{};
	samplerDescription.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	samplerDescription.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	samplerDescription.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	samplerDescription.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	samplerDescription.ComparisonFunc = D3D11_COMPARISON_NEVER;
	samplerDescription.MaxLOD = D3D11_FLOAT32_MAX;
	if (FAILED(device_->CreateSamplerState(&samplerDescription, &pipeline_.samplerClamp)))
	{
		SetError(L"CreateSamplerState failed");
		return false;
	}

	samplerDescription.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	samplerDescription.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
	if (FAILED(device_->CreateSamplerState(&samplerDescription, &pipeline_.samplerWrap)))
	{
		SetError(L"CreateSamplerState failed");
		return false;
	}

	return true;
}

void D3D11Device::ReleasePipeline()
{
	D3D11Pipeline& p = pipeline_;
	SafeRelease(p.vsMain);
	SafeRelease(p.psSolid);
	SafeRelease(p.psTexture);
	SafeRelease(p.psGlyph);
	SafeRelease(p.psCopy);
	SafeRelease(p.psShadowRing);
	SafeRelease(p.psBlurH);
	SafeRelease(p.psBlurV);
	SafeRelease(p.inputLayout);
	SafeRelease(p.cbFrame);
	SafeRelease(p.cbDraw);
	SafeRelease(p.cbPass);
	SafeRelease(p.blendPremultiplied);
	SafeRelease(p.blendDisabled);
	SafeRelease(p.blendNoColor);
	SafeRelease(p.blendAlphaOnly);
	SafeRelease(p.rasterizer);
	SafeRelease(p.depthDisabled);
	SafeRelease(p.stencilMarkInvert);
	SafeRelease(p.stencilMarkIncr);
	SafeRelease(p.stencilMarkDecr);
	SafeRelease(p.stencilCoverEvenOdd);
	SafeRelease(p.stencilCoverNonZero);
	SafeRelease(p.samplerClamp);
	SafeRelease(p.samplerWrap);
	// The constant buffer is gone; the next upload must not be skipped.
	drawConstantsValid_ = false;
}

void D3D11Device::SetFrameConstants(const D3D11FrameConstants& constants)
{
	if (!context_ || !pipeline_.cbFrame)
		return;

	D3D11_MAPPED_SUBRESOURCE mapped{};
	if (FAILED(context_->Map(pipeline_.cbFrame, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
		return;

	std::memcpy(mapped.pData, &constants, sizeof(constants));
	context_->Unmap(pipeline_.cbFrame, 0);
	context_->VSSetConstantBuffers(0, 1, &pipeline_.cbFrame);
	context_->PSSetConstantBuffers(0, 1, &pipeline_.cbFrame);
	++frameConstantsSerial_;
}

void D3D11Device::InvalidateDeviceState()
{
	++stateSerial_;
	ResetImmediateState();
}

void D3D11Device::ResetImmediateState()
{
	currentRtv_ = nullptr;
	currentDsv_ = nullptr;
	viewportWidth_ = 0;
	viewportHeight_ = 0;
	scissorValid_ = false;
	scissorRect_ = D3D11_RECT{ 0, 0, 0, 0 };
}

void D3D11Device::BindRenderTarget(ID3D11RenderTargetView* rtv, ID3D11DepthStencilView* dsv)
{
	if (!context_)
		return;
	if (currentRtv_ == rtv && currentDsv_ == (rtv ? dsv : nullptr))
		return;

	if (rtv)
		context_->OMSetRenderTargets(1, &rtv, dsv);
	else
		context_->OMSetRenderTargets(0, nullptr, nullptr);
	currentRtv_ = rtv;
	currentDsv_ = rtv ? dsv : nullptr;
}

bool D3D11Device::IsRenderTargetBound(ID3D11RenderTargetView* rtv) const
{
	return rtv != nullptr && currentRtv_ == rtv;
}

void D3D11Device::EnsureViewport(int width, int height)
{
	if (!context_ || width <= 0 || height <= 0)
		return;
	if (viewportWidth_ == width && viewportHeight_ == height)
		return;

	D3D11_VIEWPORT viewport{};
	viewport.Width = static_cast<float>(width);
	viewport.Height = static_cast<float>(height);
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	context_->RSSetViewports(1, &viewport);
	viewportWidth_ = width;
	viewportHeight_ = height;
}

void D3D11Device::SetScissorRect(const D3D11_RECT& rect)
{
	if (!context_)
		return;
	if (scissorValid_ && rect.left == scissorRect_.left && rect.top == scissorRect_.top &&
		rect.right == scissorRect_.right && rect.bottom == scissorRect_.bottom)
	{
		return;
	}
	context_->RSSetScissorRects(1, &rect);
	scissorRect_ = rect;
	scissorValid_ = true;
}

void D3D11Device::InvalidateScissor()
{
	scissorValid_ = false;
}

ID3D11DeviceContext1* D3D11Device::Context1()
{
	if (!context_)
		return nullptr;
	if (!context1Checked_)
	{
		context1Checked_ = true;
		context_->QueryInterface(__uuidof(ID3D11DeviceContext1),
			reinterpret_cast<void**>(&context1_));
	}
	return context1_;
}

void D3D11Device::SetDrawConstants(const D3D11DrawConstants& constants)
{
	if (!context_ || !pipeline_.cbDraw)
		return;

	// Skip the upload when the buffer already holds exactly these values. The
	// comparison is against the actual buffer content, so a draw from another
	// context in between (which changes it) still forces an upload.
	const bool same = drawConstantsValid_ &&
		constants.opacity == lastDrawConstants_.opacity &&
		constants.color[0] == lastDrawConstants_.color[0] &&
		constants.color[1] == lastDrawConstants_.color[1] &&
		constants.color[2] == lastDrawConstants_.color[2] &&
		constants.color[3] == lastDrawConstants_.color[3];
	if (!same)
	{
		D3D11_MAPPED_SUBRESOURCE mapped{};
		if (FAILED(context_->Map(pipeline_.cbDraw, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
			return;

		std::memcpy(mapped.pData, &constants, sizeof(constants));
		context_->Unmap(pipeline_.cbDraw, 0);
		lastDrawConstants_ = constants;
		drawConstantsValid_ = true;
	}

	// Always (re)bind: ClearState or another context may have unbound slot 1.
	context_->PSSetConstantBuffers(1, 1, &pipeline_.cbDraw);
}

void D3D11Device::SetPassConstants(const D3D11PassConstants& constants)
{
	if (!context_ || !pipeline_.cbPass)
		return;

	D3D11_MAPPED_SUBRESOURCE mapped{};
	if (FAILED(context_->Map(pipeline_.cbPass, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
		return;

	std::memcpy(mapped.pData, &constants, sizeof(constants));
	context_->Unmap(pipeline_.cbPass, 0);
	context_->PSSetConstantBuffers(2, 1, &pipeline_.cbPass);
}

void D3D11Device::SetError(const std::wstring& error)
{
	lastError_ = error;
#ifdef _DEBUG
	::OutputDebugStringW(L"[duilib d3d11] ");
	::OutputDebugStringW(error.c_str());
	::OutputDebugStringW(L"\n");
#endif
}

} // namespace ui

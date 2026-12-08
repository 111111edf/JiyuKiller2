#include "StdAfx.h"
#include "Image.h"

#include <wincodec.h>

#pragma comment(lib, "windowscodecs.lib")

namespace ui 
{

namespace
{

struct DecodedFrame
{
	int left = 0;
	int top = 0;
	int width = 0;
	int height = 0;
	int disposal = 0;
	int delayMilliseconds = 0;
	std::vector<BYTE> pixels; // top-down premultiplied BGRA
};

bool ReadMetadataUInt(IWICMetadataQueryReader* reader, const wchar_t* name, UINT& value)
{
	value = 0;
	if (!reader)
		return false;

	PROPVARIANT property;
	PropVariantInit(&property);
	bool found = false;
	if (SUCCEEDED(reader->GetMetadataByName(name, &property)))
	{
		if (property.vt == VT_UI2)
		{
			value = property.uiVal;
			found = true;
		}
		else if (property.vt == VT_UI1)
		{
			value = property.bVal;
			found = true;
		}
	}
	PropVariantClear(&property);
	return found;
}

bool DecodeFrame(IWICImagingFactory* factory, IWICBitmapFrameDecode* frame, DecodedFrame& decoded)
{
	UINT width = 0;
	UINT height = 0;
	frame->GetSize(&width, &height);
	if (width == 0 || height == 0)
		return false;

	decoded.width = static_cast<int>(width);
	decoded.height = static_cast<int>(height);

	IWICMetadataQueryReader* reader = nullptr;
	if (SUCCEEDED(frame->GetMetadataQueryReader(&reader)) && reader)
	{
		UINT value = 0;
		if (ReadMetadataUInt(reader, L"/imgdesc/Left", value))
			decoded.left = static_cast<int>(value);
		if (ReadMetadataUInt(reader, L"/imgdesc/Top", value))
			decoded.top = static_cast<int>(value);
		if (ReadMetadataUInt(reader, L"/grctlext/Disposal", value))
			decoded.disposal = static_cast<int>(value);
		if (ReadMetadataUInt(reader, L"/grctlext/Delay", value))
			decoded.delayMilliseconds = static_cast<int>(value) * 10;
		reader->Release();
	}

	IWICFormatConverter* converter = nullptr;
	if (FAILED(factory->CreateFormatConverter(&converter)) || !converter)
		return false;
	const HRESULT converted = converter->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
		WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
	if (FAILED(converted))
	{
		converter->Release();
		return false;
	}

	decoded.pixels.resize(static_cast<size_t>(width) * height * 4);
	const HRESULT copied = converter->CopyPixels(nullptr, width * 4,
		static_cast<UINT>(decoded.pixels.size()), decoded.pixels.data());
	converter->Release();
	return SUCCEEDED(copied);
}

/** Source-over composite of premultiplied BGRA pixels. */
void BlendPixel(BYTE* destination, const BYTE* source)
{
	const UINT sourceAlpha = source[3];
	if (sourceAlpha == 255 || destination[3] == 0)
	{
		destination[0] = source[0];
		destination[1] = source[1];
		destination[2] = source[2];
		destination[3] = source[3];
		return;
	}
	if (sourceAlpha == 0)
		return;

	const UINT inverse = 255 - sourceAlpha;
	destination[0] = static_cast<BYTE>(source[0] + destination[0] * inverse / 255);
	destination[1] = static_cast<BYTE>(source[1] + destination[1] * inverse / 255);
	destination[2] = static_cast<BYTE>(source[2] + destination[2] * inverse / 255);
	destination[3] = static_cast<BYTE>(sourceAlpha + destination[3] * inverse / 255);
}

void ClearCanvasRect(std::vector<BYTE>& canvas, int canvasWidth, int canvasHeight,
	const DecodedFrame& frame)
{
	for (int y = 0; y < frame.height; ++y)
	{
		const int cy = frame.top + y;
		if (cy < 0 || cy >= canvasHeight)
			continue;
		for (int x = 0; x < frame.width; ++x)
		{
			const int cx = frame.left + x;
			if (cx < 0 || cx >= canvasWidth)
				continue;
			::memset(canvas.data() + (static_cast<size_t>(cy) * canvasWidth + cx) * 4, 0, 4);
		}
	}
}

std::unique_ptr<ImageInfo> DecodeWithFactory(IWICImagingFactory* factory,
	IWICBitmapDecoder* decoder, const std::wstring& strImageFullPath)
{
	UINT frameCount = 0;
	if (FAILED(decoder->GetFrameCount(&frameCount)) || frameCount == 0)
		return nullptr;

	IWICBitmapFrameDecode* firstFrame = nullptr;
	if (FAILED(decoder->GetFrame(0, &firstFrame)) || !firstFrame)
		return nullptr;

	UINT canvasWidth = 0;
	UINT canvasHeight = 0;
	firstFrame->GetSize(&canvasWidth, &canvasHeight);
	firstFrame->Release();
	if (canvasWidth == 0 || canvasHeight == 0)
		return nullptr;

	std::unique_ptr<ImageInfo> imageInfo(new ImageInfo);
	std::vector<BYTE> canvas(static_cast<size_t>(canvasWidth) * canvasHeight * 4, 0);
	std::vector<BYTE> previousCanvas;
	DecodedFrame previous;

	for (UINT i = 0; i < frameCount; ++i)
	{
		IWICBitmapFrameDecode* frame = nullptr;
		if (FAILED(decoder->GetFrame(i, &frame)) || !frame)
			return nullptr;

		DecodedFrame decoded;
		const bool decodedOk = DecodeFrame(factory, frame, decoded);
		frame->Release();
		if (!decodedOk)
			return nullptr;

		if (i > 0)
		{
			if (previous.disposal == 2)
				ClearCanvasRect(canvas, canvasWidth, canvasHeight, previous);
			else if (previous.disposal == 3)
				canvas = previousCanvas;
		}

		if (decoded.disposal == 3)
			previousCanvas = canvas;

		for (int y = 0; y < decoded.height; ++y)
		{
			const int cy = decoded.top + y;
			if (cy < 0 || cy >= static_cast<int>(canvasHeight))
				continue;
			for (int x = 0; x < decoded.width; ++x)
			{
				const int cx = decoded.left + x;
				if (cx < 0 || cx >= static_cast<int>(canvasWidth))
					continue;
				const BYTE* source = decoded.pixels.data() +
					(static_cast<size_t>(y) * decoded.width + x) * 4;
				if (source[3] == 0)
					continue;
				BYTE* destination = canvas.data() +
					(static_cast<size_t>(cy) * canvasWidth + cx) * 4;
				BlendPixel(destination, source);
			}
		}

		imageInfo->AddFramePixels(static_cast<int>(canvasWidth), static_cast<int>(canvasHeight),
			canvas.data(), static_cast<int>(canvasWidth) * 4);
		imageInfo->AddFrameDelay(decoded.delayMilliseconds);

		previous = std::move(decoded);
	}

	imageInfo->nX = static_cast<int>(canvasWidth);
	imageInfo->nY = static_cast<int>(canvasHeight);
	imageInfo->sImageFullPath = strImageFullPath;

	bool hasAlpha = false;
	for (int frame = 0; frame < imageInfo->GetFrameCount() && !hasAlpha; ++frame)
	{
		const BYTE* pixels = imageInfo->GetFramePixels(frame);
		const int stride = imageInfo->GetFrameStride(frame);
		const int height = imageInfo->GetFrameHeight(frame);
		for (int y = 0; y < height && !hasAlpha; ++y)
		{
			const BYTE* row = pixels + static_cast<size_t>(y) * stride;
			for (int x = 0; x < imageInfo->GetFrameWidth(frame); ++x)
			{
				if (row[x * 4 + 3] != 255)
				{
					hasAlpha = true;
					break;
				}
			}
		}
	}
	imageInfo->SetAlpha(hasAlpha);

	return imageInfo;
}

/** COM scope for decoding on threads that did not initialize COM themselves. */
class ComScope
{
public:
	ComScope()
	{
		hr_ = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		owned_ = hr_ == S_OK;
	}

	~ComScope()
	{
		if (owned_)
			::CoUninitialize();
	}

private:
	HRESULT hr_ = E_FAIL;
	bool owned_ = false;
};

bool CreateImagingFactory(IWICImagingFactory** factory)
{
	*factory = nullptr;
	// CLSID_WICImagingFactory is the version independent class id available
	// since Windows 7.
	const HRESULT hr = ::CoCreateInstance(CLSID_WICImagingFactory, nullptr,
		CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory));
	return SUCCEEDED(hr) && *factory != nullptr;
}

} // namespace

ImageInfo::ImageInfo()
{
}

ImageInfo::~ImageInfo()
{
}

void ImageInfo::AddFramePixels(int width, int height, const BYTE* pixels, int stride)
{
	if (!pixels || width <= 0 || height <= 0 || stride < width * 4)
		return;

	Frame frame;
	frame.width = width;
	frame.height = height;
	frame.stride = width * 4;
	frame.pixels.resize(static_cast<size_t>(frame.stride) * height);
	for (int y = 0; y < height; ++y)
	{
		::memcpy(frame.pixels.data() + static_cast<size_t>(y) * frame.stride,
			pixels + static_cast<size_t>(y) * stride, static_cast<size_t>(frame.stride));
	}
	m_frames.push_back(std::move(frame));
}

void ImageInfo::AddFrameDelay(int milliseconds)
{
	m_frameDelays.push_back(milliseconds);
}

int ImageInfo::GetFrameCount() const
{
	return static_cast<int>(m_frames.size());
}

int ImageInfo::GetFrameWidth(int frame) const
{
	if (frame < 0 || frame >= static_cast<int>(m_frames.size()))
		return 0;
	return m_frames[frame].width;
}

int ImageInfo::GetFrameHeight(int frame) const
{
	if (frame < 0 || frame >= static_cast<int>(m_frames.size()))
		return 0;
	return m_frames[frame].height;
}

int ImageInfo::GetFrameStride(int frame) const
{
	if (frame < 0 || frame >= static_cast<int>(m_frames.size()))
		return 0;
	return m_frames[frame].stride;
}

const BYTE* ImageInfo::GetFramePixels(int frame) const
{
	if (frame < 0 || frame >= static_cast<int>(m_frames.size()))
		return nullptr;
	return m_frames[frame].pixels.data();
}

bool ImageInfo::IsGif()
{
	return m_frames.size() > 1;
}

int ImageInfo::GetInterval(int nIndex)
{
	if (GetFrameCount() <= 1)
		return 0;
	if (nIndex < 0 || nIndex >= static_cast<int>(m_frameDelays.size()))
		return 0;

	int interval = m_frameDelays[nIndex];
	if (interval < 30) {
		interval = 100;
	}
	else if (interval < 50) {
		interval = 50;
	}
	return interval;
}

std::unique_ptr<ImageInfo> ImageInfo::LoadImage(const std::wstring& strImageFullPath)
{
	if (SvgUtil::IsSvgFile(strImageFullPath))
		return SvgUtil::LoadSvg(strImageFullPath);
	return LoadImageFromFile(strImageFullPath);
}

std::unique_ptr<ImageInfo> ImageInfo::LoadImage(HGLOBAL hGlobal, const std::wstring& strImageFullPath)
{
	if (SvgUtil::IsSvgFile(strImageFullPath))
		return SvgUtil::LoadSvg(hGlobal, strImageFullPath);

	if (hGlobal == NULL)
		return nullptr;

	IStream* stream = NULL;
	GlobalLock(hGlobal);
	if (FAILED(::CreateStreamOnHGlobal(hGlobal, FALSE, &stream)) || stream == nullptr)
	{
		GlobalUnlock(hGlobal);
		return nullptr;
	}
	std::unique_ptr<ImageInfo> imageInfo = LoadImageFromStream(stream, strImageFullPath);
	stream->Release();
	GlobalUnlock(hGlobal);
	return imageInfo;
}

std::unique_ptr<ImageInfo> ImageInfo::LoadImageFromFile(const std::wstring& strImageFullPath)
{
	ComScope com;
	IWICImagingFactory* factory = nullptr;
	if (!CreateImagingFactory(&factory))
		return nullptr;

	IWICBitmapDecoder* decoder = nullptr;
	const HRESULT opened = factory->CreateDecoderFromFilename(strImageFullPath.c_str(), nullptr,
		GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder);
	if (FAILED(opened) || !decoder)
	{
		factory->Release();
		return nullptr;
	}

	std::unique_ptr<ImageInfo> imageInfo = DecodeWithFactory(factory, decoder, strImageFullPath);
	decoder->Release();
	factory->Release();
	return imageInfo;
}

std::unique_ptr<ImageInfo> ImageInfo::LoadImageFromStream(IStream* stream,
	const std::wstring& strImageFullPath)
{
	if (!stream)
		return nullptr;

	ComScope com;
	IWICImagingFactory* factory = nullptr;
	if (!CreateImagingFactory(&factory))
		return nullptr;

	IWICBitmapDecoder* decoder = nullptr;
	const HRESULT opened = factory->CreateDecoderFromStream(stream, nullptr,
		WICDecodeMetadataCacheOnLoad, &decoder);
	if (FAILED(opened) || !decoder)
	{
		factory->Release();
		return nullptr;
	}

	std::unique_ptr<ImageInfo> imageInfo = DecodeWithFactory(factory, decoder, strImageFullPath);
	decoder->Release();
	factory->Release();
	return imageInfo;
}
ImageAttribute::ImageAttribute()
{
	Init();
}

void ImageAttribute::Init()
{
	simageString.clear();
	sImageName.clear();
	bFade = 0xFF;
	bTiledX = false;
	bFullTiledX = true;
	bTiledY = false;
	bFullTiledY = true;
	nTiledMargin = 0;
	rcDest.left = rcDest.top = rcDest.right = rcDest.bottom = DUI_NOSET_VALUE;
	rcSource.left = rcSource.top = rcSource.right = rcSource.bottom = DUI_NOSET_VALUE;
	rcCorner.left = rcCorner.top = rcCorner.right = rcCorner.bottom = 0;
	nPlayCount = -1;
}

void ImageAttribute::SetImageString(const std::wstring& strImageString)
{
	Init();
	simageString = strImageString;
	sImageName = strImageString;
	ModifyAttribute(*this, strImageString);
}

void ImageAttribute::ModifyAttribute(ImageAttribute& imageAttribute, const std::wstring& strImageString)
{
	std::wstring sItem;
	std::wstring sValue;
	LPTSTR pstr = NULL;
	bool bScaleDest = true;

	LPCTSTR pStrImage = strImageString.c_str();
	while (*pStrImage != _T('\0')) {
		sItem.clear();
		sValue.clear();
		while (*pStrImage > _T('\0') && *pStrImage <= _T(' ')) pStrImage = ::CharNext(pStrImage);
		while (*pStrImage != _T('\0') && *pStrImage != _T('=') && *pStrImage > _T(' ')) {
			LPTSTR pstrTemp = ::CharNext(pStrImage);
			while (pStrImage < pstrTemp) {
				sItem += *pStrImage++;
			}
		}
		while (*pStrImage > _T('\0') && *pStrImage <= _T(' ')) pStrImage = ::CharNext(pStrImage);
		if (*pStrImage++ != _T('=')) break;
		while (*pStrImage > _T('\0') && *pStrImage <= _T(' ')) pStrImage = ::CharNext(pStrImage);
		if (*pStrImage++ != _T('\'')) break;
		while (*pStrImage != _T('\0') && *pStrImage != _T('\'')) {
			LPTSTR pstrTemp = ::CharNext(pStrImage);
			while (pStrImage < pstrTemp) {
				sValue += *pStrImage++;
			}
		}
		if (*pStrImage++ != _T('\'')) break;
		if (!sValue.empty()) {
			if (sItem == _T("file") || sItem == _T("res")) {
				imageAttribute.sImageName = sValue;
			}
			else if (sItem == _T("destscale")) {
				bScaleDest = (_tcscmp(sValue.c_str(), _T("true")) == 0);
			}
			else if (sItem == _T("dest")) {
				imageAttribute.rcDest.left = _tcstol(sValue.c_str(), &pstr, 10);  ASSERT(pstr);
				imageAttribute.rcDest.top = _tcstol(pstr + 1, &pstr, 10);    ASSERT(pstr);
				imageAttribute.rcDest.right = _tcstol(pstr + 1, &pstr, 10);  ASSERT(pstr);
				imageAttribute.rcDest.bottom = _tcstol(pstr + 1, &pstr, 10); ASSERT(pstr);

				if (bScaleDest)
					DpiManager::GetInstance()->ScaleRect(imageAttribute.rcDest);
			}
			else if (sItem == _T("source")) {
				imageAttribute.rcSource.left = _tcstol(sValue.c_str(), &pstr, 10);  ASSERT(pstr);
				imageAttribute.rcSource.top = _tcstol(pstr + 1, &pstr, 10);    ASSERT(pstr);
				imageAttribute.rcSource.right = _tcstol(pstr + 1, &pstr, 10);  ASSERT(pstr);
				imageAttribute.rcSource.bottom = _tcstol(pstr + 1, &pstr, 10); ASSERT(pstr);
			}
			else if (sItem == _T("corner")) {
				imageAttribute.rcCorner.left = _tcstol(sValue.c_str(), &pstr, 10);  ASSERT(pstr);
				imageAttribute.rcCorner.top = _tcstol(pstr + 1, &pstr, 10);    ASSERT(pstr);
				imageAttribute.rcCorner.right = _tcstol(pstr + 1, &pstr, 10);  ASSERT(pstr);
				imageAttribute.rcCorner.bottom = _tcstol(pstr + 1, &pstr, 10); ASSERT(pstr);
			}
			else if (sItem == _T("fade")) {
				imageAttribute.bFade = (BYTE)_tcstoul(sValue.c_str(), &pstr, 10);
			}
			else if (sItem == _T("xtiled")) {
				imageAttribute.bTiledX = (_tcscmp(sValue.c_str(), _T("true")) == 0);
			}
			else if (sItem == _T("fullxtiled")) {
				imageAttribute.bFullTiledX = (_tcscmp(sValue.c_str(), _T("true")) == 0);
			}
			else if (sItem == _T("ytiled")) {
				imageAttribute.bTiledY = (_tcscmp(sValue.c_str(), _T("true")) == 0);
			}
			else if (sItem == _T("fullytiled")) {
				imageAttribute.bFullTiledY = (_tcscmp(sValue.c_str(), _T("true")) == 0);
			}
			else if (sItem == _T("tiledmargin")) {
				imageAttribute.nTiledMargin = _tcstol(sValue.c_str(), &pstr, 10); ASSERT(pstr);
			}
			else if (sItem == _T("playcount"))
			{
				imageAttribute.nPlayCount = _tcstol(sValue.c_str(), &pstr, 10);  ASSERT(pstr);
			}
		}
		if (*pStrImage++ != _T(' ')) break;
	}
}


Image::Image() :
	imageAttribute(),
	imageCache(),
	m_nCurrentFrame(0),
	m_bPlaying(false),
	m_nCycledCount(0)
{

}

void Image::SetImageString(const std::wstring& strImageString)
{
	ClearCache();
	imageAttribute.SetImageString(strImageString);
}

void Image::ClearCache()
{
	m_nCurrentFrame = 0;
	m_bPlaying = false;
	imageCache.reset();
	m_nCycledCount = 0;
}

bool Image::IncrementCurrentFrame()
{
	if (!imageCache) {
		return false;
	}
	m_nCurrentFrame++;
	if (m_nCurrentFrame == imageCache->GetFrameCount()) {
		m_nCurrentFrame = 0;
		m_nCycledCount += 1;
	}
	return true;
}

void Image::SetCurrentFrame(int nCurrentFrame)
{
	m_nCurrentFrame = nCurrentFrame;
}

int Image::GetCurrentInterval()
{
	if (!imageCache) {
		return 0;
	}
	return imageCache->GetInterval(m_nCurrentFrame);
}

int Image::GetCurrentFrameIndex()
{
	return m_nCurrentFrame;
}

int Image::GetCycledCount()
{
	return m_nCycledCount;
}

void Image::ClearCycledCount()
{
	m_nCycledCount = 0;
}

bool Image::ContinuePlay()
{
	if (imageAttribute.nPlayCount < 0)
		return true;
	else if (imageAttribute.nPlayCount == 0)
		return m_bPlaying;
	else
		return m_nCycledCount < imageAttribute.nPlayCount;
}

StateImage::StateImage() :
	m_pControl(nullptr),
	m_stateImageMap()
{

}

bool StateImage::HasHotImage()
{
	return !m_stateImageMap[kControlStateHot].imageAttribute.simageString.empty();
}
bool StateImage::HasPushedImage()
{
	return !m_stateImageMap[kControlStatePushed].imageAttribute.simageString.empty();
}

bool StateImage::HasImage()
{
	return !m_stateImageMap[kControlStateNormal].imageAttribute.simageString.empty() ||
		!m_stateImageMap[kControlStateHot].imageAttribute.simageString.empty() ||
		!m_stateImageMap[kControlStatePushed].imageAttribute.simageString.empty() ||
		!m_stateImageMap[kControlStateDisabled].imageAttribute.simageString.empty();
}

bool StateImage::PaintStatusImage(IRenderContext* pRender, ControlStateType stateType, const std::wstring& sImageModify /*= L""*/)
{
	if (m_pControl) {
		// 按下外观淡入淡出：鼠标按在本控件上时，普通图打底、按下图按 pushedAlpha 叠加
		// （0 = 普通外观，255 = 完全按下外观），用于"按下后拖出/拖回控件"的过渡。
		// 必须放在 hot 混合之前：拖出后状态已是 Normal，hot 分支会提前 return。
		bool bFadePush = m_pControl->GetAnimationManager().GetAnimationPlayer(kAnimationPush) != nullptr;
		if (bFadePush && m_pControl->IsMouseDowned()
			&& (stateType == kControlStateNormal || stateType == kControlStatePushed)
			&& !m_stateImageMap[kControlStatePushed].imageAttribute.simageString.empty()) {
			if (!m_stateImageMap[kControlStateNormal].imageAttribute.simageString.empty()) {
				m_pControl->DrawImage(pRender, m_stateImageMap[kControlStateNormal], sImageModify);
			}
			int nPushedAlpha = m_pControl->GetPushedAlpha();
			if (nPushedAlpha > 0) {
				int nPushedFade = m_stateImageMap[kControlStatePushed].imageAttribute.bFade;
				nPushedFade = int(nPushedFade * (double)nPushedAlpha / 255);
				return m_pControl->DrawImage(pRender, m_stateImageMap[kControlStatePushed], sImageModify, nPushedFade);
			}
			return true;
		}

		bool bFadeHot = m_pControl->GetAnimationManager().GetAnimationPlayer(kAnimationHot) != nullptr;
		int nHotAlpha = m_pControl->GetHotAlpha();
		if (bFadeHot) {
			if (stateType == kControlStateNormal || stateType == kControlStateHot) {
				std::wstring strNormalImagePath = m_stateImageMap[kControlStateNormal].imageAttribute.sImageName;
				std::wstring strHotImagePath = m_stateImageMap[kControlStateHot].imageAttribute.sImageName;

				if (strNormalImagePath.empty() || strHotImagePath.empty()
					|| strNormalImagePath != strHotImagePath
					|| !m_stateImageMap[kControlStateNormal].imageAttribute.rcSource.Equal(m_stateImageMap[kControlStateHot].imageAttribute.rcSource)) {

					m_pControl->DrawImage(pRender, m_stateImageMap[kControlStateNormal], sImageModify);
					int nHotFade = m_stateImageMap[kControlStateHot].imageAttribute.bFade;
					nHotFade = int(nHotFade * (double)nHotAlpha / 255);
					return m_pControl->DrawImage(pRender, m_stateImageMap[kControlStateHot], sImageModify, nHotFade);
				}
				else {
					int nNormalFade = m_stateImageMap[kControlStateNormal].imageAttribute.bFade;
					int nHotFade = m_stateImageMap[kControlStateHot].imageAttribute.bFade;
					int nBlendFade = int((1 - (double)nHotAlpha / 255) * nNormalFade + (double)nHotAlpha / 255 * nHotFade);
					return m_pControl->DrawImage(pRender, m_stateImageMap[kControlStateHot], sImageModify, nBlendFade);
				}
			}
		}
	}

	if (stateType == kControlStatePushed && m_stateImageMap[kControlStatePushed].imageAttribute.simageString.empty()) {
		stateType = kControlStateHot;
		m_stateImageMap[kControlStateHot].imageAttribute.bFade = 255;
	}
	if (stateType == kControlStateHot && m_stateImageMap[kControlStateHot].imageAttribute.simageString.empty()) {
		stateType = kControlStateNormal;
	}
	if (stateType == kControlStateDisabled && m_stateImageMap[kControlStateDisabled].imageAttribute.simageString.empty()) {
		stateType = kControlStateNormal;
	}

	return m_pControl->DrawImage(pRender, m_stateImageMap[stateType], sImageModify);
}

Image* StateImage::GetEstimateImage()
{
	Image* pEstimateImage = nullptr;
	if (!m_stateImageMap[kControlStateNormal].imageAttribute.sImageName.empty()){
		pEstimateImage = &m_stateImageMap[kControlStateNormal];
	}
	else if (!m_stateImageMap[kControlStateHot].imageAttribute.sImageName.empty()) {
		pEstimateImage = &m_stateImageMap[kControlStateHot];
	}
	else if (!m_stateImageMap[kControlStatePushed].imageAttribute.sImageName.empty()) {
		pEstimateImage = &m_stateImageMap[kControlStatePushed];
	}
	else if (!m_stateImageMap[kControlStateDisabled].imageAttribute.sImageName.empty()) {
		pEstimateImage = &m_stateImageMap[kControlStateDisabled];
	}

	return pEstimateImage;
}

void StateImage::ClearCache()
{
	auto it = m_stateImageMap.find(kControlStateNormal);
	if (it != m_stateImageMap.end())
	{
		it->second.ClearCache();
	}
	it = m_stateImageMap.find(kControlStateHot);
	if (it != m_stateImageMap.end())
	{
		it->second.ClearCache();
	}
	it = m_stateImageMap.find(kControlStatePushed);
	if (it != m_stateImageMap.end())
	{
		it->second.ClearCache();
	}
	it = m_stateImageMap.find(kControlStateDisabled);
	if (it != m_stateImageMap.end())
	{
		it->second.ClearCache();
	}
}


void StateImageMap::SetControl(Control* control)
{
	m_stateImageMap[kStateImageBk].SetControl(control);
	m_stateImageMap[kStateImageFore].SetControl(control);
	m_stateImageMap[kStateImageSelectedBk].SetControl(control);
	m_stateImageMap[kStateImageSelectedFore].SetControl(control);
}

void StateImageMap::SetImage(StateImageType stateImageType, ControlStateType stateType, const std::wstring& strImagePath)
{
	m_stateImageMap[stateImageType][stateType].SetImageString(strImagePath);
}

std::wstring StateImageMap::GetImagePath(StateImageType stateImageType, ControlStateType stateType)
{
	return m_stateImageMap[stateImageType][stateType].imageAttribute.simageString;
}

bool StateImageMap::HasHotImage()
{
	for (auto& it : m_stateImageMap) {
		if (it.second.HasHotImage()) {
			return true;
		}
	}
	return false;
}
bool StateImageMap::HasPushedImage()
{
	for (auto& it : m_stateImageMap) {
		if (it.second.HasPushedImage()) {
			return true;
		}
	}
	return false;
}

bool StateImageMap::HasImageType(StateImageType stateImageType)
{
	return m_stateImageMap[stateImageType].HasImage();
}

bool StateImageMap::PaintStatusImage(IRenderContext* pRender, StateImageType stateImageType, ControlStateType stateType, const std::wstring& sImageModify /*= L""*/)
{
	auto it = m_stateImageMap.find(stateImageType);
	if (it != m_stateImageMap.end()) {
		return it->second.PaintStatusImage(pRender, stateType, sImageModify);
	}
	return false;
}

Image* StateImageMap::GetEstimateImage(StateImageType stateImageType)
{
	auto it = m_stateImageMap.find(stateImageType);
	if (it != m_stateImageMap.end()) {
		return it->second.GetEstimateImage();
	}
	return nullptr;
}

void StateImageMap::ClearCache()
{
	m_stateImageMap[kStateImageBk].ClearCache();
	m_stateImageMap[kStateImageFore].ClearCache();
	m_stateImageMap[kStateImageSelectedBk].ClearCache();
	m_stateImageMap[kStateImageSelectedFore].ClearCache();
}


StateColorMap::StateColorMap() :
	m_pControl(nullptr),
	m_stateColorMap()
{
}

void StateColorMap::SetControl(Control* control)
{
	m_pControl = control;
}

bool StateColorMap::HasHotColor()
{
	return !m_stateColorMap[kControlStateHot].empty();
}

bool StateColorMap::HasPushedColor()
{
	return !m_stateColorMap[kControlStatePushed].empty();
}

bool StateColorMap::HasColor()
{
	return !m_stateColorMap[kControlStateNormal].empty() ||
		!m_stateColorMap[kControlStateHot].empty() ||
		!m_stateColorMap[kControlStatePushed].empty() ||
		!m_stateColorMap[kControlStateDisabled].empty();
}

void StateColorMap::PaintStatusColor(IRenderContext* pRender, UiRect rcPaint, ControlStateType stateType)
{
	if (m_pControl) {
		// 按下外观淡入淡出：普通色打底、按下色按 pushedAlpha 叠加（放在 hot 混合之前，
		// 因为按下后拖出控件时状态已是 Normal，hot 分支会提前 return）
		bool bFadePush = m_pControl->GetAnimationManager().GetAnimationPlayer(kAnimationPush) != nullptr;
		if (bFadePush && m_pControl->IsMouseDowned()
			&& (stateType == kControlStateNormal || stateType == kControlStatePushed)
			&& !m_stateColorMap[kControlStatePushed].empty()) {
			auto strColor = m_stateColorMap[kControlStateNormal];
			if (!strColor.empty()) {
				pRender->DrawColor(rcPaint, m_pControl->GetWindowColor(strColor));
			}
			int nPushedAlpha = m_pControl->GetPushedAlpha();
			if (nPushedAlpha > 0) {
				pRender->DrawColor(rcPaint, m_pControl->GetWindowColor(m_stateColorMap[kControlStatePushed]), (BYTE)nPushedAlpha);
			}
			return;
		}

		bool bFadeHot = m_pControl->GetAnimationManager().GetAnimationPlayer(kAnimationHot) != nullptr;
		int nHotAlpha = m_pControl->GetHotAlpha();
		if (bFadeHot) {
			if ((stateType == kControlStateNormal || stateType == kControlStateHot)
				&& !m_stateColorMap[kControlStateHot].empty()) {

				auto strColor = m_stateColorMap[kControlStateNormal];
				if (!strColor.empty()) {
					pRender->DrawColor(rcPaint, m_pControl->GetWindowColor(strColor));
				}
				if (nHotAlpha > 0) {
					pRender->DrawColor(rcPaint, m_pControl->GetWindowColor(m_stateColorMap[kControlStateHot]), nHotAlpha);
				}
				return;
			}
		}
	}

	if (stateType == kControlStatePushed && m_stateColorMap[kControlStatePushed].empty()) {
		stateType = kControlStateHot;
	}
	if (stateType == kControlStateHot && m_stateColorMap[kControlStateHot].empty()) {
		stateType = kControlStateNormal;
	}
	if (stateType == kControlStateDisabled && m_stateColorMap[kControlStateDisabled].empty()) {
		stateType = kControlStateNormal;
	}

	auto strColor = m_stateColorMap[stateType];
	if (!strColor.empty()) {
		DWORD color = m_pControl ? m_pControl->GetWindowColor(strColor) : GlobalManager::GetTextColor(strColor);
		pRender->DrawColor(rcPaint, color);
	}
}

}

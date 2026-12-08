#ifndef UI_CORE_IMAGEDECODE_H_
#define UI_CORE_IMAGEDECODE_H_

#pragma once

namespace ui
{

/**
 * Decoded image, stored as backend independent pixel frames.
 *
 * Decoding uses the Windows Imaging Component (WIC) and produces a plain
 * top-down 32bpp BGRA buffer per frame (premultiplied), so render backends do
 * not need any platform image handle. Animated GIF frames are composited onto
 * the canvas with the GIF disposal rules, matching what the previous decoder
 * produced.
 */
class UILIB_API ImageInfo : public IImageSource
{
public:
	ImageInfo();
	~ImageInfo();

	void SetAlpha(bool bAlphaChannel) {	m_bAlphaChannel = bAlphaChannel; }
	bool IsAlpha() { return m_bAlphaChannel; }
	void SetCached(bool bCached) { m_bCached = bCached; }
	bool IsCached() { return m_bCached; }
	void SetSvg(bool svg) { m_bSvg = svg; }
	bool IsSvg() { return m_bSvg; }

	/** Appends one decoded frame; the buffer is copied. */
	void AddFramePixels(int width, int height, const BYTE* pixels, int stride);
	/** Appends the delay (milliseconds) that belongs to the frame just added. */
	void AddFrameDelay(int milliseconds);
	virtual int GetFrameCount() const override;
	bool IsGif();
	int GetInterval(int nIndex); //毫秒为单位

	virtual int GetFrameWidth(int frame) const override;
	virtual int GetFrameHeight(int frame) const override;
	virtual int GetFrameStride(int frame) const override;
	virtual const BYTE* GetFramePixels(int frame) const override;
	virtual bool HasAlpha() const override { return m_bAlphaChannel; }

	static std::unique_ptr<ImageInfo> LoadImage(const std::wstring& strImageFullPath);
	static std::unique_ptr<ImageInfo> LoadImage(HGLOBAL hGlobal, const std::wstring& strImageFullPath);

private:
	struct Frame
	{
		int width = 0;
		int height = 0;
		int stride = 0;
		std::vector<BYTE> pixels;
	};

	static std::unique_ptr<ImageInfo> LoadImageFromFile(const std::wstring& strImageFullPath);
	static std::unique_ptr<ImageInfo> LoadImageFromStream(IStream* stream, const std::wstring& strImageFullPath);

public:
	int nX;
	int nY;
	std::wstring sImageFullPath;

private:
	bool m_bAlphaChannel = false;
	bool m_bCached = false;
	bool m_bSvg = false;
	std::vector<Frame> m_frames;
	std::vector<int> m_frameDelays;
};

struct UILIB_API ImageAttribute
{
public:
	ImageAttribute();

	void Init();
	void SetImageString(const std::wstring& strImageString);
	static void ModifyAttribute(ImageAttribute& imageAttribute, const std::wstring& strImageString);

	std::wstring simageString;
	std::wstring sImageName;
	UiRect rcDest;
	UiRect rcSource;
	UiRect rcCorner;
	BYTE bFade;
	bool bTiledX;
	bool bFullTiledX;
	bool bTiledY;
	bool bFullTiledY;
	int nTiledMargin;
	int nPlayCount;//如果是GIF可以指定播放次数 -1 ：一直播放，缺省值。
};

class UILIB_API Image
{
public:
	Image();

	bool IsValid() { return (bool)imageCache; }
	bool IsPlaying() { return m_bPlaying; }
	void SetPlaying(bool bPlaying) { m_bPlaying = bPlaying; }

	void SetImageString(const std::wstring& strImageString);
	void ClearCache();

	bool IncrementCurrentFrame();
	void SetCurrentFrame(int nCurrentFrame);
	int GetCurrentInterval();
	int GetCurrentFrameIndex();
	int GetCycledCount();
	void ClearCycledCount();
	bool ContinuePlay();
	ImageAttribute imageAttribute;
	std::shared_ptr<ImageInfo> imageCache;

private:
	int m_nCurrentFrame;
	bool m_bPlaying;
	int m_nCycledCount;//播放次数
};

class UILIB_API StateImage
{
public:
	StateImage();

	void SetControl(Control* control) {	m_pControl = control; }
	Image& operator[](ControlStateType stateType) {	return m_stateImageMap[stateType]; }

	bool HasHotImage();
	bool HasPushedImage();
	bool HasImage();
	bool PaintStatusImage(IRenderContext* pRender, ControlStateType stateType, const std::wstring& sImageModify = L"");
	Image* GetEstimateImage();
	void ClearCache();

private:
	Control* m_pControl;
	std::map<ControlStateType, Image> m_stateImageMap;
};

class UILIB_API StateImageMap
{
public:
	StateImageMap()	{ }

	void SetControl(Control* control);

	void SetImage(StateImageType stateImageType, ControlStateType stateType, const std::wstring& strImagePath);
	std::wstring GetImagePath(StateImageType stateImageType, ControlStateType stateType);

	bool HasHotImage();
	bool HasPushedImage();
	bool HasImageType(StateImageType stateImageType);
	bool PaintStatusImage(IRenderContext* pRender, StateImageType stateImageType, ControlStateType stateType, const std::wstring& sImageModify = L"");
	Image* GetEstimateImage(StateImageType stateImageType);

	void ClearCache();

private:
	std::map<StateImageType, StateImage> m_stateImageMap;
};

class UILIB_API StateColorMap
{
public:
	StateColorMap();

	void SetControl(Control* control);
	std::wstring& operator[](ControlStateType stateType) { return m_stateColorMap[stateType]; }

	bool HasHotColor();
	bool HasPushedColor();
	bool HasColor();
	void PaintStatusColor(IRenderContext* pRender, UiRect rcPaint, ControlStateType stateType);

private:
	Control* m_pControl;
	std::map<ControlStateType, std::wstring> m_stateColorMap;
};

} // namespace ui

#endif // UI_CORE_IMAGEDECODE_H_

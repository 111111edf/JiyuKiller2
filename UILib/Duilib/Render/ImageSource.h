#ifndef UI_RENDER_IMAGESOURCE_H_
#define UI_RENDER_IMAGESOURCE_H_

#pragma once

namespace ui
{

/**
 * Simple in-memory IImageSource.
 *
 * Frames are copied on AddFrame so the caller keeps ownership of its buffer.
 * Used by controls and tests that generate pixels instead of decoding a file.
 */
class UILIB_API MemoryImageSource : public IImageSource
{
public:
	/**
	 * Appends one frame. pixels is top-down 32bpp BGRA; stride is in bytes and
	 * may be larger than width * 4.
	 * @return frame index, or -1 for invalid input.
	 */
	int AddFrame(int width, int height, const BYTE* pixels, int stride);
	void Clear();

	void SetHasAlpha(bool hasAlpha) { hasAlpha_ = hasAlpha; }

	virtual int GetFrameCount() const override;
	virtual int GetFrameWidth(int frame) const override;
	virtual int GetFrameHeight(int frame) const override;
	virtual int GetFrameStride(int frame) const override;
	virtual const BYTE* GetFramePixels(int frame) const override;
	virtual bool HasAlpha() const override { return hasAlpha_; }

private:
	struct Frame
	{
		int width = 0;
		int height = 0;
		int stride = 0;
		std::vector<BYTE> pixels;
	};

	bool ValidFrame(int frame) const;

	std::vector<Frame> frames_;
	bool hasAlpha_ = true;
};

} // namespace ui

#endif // UI_RENDER_IMAGESOURCE_H_

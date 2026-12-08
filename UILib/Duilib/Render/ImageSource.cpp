#include "StdAfx.h"

namespace ui
{

int MemoryImageSource::AddFrame(int width, int height, const BYTE* pixels, int stride)
{
	if (!pixels || width <= 0 || height <= 0 || stride < width * 4)
		return -1;

	Frame frame;
	frame.width = width;
	frame.height = height;
	frame.stride = width * 4;
	frame.pixels.resize(static_cast<size_t>(frame.stride) * height);

	const size_t rowBytes = static_cast<size_t>(width) * 4;
	for (int y = 0; y < height; ++y)
	{
		::memcpy(frame.pixels.data() + static_cast<size_t>(y) * frame.stride,
			pixels + static_cast<size_t>(y) * stride, rowBytes);
	}

	frames_.push_back(std::move(frame));
	return static_cast<int>(frames_.size() - 1);
}

void MemoryImageSource::Clear()
{
	frames_.clear();
}

bool MemoryImageSource::ValidFrame(int frame) const
{
	return frame >= 0 && frame < static_cast<int>(frames_.size());
}

int MemoryImageSource::GetFrameCount() const
{
	return static_cast<int>(frames_.size());
}

int MemoryImageSource::GetFrameWidth(int frame) const
{
	return ValidFrame(frame) ? frames_[frame].width : 0;
}

int MemoryImageSource::GetFrameHeight(int frame) const
{
	return ValidFrame(frame) ? frames_[frame].height : 0;
}

int MemoryImageSource::GetFrameStride(int frame) const
{
	return ValidFrame(frame) ? frames_[frame].stride : 0;
}

const BYTE* MemoryImageSource::GetFramePixels(int frame) const
{
	return ValidFrame(frame) ? frames_[frame].pixels.data() : nullptr;
}

} // namespace ui

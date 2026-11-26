#ifndef UI_RENDER_D3D11_BRUSH_H_
#define UI_RENDER_D3D11_BRUSH_H_

#pragma once

namespace ui
{

/**
 * D3D11 backend brush.
 * A brush is either a solid color or a texture backed by an HBITMAP. The
 * device dependent texture is resolved by the render context on demand.
 */
class UILIB_API Brush_D3D11 : public IBrush
{
public:
	Brush_D3D11(DWORD color);
	Brush_D3D11(HBITMAP bitmap);
	Brush_D3D11(const Brush_D3D11& r);
	Brush_D3D11& operator=(const Brush_D3D11& r) = delete;

	virtual IBrush* Clone() override;

	bool IsBitmap() const { return bitmapHandle_ != NULL; }
	HBITMAP GetBitmapHandle() const { return bitmapHandle_; }
	DWORD ColorValue() const { return color_; }

private:
	HBITMAP bitmapHandle_ = NULL;
};

} // namespace ui

#endif // UI_RENDER_D3D11_BRUSH_H_

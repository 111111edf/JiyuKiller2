#ifndef UI_RENDER_D3D11_BRUSH_H_
#define UI_RENDER_D3D11_BRUSH_H_

#pragma once

namespace ui
{

/** Solid color brush for the D3D11 backend. */
class UILIB_API Brush_D3D11 : public IBrush
{
public:
	explicit Brush_D3D11(DWORD color);
	Brush_D3D11(const Brush_D3D11& r);
	Brush_D3D11& operator=(const Brush_D3D11& r) = delete;

	virtual IBrush* Clone() override;

	DWORD ColorValue() const { return color_; }
};

} // namespace ui

#endif // UI_RENDER_D3D11_BRUSH_H_

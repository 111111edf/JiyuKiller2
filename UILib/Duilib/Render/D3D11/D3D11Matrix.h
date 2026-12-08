#ifndef UI_RENDER_D3D11_MATRIX_H_
#define UI_RENDER_D3D11_MATRIX_H_

#pragma once

namespace ui
{

/**
 * 2D affine matrix using row vectors:
 *   x' = x * m11 + y * m21 + dx
 *   y' = x * m12 + y * m22 + dy
 * Translate/Scale/Rotate prepend to the current transform, matching the reference transform order.
 * Matrix semantics (the new operation is applied to coordinates first).
 */
class UILIB_API Matrix_D3D11 : public IMatrix
{
public:
	Matrix_D3D11();

	virtual void Translate(int offsetX, int offsetY) override;
	virtual void Scale(int scaleX, int scaleY) override;
	virtual void Rotate(float angle) override;
	virtual void RotateAt(float angle, const CPoint& center) override;

	void TransformPoint(float& x, float& y) const;
	const float* Data() const { return &m11_; }

private:
	void Prepend(const Matrix_D3D11& other);

private:
	float m11_ = 1.0f;
	float m12_ = 0.0f;
	float m21_ = 0.0f;
	float m22_ = 1.0f;
	float dx_ = 0.0f;
	float dy_ = 0.0f;
};

} // namespace ui

#endif // UI_RENDER_D3D11_MATRIX_H_

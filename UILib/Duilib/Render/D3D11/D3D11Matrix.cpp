#include "StdAfx.h"
#include "Render/D3D11/D3D11Matrix.h"

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

#include <cmath>

namespace ui
{

namespace
{
constexpr float kPi = 3.14159265358979323846f;
}

Matrix_D3D11::Matrix_D3D11() = default;

void Matrix_D3D11::Translate(int offsetX, int offsetY)
{
	// M = T * M  (row vectors)
	float tx = static_cast<float>(offsetX);
	float ty = static_cast<float>(offsetY);
	float newDx = dx_ + tx * m11_ + ty * m21_;
	float newDy = dy_ + tx * m12_ + ty * m22_;
	dx_ = newDx;
	dy_ = newDy;
}

void Matrix_D3D11::Scale(int scaleX, int scaleY)
{
	// M = S * M: scale the rows of the linear part; translation is unchanged.
	float sx = static_cast<float>(scaleX);
	float sy = static_cast<float>(scaleY);
	m11_ *= sx;
	m12_ *= sx;
	m21_ *= sy;
	m22_ *= sy;
}

void Matrix_D3D11::Rotate(float angle)
{
	float radians = angle * kPi / 180.0f;
	float cosine = std::cos(radians);
	float sine = std::sin(radians);

	// M = R * M, R = [cos sin; -sin cos] for row vectors on a y-down surface.
	float m11 = cosine * m11_ + sine * m21_;
	float m12 = cosine * m12_ + sine * m22_;
	float m21 = -sine * m11_ + cosine * m21_;
	float m22 = -sine * m12_ + cosine * m22_;

	m11_ = m11;
	m12_ = m12;
	m21_ = m21;
	m22_ = m22;
}

void Matrix_D3D11::RotateAt(float angle, const CPoint& center)
{
	// Build T(center) * R * T(-center) with prepend semantics, then prepend it.
	Matrix_D3D11 rotationAboutCenter;
	rotationAboutCenter.Translate(center.x, center.y);
	rotationAboutCenter.Rotate(angle);
	rotationAboutCenter.Translate(-center.x, -center.y);
	Prepend(rotationAboutCenter);
}

void Matrix_D3D11::Prepend(const Matrix_D3D11& other)
{
	float m11 = other.m11_ * m11_ + other.m12_ * m21_;
	float m12 = other.m11_ * m12_ + other.m12_ * m22_;
	float m21 = other.m21_ * m11_ + other.m22_ * m21_;
	float m22 = other.m21_ * m12_ + other.m22_ * m22_;
	float dx = other.dx_ * m11_ + other.dy_ * m21_ + dx_;
	float dy = other.dx_ * m12_ + other.dy_ * m22_ + dy_;

	m11_ = m11;
	m12_ = m12;
	m21_ = m21;
	m22_ = m22;
	dx_ = dx;
	dy_ = dy;
}

void Matrix_D3D11::TransformPoint(float& x, float& y) const
{
	float sourceX = x;
	float sourceY = y;
	x = sourceX * m11_ + sourceY * m21_ + dx_;
	y = sourceX * m12_ + sourceY * m22_ + dy_;
}

} // namespace ui

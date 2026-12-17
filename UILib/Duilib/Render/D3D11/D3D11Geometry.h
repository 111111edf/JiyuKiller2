#ifndef UI_RENDER_D3D11_GEOMETRY_H_
#define UI_RENDER_D3D11_GEOMETRY_H_

#pragma once

#include <vector>
#include <cmath>

namespace ui
{
namespace d3d11
{

/** A point in logical (device independent, but pixel based) UI coordinates. */
struct Vec2
{
	float x = 0.0f;
	float y = 0.0f;

	Vec2() = default;
	Vec2(float px, float py) : x(px), y(py) {}
};

inline Vec2 operator+(const Vec2& a, const Vec2& b) { return Vec2(a.x + b.x, a.y + b.y); }
inline Vec2 operator-(const Vec2& a, const Vec2& b) { return Vec2(a.x - b.x, a.y - b.y); }
inline Vec2 operator*(const Vec2& a, float s) { return Vec2(a.x * s, a.y * s); }
inline float Dot(const Vec2& a, const Vec2& b) { return a.x * b.x + a.y * b.y; }
inline float Cross(const Vec2& a, const Vec2& b) { return a.x * b.y - a.y * b.x; }
inline float Length(const Vec2& a) { return std::sqrt(a.x * a.x + a.y * a.y); }
inline Vec2 Normalize(const Vec2& a)
{
	float len = Length(a);
	return len > 1e-6f ? Vec2(a.x / len, a.y / len) : Vec2();
}

/** One polyline contour. Curves are flattened when they are added to a path. */
struct Contour
{
	std::vector<Vec2> points;
	bool closed = false;
};

/** Flattening tolerance in logical pixels; 0.2 keeps curves smooth at UI scale. */
constexpr float kFlattenTolerance = 0.2f;

/** Appends the flattened points of a cubic bezier, excluding the start point. */
void FlattenCubic(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3, std::vector<Vec2>& out);
void FlattenQuadratic(const Vec2& p0, const Vec2& p1, const Vec2& p2, std::vector<Vec2>& out);

/**
 * Appends an elliptical arc.
 * Angles are in degrees, 0 points to +X, positive sweep goes clockwise on screen
 * (the reference path convention). The start point is appended only when includeStart is true.
 */
void FlattenArc(const Vec2& center, float radiusX, float radiusY, float startAngle, float sweepAngle,
	bool includeStart, std::vector<Vec2>& out);

void BuildEllipseContour(float left, float top, float right, float bottom, Contour& out);
void BuildRoundRectContour(float left, float top, float right, float bottom, float radiusX, float radiusY, Contour& out);

/** Appends triangles (3 vertices per triangle) for a polyline stroke. */
void BuildStrokeTriangles(const std::vector<Contour>& contours,
	float width,
	IPen::LineCap startCap,
	IPen::LineCap endCap,
	IPen::LineCap dashCap,
	IPen::LineJoin join,
	IPen::DashStyle dashStyle,
	std::vector<Vec2>& out);

/** Appends triangles for a filled triangle fan over a convex contour. */
void BuildConvexFill(const Contour& contour, std::vector<Vec2>& out);

/** Appends the edge list used by the stencil based path filler. */
void BuildPathEdges(const std::vector<Contour>& contours, std::vector<Vec2>& outEdges);

/** Computes the bounds of all contour points. Returns false when there is no point. */
bool ComputeBounds(const std::vector<Contour>& contours, UiRect& bounds);

/** Even-odd point containment test over all contours (open contours are closed). */
bool ContainsPoint(const std::vector<Contour>& contours, const Vec2& point, bool winding);

/** Distance from a point to the closest stroke edge; caps and dash gaps are ignored. */
float DistanceToStroke(const std::vector<Contour>& contours, const Vec2& point);

} // namespace d3d11
} // namespace ui

#endif // UI_RENDER_D3D11_GEOMETRY_H_

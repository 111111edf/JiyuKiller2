#include "StdAfx.h"
#include "Render/D3D11/D3D11Geometry.h"

// The legacy backend relies on the lowercase min/max macros from windows.h.
// The D3D11 backend uses std::min/std::max, so remove them locally.
#undef min
#undef max

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace ui
{
namespace d3d11
{

namespace
{

constexpr float kPi = 3.14159265358979323846f;

Vec2 Perp(const Vec2& d)
{
	return Vec2(-d.y, d.x);
}

bool NearlyEqual(const Vec2& a, const Vec2& b)
{
	return std::fabs(a.x - b.x) < 1e-4f && std::fabs(a.y - b.y) < 1e-4f;
}

void AddTriangle(std::vector<Vec2>& out, const Vec2& a, const Vec2& b, const Vec2& c)
{
	out.push_back(a);
	out.push_back(b);
	out.push_back(c);
}

void AddQuad(std::vector<Vec2>& out, const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d)
{
	AddTriangle(out, a, b, c);
	AddTriangle(out, a, c, d);
}

void AddDisk(std::vector<Vec2>& out, const Vec2& center, float radius, int segments = 24)
{
	if (radius <= 0.0f)
		return;
	for (int i = 0; i < segments; ++i)
	{
		float a0 = kPi * 2.0f * i / segments;
		float a1 = kPi * 2.0f * (i + 1) / segments;
		AddTriangle(out, center,
			Vec2(center.x + radius * std::cos(a0), center.y + radius * std::sin(a0)),
			Vec2(center.x + radius * std::cos(a1), center.y + radius * std::sin(a1)));
	}
}

void AddCap(std::vector<Vec2>& out, const Vec2& point, const Vec2& dir, float halfWidth, IPen::LineCap cap, bool isStart)
{
	Vec2 n = Perp(dir) * halfWidth;
	Vec2 outward = isStart ? Vec2(-dir.x, -dir.y) : dir;

	switch (cap)
	{
	case IPen::LineCapFlat:
		break;
	case IPen::LineCapSquare:
	{
		Vec2 offset = outward * halfWidth;
		AddQuad(out, point + n, point + offset + n, point + offset - n, point - n);
		break;
	}
	case IPen::LineCapRound:
		AddDisk(out, point, halfWidth);
		break;
	case IPen::LineCapTriangle:
		AddTriangle(out, point + n, point + outward * halfWidth, point - n);
		break;
	default:
		break;
	}
}

float Flatness(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3)
{
	Vec2 d = p3 - p0;
	float len = Length(d);
	if (len < 1e-5f)
	{
		return std::max(Length(p1 - p0), Length(p2 - p0));
	}
	Vec2 n = Perp(d) * (1.0f / len);
	return std::max(std::fabs(Dot(p1 - p0, n)), std::fabs(Dot(p2 - p0, n)));
}

void FlattenCubicRecursive(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3,
	std::vector<Vec2>& out, int depth)
{
	if (depth >= 10 || Flatness(p0, p1, p2, p3) <= kFlattenTolerance)
	{
		out.push_back(p3);
		return;
	}

	Vec2 p01 = (p0 + p1) * 0.5f;
	Vec2 p12 = (p1 + p2) * 0.5f;
	Vec2 p23 = (p2 + p3) * 0.5f;
	Vec2 p012 = (p01 + p12) * 0.5f;
	Vec2 p123 = (p12 + p23) * 0.5f;
	Vec2 p0123 = (p012 + p123) * 0.5f;

	FlattenCubicRecursive(p0, p01, p012, p0123, out, depth + 1);
	FlattenCubicRecursive(p0123, p123, p23, p3, out, depth + 1);
}

void SplitDashes(const std::vector<Vec2>& points, const std::vector<float>& pattern,
	std::vector<std::vector<Vec2>>& runs)
{
	if (pattern.empty())
	{
		runs.push_back(points);
		return;
	}

	std::vector<Vec2> current;
	size_t patternIndex = 0;
	float remaining = pattern[0];
	bool drawing = true;

	if (drawing && !points.empty())
		current.push_back(points[0]);

	for (size_t i = 0; i + 1 < points.size(); ++i)
	{
		Vec2 a = points[i];
		Vec2 b = points[i + 1];
		float segmentLength = Length(b - a);
		Vec2 dir = segmentLength > 1e-6f ? (b - a) * (1.0f / segmentLength) : Vec2();
		float consumed = 0.0f;

		while (segmentLength - consumed > 1e-4f)
		{
			float step = std::min(remaining, segmentLength - consumed);
			consumed += step;
			remaining -= step;
			Vec2 point = a + dir * consumed;

			if (drawing)
				current.push_back(point);

			if (remaining <= 1e-4f)
			{
				if (drawing && current.size() >= 2)
					runs.push_back(current);
				current.clear();

				drawing = !drawing;
				patternIndex = (patternIndex + 1) % pattern.size();
				remaining = pattern[patternIndex];
				if (drawing)
					current.push_back(point);
			}
		}
	}

	if (drawing && current.size() >= 2)
		runs.push_back(current);
}

} // namespace

void FlattenCubic(const Vec2& p0, const Vec2& p1, const Vec2& p2, const Vec2& p3, std::vector<Vec2>& out)
{
	FlattenCubicRecursive(p0, p1, p2, p3, out, 0);
}

void FlattenQuadratic(const Vec2& p0, const Vec2& p1, const Vec2& p2, std::vector<Vec2>& out)
{
	Vec2 c1 = p0 + (p1 - p0) * (2.0f / 3.0f);
	Vec2 c2 = p2 + (p1 - p2) * (2.0f / 3.0f);
	FlattenCubic(p0, c1, c2, p2, out);
}

void FlattenArc(const Vec2& center, float radiusX, float radiusY, float startAngle, float sweepAngle,
	bool includeStart, std::vector<Vec2>& out)
{
	if (std::fabs(sweepAngle) < 1e-3f || radiusX <= 0.0f || radiusY <= 0.0f)
		return;

	int steps = static_cast<int>(std::ceil(std::fabs(sweepAngle) / 2.0f));
	steps = std::max(4, std::min(steps, 360));

	double start = startAngle * kPi / 180.0;
	double sweep = sweepAngle * kPi / 180.0;

	if (includeStart)
	{
		out.push_back(Vec2(center.x + radiusX * static_cast<float>(std::cos(start)),
			center.y + radiusY * static_cast<float>(std::sin(start))));
	}

	for (int i = 1; i <= steps; ++i)
	{
		double angle = start + sweep * i / steps;
		out.push_back(Vec2(center.x + radiusX * static_cast<float>(std::cos(angle)),
			center.y + radiusY * static_cast<float>(std::sin(angle))));
	}
}

void BuildEllipseContour(float left, float top, float right, float bottom, Contour& out)
{
	float radiusX = std::fabs(right - left) * 0.5f;
	float radiusY = std::fabs(bottom - top) * 0.5f;
	if (radiusX <= 0.0f || radiusY <= 0.0f)
		return;

	Vec2 center((left + right) * 0.5f, (top + bottom) * 0.5f);

	int steps = static_cast<int>(std::ceil(std::max(radiusX, radiusY) * 4.0f));
	steps = std::max(32, std::min(steps, 512));

	out.points.clear();
	out.points.reserve(steps);
	for (int i = 0; i < steps; ++i)
	{
		double angle = kPi * 2.0 * i / steps;
		out.points.push_back(Vec2(center.x + radiusX * static_cast<float>(std::cos(angle)),
			center.y + radiusY * static_cast<float>(std::sin(angle))));
	}
	out.closed = true;
}

void BuildRoundRectContour(float left, float top, float right, float bottom,
	float radiusX, float radiusY, Contour& out)
{
	float width = right - left;
	float height = bottom - top;
	if (width <= 0.0f || height <= 0.0f)
		return;

	radiusX = std::max(0.0f, std::min(radiusX, width * 0.5f));
	radiusY = std::max(0.0f, std::min(radiusY, height * 0.5f));

	out.points.clear();
	out.closed = true;

	if (radiusX <= 0.0f || radiusY <= 0.0f)
	{
		out.points.push_back(Vec2(left, top));
		out.points.push_back(Vec2(right, top));
		out.points.push_back(Vec2(right, bottom));
		out.points.push_back(Vec2(left, bottom));
		return;
	}

	out.points.push_back(Vec2(left + radiusX, top));
	out.points.push_back(Vec2(right - radiusX, top));
	FlattenArc(Vec2(right - radiusX, top + radiusY), radiusX, radiusY, 270.0f, 90.0f, false, out.points);
	out.points.push_back(Vec2(right, bottom - radiusY));
	FlattenArc(Vec2(right - radiusX, bottom - radiusY), radiusX, radiusY, 0.0f, 90.0f, false, out.points);
	out.points.push_back(Vec2(left + radiusX, bottom));
	FlattenArc(Vec2(left + radiusX, bottom - radiusY), radiusX, radiusY, 90.0f, 90.0f, false, out.points);
	out.points.push_back(Vec2(left, top + radiusY));
	FlattenArc(Vec2(left + radiusX, top + radiusY), radiusX, radiusY, 180.0f, 90.0f, false, out.points);
}

void BuildStrokeTriangles(const std::vector<Contour>& contours,
	float width,
	IPen::LineCap startCap,
	IPen::LineCap endCap,
	IPen::LineCap dashCap,
	IPen::LineJoin join,
	IPen::DashStyle dashStyle,
	std::vector<Vec2>& out)
{
	float halfWidth = std::max(0.5f, width * 0.5f);
	if (width <= 0.0f)
		return;

	std::vector<float> pattern;
	switch (dashStyle)
	{
	case IPen::DashStyleDash: pattern = { 3.0f, 1.0f }; break;
	case IPen::DashStyleDot: pattern = { 1.0f, 1.0f }; break;
	case IPen::DashStyleDashDot: pattern = { 3.0f, 1.0f, 1.0f, 1.0f }; break;
	case IPen::DashStyleDashDotDot: pattern = { 3.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }; break;
	default: break;
	}

	float dashUnit = std::max(1.0f, width);
	for (float& value : pattern)
		value *= dashUnit;

	const bool dashed = !pattern.empty();

	for (const Contour& contour : contours)
	{
		if (contour.points.size() < 2)
			continue;

		std::vector<Vec2> loop = contour.points;
		if (contour.closed && !NearlyEqual(loop.front(), loop.back()))
			loop.push_back(loop.front());

		std::vector<std::vector<Vec2>> runs;
		if (dashed)
		{
			SplitDashes(loop, pattern, runs);
		}
		else
		{
			runs.push_back(loop);
		}

		for (const std::vector<Vec2>& run : runs)
		{
			if (run.size() < 2)
				continue;

			const bool closedRun = contour.closed && !dashed;
			const size_t segmentCount = run.size() - 1;

			for (size_t i = 0; i < segmentCount; ++i)
			{
				Vec2 a = run[i];
				Vec2 b = run[i + 1];
				Vec2 delta = b - a;
				float length = Length(delta);
				if (length < 1e-5f)
					continue;

				Vec2 dir = delta * (1.0f / length);
				Vec2 n = Perp(dir) * halfWidth;
				AddQuad(out, a + n, b + n, b - n, a - n);
			}

			if (!dashed)
			{
				size_t firstJoint = 1;
				size_t lastJoint = run.size() - 2;
				for (size_t i = firstJoint; i <= lastJoint; ++i)
				{
					Vec2 prev = run[i - 1];
					Vec2 cur = run[i];
					Vec2 next = run[i + 1];
					Vec2 d0 = Normalize(cur - prev);
					Vec2 d1 = Normalize(next - cur);
					if (Length(d0) < 1e-5f || Length(d1) < 1e-5f)
						continue;

					float cross = Cross(d0, d1);
					if (std::fabs(cross) < 1e-5f && Dot(d0, d1) > 0.0f)
						continue;

					Vec2 n0 = Perp(d0) * halfWidth;
					Vec2 n1 = Perp(d1) * halfWidth;
					Vec2 a0 = cur + n0;
					Vec2 a1 = cur + n1;
					Vec2 b0 = cur - n0;
					Vec2 b1 = cur - n1;

					if (join == IPen::LineJoinRound)
					{
						AddDisk(out, cur, halfWidth);
						continue;
					}

					// Bevel filler on both sides. The inner side is covered by the
					// segment quads already and simply overlaps, which is harmless
					// because the stencil union keeps a single coverage.
					AddTriangle(out, cur, a0, a1);
					AddTriangle(out, cur, b1, b0);

					if (join == IPen::LineJoinMiter || join == IPen::LineJoinMiterClipped)
					{
						float denominator = Cross(d0, d1);
						if (std::fabs(denominator) > 1e-5f)
						{
							float tLeft = Cross(a1 - a0, d1) / denominator;
							float tRight = Cross(b1 - b0, d1) / denominator;
							Vec2 miterLeft = a0 + d0 * tLeft;
							Vec2 miterRight = b0 + d0 * tRight;
							float distLeft = Length(miterLeft - cur);
							float distRight = Length(miterRight - cur);

							const float miterLimit = 10.0f;
							bool useLeft = distLeft >= distRight;
							Vec2 corner0 = useLeft ? a0 : b0;
							Vec2 corner1 = useLeft ? a1 : b1;
							Vec2 miter = useLeft ? miterLeft : miterRight;
							float dist = useLeft ? distLeft : distRight;

							if (dist <= halfWidth * miterLimit)
							{
								AddTriangle(out, cur, corner0, miter);
								AddTriangle(out, cur, miter, corner1);
							}
						}
					}
				}
			}

			if (!dashed && contour.closed)
			{
				// Closing joint.
				Vec2 prev = run[run.size() - 2];
				Vec2 cur = run.front();
				Vec2 next = run[1];
				Vec2 d0 = Normalize(cur - prev);
				Vec2 d1 = Normalize(next - cur);
				if (Length(d0) > 1e-5f && Length(d1) > 1e-5f)
				{
					Vec2 n0 = Perp(d0) * halfWidth;
					Vec2 n1 = Perp(d1) * halfWidth;
					Vec2 a0 = cur + n0;
					Vec2 a1 = cur + n1;
					Vec2 b0 = cur - n0;
					Vec2 b1 = cur - n1;

					if (join == IPen::LineJoinRound)
					{
						AddDisk(out, cur, halfWidth);
					}
					else
					{
						AddTriangle(out, cur, a0, a1);
						AddTriangle(out, cur, b1, b0);
					}
				}
			}

			if (!closedRun)
			{
				Vec2 startDir = Normalize(run[1] - run[0]);
				Vec2 endDir = Normalize(run[run.size() - 1] - run[run.size() - 2]);
				AddCap(out, run.front(), startDir, halfWidth,
					dashed ? dashCap : startCap, true);
				AddCap(out, run.back(), endDir, halfWidth,
					dashed ? dashCap : endCap, false);
			}
		}
	}
}

void BuildConvexFill(const Contour& contour, std::vector<Vec2>& out)
{
	if (contour.points.size() < 3)
		return;

	const Vec2& origin = contour.points[0];
	for (size_t i = 1; i + 1 < contour.points.size(); ++i)
		AddTriangle(out, origin, contour.points[i], contour.points[i + 1]);
}

void BuildPathEdges(const std::vector<Contour>& contours, std::vector<Vec2>& outEdges)
{
	for (const Contour& contour : contours)
	{
		if (contour.points.size() < 2)
			continue;

		for (size_t i = 0; i < contour.points.size(); ++i)
		{
			const Vec2& a = contour.points[i];
			const Vec2& b = contour.points[(i + 1) % contour.points.size()];
			if (NearlyEqual(a, b))
				continue;
			outEdges.push_back(a);
			outEdges.push_back(b);
		}
	}
}

bool ComputeBounds(const std::vector<Contour>& contours, UiRect& bounds)
{
	bool hasPoint = false;
	float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;

	for (const Contour& contour : contours)
	{
		for (const Vec2& point : contour.points)
		{
			if (!hasPoint)
			{
				left = right = point.x;
				top = bottom = point.y;
				hasPoint = true;
			}
			else
			{
				left = std::min(left, point.x);
				top = std::min(top, point.y);
				right = std::max(right, point.x);
				bottom = std::max(bottom, point.y);
			}
		}
	}

	if (!hasPoint)
		return false;

	bounds.left = static_cast<LONG>(std::floor(left));
	bounds.top = static_cast<LONG>(std::floor(top));
	bounds.right = static_cast<LONG>(std::ceil(right));
	bounds.bottom = static_cast<LONG>(std::ceil(bottom));
	return true;
}

bool ContainsPoint(const std::vector<Contour>& contours, const Vec2& point, bool winding)
{
	bool inside = false;
	int windingNumber = 0;

	for (const Contour& contour : contours)
	{
		if (contour.points.size() < 2)
			continue;

		for (size_t i = 0; i < contour.points.size(); ++i)
		{
			const Vec2& a = contour.points[i];
			const Vec2& b = contour.points[(i + 1) % contour.points.size()];

			if ((a.y > point.y) != (b.y > point.y))
			{
				float t = (point.y - a.y) / (b.y - a.y);
				float x = a.x + t * (b.x - a.x);
				if (x > point.x)
				{
					if (winding)
						windingNumber += (b.y > a.y) ? 1 : -1;
					else
						inside = !inside;
				}
			}
		}
	}

	return winding ? (windingNumber != 0) : inside;
}

float DistanceToStroke(const std::vector<Contour>& contours, const Vec2& point)
{
	float best = FLT_MAX;

	for (const Contour& contour : contours)
	{
		if (contour.points.size() < 2)
			continue;

		const size_t count = contour.points.size();
		const size_t segmentCount = contour.closed ? count : count - 1;
		for (size_t i = 0; i < segmentCount; ++i)
		{
			Vec2 a = contour.points[i];
			Vec2 b = contour.points[(i + 1) % count];
			Vec2 delta = b - a;
			float lengthSquared = Dot(delta, delta);
			float t = lengthSquared > 1e-6f ? Dot(point - a, delta) / lengthSquared : 0.0f;
			t = std::max(0.0f, std::min(1.0f, t));
			Vec2 closest = a + delta * t;
			best = std::min(best, Length(point - closest));
		}
	}

	return best;
}

} // namespace d3d11
} // namespace ui

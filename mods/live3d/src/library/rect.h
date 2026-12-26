#pragma once

#include "library/vec.h"

namespace OpenApoc
{
// Includes p0 and excludes p1.
template <typename T> struct Rect
{
	Vec2<T> p0, p1;
	Rect(T x0 = 0, T y0 = 0, T x1 = 0, T y1 = 0) : p0(x0, y0), p1(x1, y1) {}
	bool within(Vec2<T> p) const { return p.x >= p0.x && p.x < p1.x && p.y >= p0.y && p.y < p1.y; }
	bool within(Rect<T> r) const
	{
		return r.p0.x >= p0.x && r.p1.x <= p1.x && r.p0.y >= p0.y && r.p1.y <= p1.y;
	}
	T getWidth() const { return p1.x - p0.x; }
	T getHeight() const { return p1.y - p0.y; }
	Vec2<T> size() const { return p1 - p0; }
};
} // namespace OpenApoc

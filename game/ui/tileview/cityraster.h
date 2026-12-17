#pragma once

#include "game/ui/tileview/citymodel.h"
#include <algorithm>

namespace OpenApoc::City3D
{
inline double det(UV a, UV b) { return a.x * b.y - b.x * a.y; }

struct Target
{
	int width, height, left = 0, right = width;
};

// The map, sun and camera all use orthographic projections. Gradients are constant
// across a projected triangle, so the same span walker works for all three.
template <typename F> void raster(Target target, UV a, UV b, UV c, F fragment, double bias = 0)
{
	UV u = b - a, v = c - a;
	double area = det(u, v);
	if (std::abs(area) < 1e-5)
		return;
	int y0 = std::max(0, int(std::ceil(std::min({a.y, b.y, c.y}) - .5 - 3 * bias))),
	    y1 = std::min(target.height, int(std::floor(std::max({a.y, b.y, c.y}) + .5 - 3 * bias)));
	int x0 = std::max(target.left, int(std::ceil(std::min({a.x, b.x, c.x}) - .5 - bias))),
	    x1 = std::min(target.right, int(std::floor(std::max({a.x, b.x, c.x}) + .5 - bias)));
	if (x0 >= x1 || y0 >= y1)
		return;
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++)
		{
			UV d = {x + .5 + bias - a.x, y + .5 + 3 * bias - a.y};
			double r = det(d, v) / area, t = det(u, d) / area;
			if (r >= 0 && t >= 0 && r + t <= 1)
				fragment(y * target.width + x, r, t);
		}
}
} // namespace OpenApoc::City3D

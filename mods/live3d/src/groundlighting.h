#pragma once

#include "groundgl.h"

namespace OpenApoc
{
// The wall grid is sampled by moving shots. Fixed lights trace against tile edges
// on the CPU, at two samples per axis, then spread twice to soften doorways.
struct GroundLighting
{
	using Point = Vec3<double>;
	using Cell = Vec3<int>;
	using Texel = std::array<uint8_t, 4>;
	Cell size;
	std::vector<Texel> walls, light;
	std::vector<float> halos;
	double share = 0;
	GroundLighting(const GroundMesh &map, const std::vector<std::array<uint16_t, 4>> &placements);

  private:
	std::vector<Texel> stops;
	std::vector<uint8_t> rooms;
	std::vector<Vec3<float>> direct;
	int index(Cell c) const { return c.x + size.x * (c.y + size.y * c.z); }
	double path(Point from, Point to) const;
	// A beam shines along aim, out to the cosine at its edge. Below -1 is all around.
	void trace(Point position, Point color, double radius, double power, Point aim, double edge,
	           bool active);
	void bounce();
};
} // namespace OpenApoc

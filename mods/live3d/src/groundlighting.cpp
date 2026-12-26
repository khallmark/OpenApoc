#include "groundlighting.h"
#include "groundshaders.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <stdexcept>

namespace OpenApoc
{
GroundLighting::GroundLighting(const GroundMesh &map,
                               const std::vector<std::array<uint16_t, 4>> &placements)
    : size(map.size)
{
	if (size.x <= 0 || size.y <= 0 || size.z <= 0 || double(size.x) * size.y * size.z > 4000000)
		throw std::runtime_error("Invalid Ground light volume");
	int n = size.x * size.y * size.z, set = std::atoi(map.tileset.c_str());
	walls.resize(n);
	stops.resize(n);
	std::array<bool, 8192> panes{};
	for (auto &pane : paneIds)
		if (pane[0] == set)
			panes[pane[1]] = true;
	for (auto [x, y, z, c] : placements)
		if (x < size.x && y < size.y && z < size.z && (c & 3) < 3)
			stops[index({x, y, z})][c & 3] = panes[c >> 3] ? 60 : 255;
	for (auto &b : map.batches)
	{
		double top = 0, area = 0;
		for (int j = b.start; j < b.start + b.count; j += 3)
		{
			const float *v = map.vertices.data() + j * 8;
			top = std::max({top, double(v[2]), double(v[10]), double(v[18])});
			if (std::min({v[2], v[10], v[18]}) > 18 && v[5] > .9)
				area += fabs((double(v[8]) - v[0]) * (double(v[17]) - v[1]) -
				             (double(v[9]) - v[1]) * (double(v[16]) - v[0])) *
				        .5;
		}
		// Light and soot pass a post, which covers at most half of its tile edge.
		int side = placements[b.offset / 8][3] & 3;
		bool narrow = false;
		if (!b.glass && b.count && (side == 1 || side == 2))
		{
			float low = 24, high = 0;
			for (int j = b.start; j < b.start + b.count; j++)
			{
				low = std::min(low, map.vertices[j * 8 + 2 - side]);
				high = std::max(high, map.vertices[j * 8 + 2 - side]);
			}
			narrow = high - low <= 12;
		}
		for (int i = 0; i < b.copies; i++)
		{
			auto [x, y, z, c] = placements[b.offset / 8 + i];
			if (x >= size.x || y >= size.y || z >= size.z)
				continue;
			int kind = c & 3, k = index({x, y, z});
			auto &edge = walls[k][kind];
			if (b.glass)
			{
				if (kind < 3 && !(c & 4) && !edge)
					edge = 60;
				continue;
			}
			if (narrow)
				continue;
			edge = kind == 3 ? std::min(255., round(top / 20 * 255)) : panes[c >> 3] ? 60 : 255;
			if (kind == 3 && area > 500)
			{
				stops[k] = {255, 255, 255, 0};
				if (x + 1 < size.x)
					stops[index({x + 1, y, z})][1] = 255;
				if (y + 1 < size.y)
					stops[index({x, y + 1, z})][2] = 255;
				if (z + 1 < size.z)
					stops[index({x, y, z + 1})][0] = 255;
			}
		}
	}
	std::array<const LampType *, 8192> types{};
	for (auto &l : lampTypes)
		if (l.set == set)
			types[l.sprite] = &l;
	int total = 0;
	for (size_t i = 0; i < map.instances.size(); i++)
	{
		auto [x, y, z, c] = map.instances[i];
		auto l = types[c >> 3];
		if (!l || x >= size.x || y >= size.y || z >= size.z)
			continue;
		if (!total++)
		{
			rooms.resize(n);
			direct.resize(n * 8, Vec3<float>{0});
		}
		Point p{(x + ((c & 3) == 1 ? .2 : .5)) * 24, (y + ((c & 3) == 2 ? .2 : .5)) * 24,
		        z * 20 + l->height};
		Point aim{l->aim[0], l->aim[1], l->aim[2]};
		if (l->edge > -1)
			p = {x * 24 + l->at[0], y * 24 + l->at[1], p.z};
		Point color{l->color[0], l->color[1], l->color[2]};
		bool alive = placements[i][2] < size.z;
		trace(p, color, l->radius, l->power, aim, l->edge, alive);
		if (alive)
			for (double value : {p.x, p.y, p.z, l->radius * .24, color.x * l->halo,
			                     color.y * l->halo, color.z * l->halo})
				halos.push_back(value);
	}
	if (total)
	{
		share = std::min(1., .45 + total * 70. / (size.x * size.y));
		bounce();
	}
}

double GroundLighting::path(Point from, Point to) const
{
	Point units{24, 24, 20}, a = from / units, run = to / units - a, next, each;
	Cell c(glm::floor(a)), way;
	for (int i = 0; i < 3; i++)
	{
		if (!run[i])
			run[i] = 1e-9;
		way[i] = run[i] > 0 ? 1 : -1;
		each[i] = 1 / fabs(run[i]);
		next[i] = (c[i] + (run[i] > 0) - a[i]) / run[i];
	}
	double open = 1;
	while (open >= .02)
	{
		int k = next.x < next.y ? (next.x < next.z ? 0 : 2) : (next.y < next.z ? 1 : 2);
		if (next[k] >= 1)
			return open;
		Cell edge = c;
		c[k] += way[k];
		if (way[k] > 0)
			edge = c;
		next[k] += each[k];
		if (glm::all(glm::greaterThanEqual(edge, Cell{0})) && glm::all(glm::lessThan(edge, size)))
			open *= 1 - stops[index(edge)][(k + 1) % 3] / 255.;
	}
	return 0;
}

void GroundLighting::trace(Point p, Point color, double radius, double power, Point aim,
                           double edge, bool active)
{
	// Broken lamps stop emitting, but their rooms retain the original ambient reduction.
	double wide = 3 * radius / 24, cx = p.x / 24 - .5, cy = p.y / 24 - .5, cz = floor(p.z / 20);
	for (int z = 0; z < size.z; z++)
		for (int y = std::max(0, int(ceil(cy - wide))); y < size.y && y <= cy + wide; y++)
			for (int x = std::max(0, int(ceil(cx - wide))); x < size.x && x <= cx + wide; x++)
			{
				double far = std::hypot(x - cx, y - cy, 2 * (z - cz)) * 24 / radius;
				auto &r = rooms[index({x, y, z})];
				r = std::max(double(r), 255 * std::min(1., (3 - far) / 1.6));
			}
	if (!active)
		return;
	Point step{12, 12, 10}, extent{radius, radius, radius / 1.633};
	Cell lo = glm::max(Cell{0}, Cell(glm::floor((p - extent) / step))),
	     hi = glm::min(size * 2 - 1, Cell(glm::floor((p + extent) / step)));
	for (int z = lo.z; z <= hi.z; z++)
		for (int y = lo.y; y <= hi.y; y++)
			for (int x = lo.x; x <= hi.x; x++)
			{
				Point at = Point{x + .5, y + .5, z + .5} * step, d = at - p;
				double far = std::hypot(d.x, d.y, d.z * 1.633) / radius;
				if (far >= 1)
					continue;
				double sent = power * ((1 - far) * (1 - far));
				if (edge > -1)
				{
					// The same soft edge as beamAt in the viewer's lamps.js.
					double along = (d.x * aim.x + d.y * aim.y + d.z * 1.633 * aim.z) /
					               std::max(far * radius, 1e-9);
					double t = std::clamp(2 * (along - edge) / (1 - edge), 0., 1.);
					sent *= t * t * (3 - 2 * t);
				}
				if (sent < .003)
					continue;
				double intensity = sent * path(p, at);
				if (intensity < .003)
					continue;
				auto &rgb = direct[x + 2 * size.x * (y + 2 * size.y * z)];
				rgb = Point(rgb) + color * intensity;
			}
}

void GroundLighting::bounce()
{
	Cell dims = size * 2, strides{1, dims.x, dims.x * dims.y};
	auto sum = direct;
	for (int pass = 0; pass < 2; pass++)
	{
		std::vector<Vec3<float>> spread(sum.size(), Vec3<float>{0});
		for (int axis = 0; axis < 3; axis++)
		{
			int i = 0;
			for (int z = 0; z < dims.z; z++)
				for (int y = 0; y < dims.y; y++)
					for (int x = 0; x < dims.x; x++, i++)
					{
						Cell c{x, y, z};
						if (!c[axis])
							continue;
						int j = i - strides[axis];
						if (direct[i] == Vec3<float>{0} && direct[j] == Vec3<float>{0})
							continue;
						double share = .11;
						if (c[axis] % 2 == 0)
							share *= 1 - stops[index(c / 2)][(axis + 1) % 3] / 255.;
						spread[i] = Point(spread[i]) + Point(direct[j]) * share;
						spread[j] = Point(spread[j]) + Point(direct[i]) * share;
					}
		}
		for (size_t i = 0; i < sum.size(); i++)
			sum[i] += spread[i];
		direct.swap(spread);
	}
	light.resize(sum.size());
	int i = 0;
	for (int z = 0; z < dims.z; z++)
		for (int y = 0; y < dims.y; y++)
			for (int x = 0; x < dims.x; x++, i++)
			{
				for (int k = 0; k < 3; k++)
					light[i][k] = std::min(255., round(180 * sqrt(double(sum[i][k]))));
				light[i][3] = rooms[index({x / 2, y / 2, z / 2})];
			}
}
} // namespace OpenApoc

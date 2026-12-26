#include "game/ui/tileview/citymesh.h"
#include "game/ui/tileview/cityinput.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>

namespace OpenApoc
{
namespace
{
constexpr double radians = 3.141592653589793 / 180;

struct Projection
{
	double a, b, t, c;
	Projection(double yaw, double pitch)
	    : a(std::cos(yaw * radians)), b(std::sin(yaw * radians)), t(std::sin(pitch * radians)),
	      c(std::sqrt(2.0 / 3) * std::cos(pitch * radians))
	{
	}
};

void clampCenter(Vec3<double> &center)
{
	center.x = clamp(center.x, 0.0, 3200.0);
	center.y = clamp(center.y, 0.0, 3200.0);
}

// Keep original paint intact. Fill unpainted regions from a consistent adjacent storey,
// then reflect the pattern at the nearest painted edge (surface.js: paint).
void paintTile(CityMesh::Tile &tile, const CityMesh::Tile &below, const CityMesh::Tile &above)
{
	constexpr int count = 65 * 49;
	std::array<int, count> nearest, queue;
	int end = 0;
	for (int i = 0; i < count; i++)
	{
		nearest[i] = tile.sprite[i] ? i : -1;
		if (tile.sprite[i])
			queue[end++] = i;
	}
	if (!end)
		return;
	for (int i = 0; i < end; i++)
	{
		const int p = queue[i];
		for (int next : {p - 1, p + 1, p - 65, p + 65})
		{
			if (next < 0 || next >= count || nearest[next] != -1 ||
			    std::abs(next % 65 - p % 65) > 1)
				continue;
			nearest[next] = nearest[p];
			queue[end++] = next;
		}
	}
	tile.paint = tile.sprite;
	for (int i = 0; i < count; i++)
	{
		auto &index = tile.paint[i];
		const int u = i % 65, v = i / 65;
		if (!index && v <= 32)
			index = above.sprite[i + 16 * 65];
		if (!index && v >= 16)
			index = below.sprite[i - 16 * 65];
		const int x = nearest[i] % 65, y = nearest[i] / 65;
		for (double k : {1.0, 0.5, 0.25})
		{
			if (index)
				break;
			const int a = std::floor(x + (x - u) * k + 0.5), b = std::floor(y + (y - v) * k + 0.5);
			if (a >= 0 && a < 65 && b >= 0 && b < 49)
				index = tile.sprite[b * 65 + a];
		}
		if (!index)
			index = tile.sprite[nearest[i]];
	}
}

struct Patch
{
	int plane, u, v, width, height;
};

// The interior of each tile is reusable. Its boundary depends on the actual neighbouring tile.
std::vector<Patch> patches(const CityMesh::Tile &tile, int direction,
                           const CityMesh::Tile *neighbor)
{
	const int axis = direction / 2, sign = direction % 2 ? -1 : 1;
	const int depth = axis == 2 ? 16 : 32, rows = axis == 2 ? 32 : 16;
	const int stride = axis == 0 ? 1 : axis == 1 ? 32 : 1024;
	const int jump = sign * stride * (neighbor ? 1 - depth : 1);
	const auto &other = neighbor ? neighbor->solid : tile.solid;
	std::vector<Patch> result;
	for (int plane = 0; plane < depth; plane++)
	{
		if ((plane == (sign > 0 ? depth - 1 : 0)) != (neighbor != nullptr))
			continue;
		std::array<bool, 1024> mask;
		for (int i = 0; i < rows * 32; i++)
		{
			const int at = stride * plane + (i % 32) * (axis == 0 ? 32 : 1) +
			               (i / 32) * (axis == 2 ? 32 : 1024);
			mask[i] = tile.solid[at] && !other[at + jump];
		}
		for (int i = 0; i < rows * 32; i++)
		{
			if (!mask[i])
				continue;
			const int x = i % 32, y = i / 32;
			int w = 1, h = 1;
			while (x + w < 32 && mask[i + w])
				w++;
			while (y + h < rows)
			{
				auto row = mask.begin() + i + h * 32;
				if (std::find(row, row + w, false) != row + w)
					break;
				h++;
			}
			for (int j = 0; j < h; j++)
				std::fill_n(mask.begin() + i + j * 32, w, false);
			result.push_back({plane + (sign > 0), x, y, w, h});
		}
	}
	return result;
}
} // namespace

Vec2<double> CityCamera::project(Vec3<double> point) const
{
	const Projection p(yaw, pitch);
	const auto d = point - center;
	return scale * Vec2<double>{d.x * p.b - d.y * p.a, (d.x * p.a + d.y * p.b) * p.t - d.z * p.c};
}

Vec3<double> CityCamera::plane(Vec2<double> screen, double height) const
{
	const Projection p(yaw, pitch);
	const double depth = (screen.y / scale + (height - center.z) * p.c) / p.t;
	return {center.x + p.b * screen.x / scale + p.a * depth,
	        center.y - p.a * screen.x / scale + p.b * depth, height};
}

double CityCamera::depth(Vec3<double> point) const
{
	const Projection p(yaw, pitch);
	const auto d = point - center;
	return (d.x * p.a + d.y * p.b) * p.c + d.z * p.t;
}

Vec3<double> CityCamera::toward() const
{
	const Projection p(yaw, pitch);
	const double size = p.c * p.c + p.t * p.t;
	return Vec3<double>{p.a * p.c, p.b * p.c, p.t} / size;
}

void CityCamera::orbit(double horizontal, double vertical)
{
	yaw = std::fmod(yaw + horizontal, 360.0);
	pitch = clamp(pitch + vertical, 9.0, 90.0);
}

void CityCamera::resetAngles()
{
	yaw = 45;
	pitch = 30;
}

void CityCamera::pan(Vec2<double> delta)
{
	center = plane(-delta, center.z);
	clampCenter(center);
}

void CityCamera::zoom(double factor, Vec2<double> cursor, double height, double minimum)
{
	center = plane(cursor, height);
	scale = clamp(scale * factor, minimum, 18.0);
	pan(cursor);
}

void CityCamera::fit(Vec2<int> viewport)
{
	center = {1600, 1600, 26};
	yaw = 30;
	pitch = 27;
	scale = fitScale(viewport);
}

double CityCamera::fitScale(Vec2<int> viewport) const
{
	const Projection p(yaw, pitch);
	const double side = 3200 * (std::abs(p.a) + std::abs(p.b));
	return std::min(std::max(1, viewport.x - 32) / side,
	                std::max(1, viewport.y - 100) / (side * p.t + 160 * p.c));
}

void loadCityTiles(CityMesh &mesh, const OACityTile *tiles, const int32_t *lots, int lotCount)
{
	mesh.tiles.resize(960);
	for (size_t i = 0; i < mesh.tiles.size(); ++i)
	{
		auto &tile = mesh.tiles[i];
		tile.general = tiles[i].general;
		tile.building = tiles[i].building;
		std::copy_n(tiles[i].sprite, tile.sprite.size(), tile.sprite.begin());
		for (size_t bit = 0; bit < tile.solid.size(); ++bit)
			tile.solid[bit] = tiles[i].solid[bit];
	}
	for (int i = 0; i < lotCount; ++i, lots += 4)
		mesh.lots.emplace_back(lots[0], lots[1], lots[2], lots[3]);
}

void CityMesh::build()
{
	std::vector<std::array<int, 2>> layers(tiles.size(), {-1, -1});
	std::map<std::tuple<int, int, int>, std::vector<Patch>> cache;
	faces.clear();
	colours.clear();
	City3D::Builder builder(*this);
	std::vector<bool> used(tiles.size());
	for (int p = 0; p < (int)layout.size(); p++)
	{
		const int id = layout[p];
		if (!id)
			continue;
		used[id] = true;
		// Replacements can borrow sprite paint from tiles absent from the layout.
		if (id >= 60 && id <= 71)
		{
			used[2] = true;
			used[60 + id % 2] = true;
			if (id >= 64)
				used[60] = used[61] = true;
		}
		if (scene.parts[p] == City3D::Part::Rebuilt)
		{
			if (id == 246)
				used[247] = true;
			if (id == 688)
				used[672] = true;
		}
		const int x = p % 100, y = p / 100 % 100, z = p / 10000;
		const int neighbors[] = {x < 99 ? layout[p + 1] : 0, x ? layout[p - 1] : 0,
		                         y < 99 ? layout[p + 100] : 0, y ? layout[p - 100] : 0,
		                         z < 9 ? layout[p + 10000] : 0};
		if (z && tiles[id].building)
		{
			for (int j : {0, 1})
			{
				int donor = j ? neighbors[4] : layout[p - 10000];
				auto &layer = layers[id][j];
				if (!tiles[donor].building || (layer >= 0 && layer != donor))
					donor = 0;
				layer = donor;
			}
		}
		for (int dir = 0; dir < 5; dir++)
		{
			const int offsets[] = {1, -1, 100, -100, 10000};
			int n = neighbors[dir];
			bool replaced = scene.parts[p] != City3D::Part::Original;
			bool reveal =
			    !replaced && n &&
			    ((n >= 72 && n <= 93) || (n >= 31 && n <= 34) || (n >= 39 && n <= 42) || n == 54 ||
			     n == 55 || scene.parts[p + offsets[dir]] == City3D::Part::Rebuilt);
			// A replacement narrower than its hit box exposes another boundary.
			// Keep the unmodified boundary for Projection and Voxels.
			const int adjacent[] = {-1, n, 0};
			for (int k = 0; k < (reveal ? 3 : 2); k++)
			{
				int other = adjacent[k];
				auto [it, inserted] = cache.try_emplace(std::make_tuple(id, dir, other));
				if (inserted)
					it->second = patches(tiles[id], dir, other < 0 ? nullptr : &tiles[other]);
				for (const auto &r : it->second)
				{
					int rear = dir % 2 ? builder.opposite(p, dir / 2, r.plane, r.u + r.width / 2,
					                                      r.v + r.height / 2)
					                   : id;
					int layer = reveal && other == 0                  ? 32
					            : replaced || (reveal && other != -1) ? 16
					                                                  : 0;
					faces.push_back(
					    {{x, y, z}, id, dir, r.plane, r.u, r.v, r.width, r.height, rear, layer});
				}
			}
		}
	}
	for (size_t i = 1; i < tiles.size(); i++)
	{
		if (!used[i])
			continue;
		paintTile(tiles[i], tiles[std::max(0, layers[i][0])], tiles[std::max(0, layers[i][1])]);
		for (int y = 0; y < 64; y++)
			for (int x = 0; x < 80; x++)
				scene.atlas[(i / 32 * 64 + y) * City3D::atlasWidth + i % 32 * 80 + x] =
				    tiles[i].paint[clamp(y - 8, 0, 48) * 65 + clamp(x - 8, 0, 64)];
	}
	for (int i = 0; i < 256; i++)
		scene.atlas[(City3D::atlasHeight - 1) * City3D::atlasWidth + i] = i;
	scene.skyline(*this);
}

double CityMesh::pickHeight(const CityCamera &camera, Vec2<double> cursor, Style style) const
{
	const auto start = camera.plane(cursor, 160);
	const auto delta = camera.plane(cursor, 0) - start;
	const bool detail = style != Style::Projection && style != Style::Voxels;
	const double hit = detail ? scene.detailHeight(start + delta, -delta / 160.) : 0;
	if (!scene.swatches.empty())
		return hit ? hit : camera.center.z;
	const int steps = std::ceil(3 * std::max({160.0, std::abs(delta.x), std::abs(delta.y)}));
	for (int i = 0; i < steps; i++)
	{
		const auto p = start + delta * ((i + 0.5) / steps);
		if (hit && p.z < hit + .5)
			return hit;
		if (p.x < 0 || p.y < 0 || p.x >= 3200 || p.y >= 3200)
			continue;
		const Vec3<int> v(p);
		const int pos = v.x / 32 + 100 * (v.y / 32) + 10000 * (v.z / 16);
		if (detail && scene.parts[pos] != City3D::Part::Original)
			continue;
		const int id = layout[pos];
		if (tiles[id].solid[v.x % 32 + 32 * (v.y % 32) + 1024 * (v.z % 16)])
			return p.z;
	}
	return camera.center.z;
}

void City3D::Instance::visit(std::vector<int> &cells) const
{
	cells.clear();
	for (const auto &q : model->quads)
	{
		Point p[4];
		for (int i = 0; i < 4; i++)
			p[i] = world(q.points[i]);
		const auto steps = [](Point a, Point b) {
			return 1 +
			       int(std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)}) /
			           8);
		};
		const int n = std::max(steps(p[0], p[1]), steps(p[3], p[2])),
		          m = std::max(steps(p[0], p[3]), steps(p[1], p[2]));
		for (int i = 0; i <= n; i++)
			for (int j = 0; j <= m; j++)
			{
				const double u = double(i) / n, v = double(j) / m;
				const Point at =
				    (p[0] * (1 - u) + p[1] * u) * (1 - v) + (p[3] * (1 - u) + p[2] * u) * v;
				if (at.x < 0 || at.y < 0 || at.z < 0 || at.x >= 3200 || at.y >= 3200 || at.z >= 160)
					continue;
				const int cell = int(at.x) / 32 + 100 * (int(at.y) / 32) + 10000 * (int(at.z) / 16);
				if (cells.empty() || cells.back() != cell)
					cells.push_back(cell);
			}
	}
	std::sort(cells.begin(), cells.end());
	cells.erase(std::unique(cells.begin(), cells.end()), cells.end());
}

void CityMesh::expose(int cell, int direction, int neighbour)
{
	const int id = layout[cell];
	for (int d = 0; d < 5; d++)
	{
		if (neighbour >= 0 && d != direction)
			continue;
		for (const auto &r : patches(tiles[id], d, neighbour < 0 ? nullptr : &tiles[neighbour]))
			// Sides that the sprite never showed repeat those opposite.
			faces.push_back({{cell % 100, cell / 100 % 100, cell / 10000},
			                 id,
			                 d,
			                 r.plane,
			                 r.u,
			                 r.v,
			                 r.width,
			                 r.height,
			                 d % 2 ? id + 1024 * 31 : id});
	}
}

void CityMesh::unroll(const std::vector<Colour> &palette)
{
	const int rows = int(tiles.size()) / 32 * 64;
	std::vector<uint32_t> sheet(size_t(rows) * City3D::atlasWidth);
	for (size_t i = 1; i < tiles.size(); i++)
	{
		paintTile(tiles[i], tiles[0], tiles[0]);
		for (int y = 0; y < 64; y++)
			for (int x = 0; x < 80; x++)
			{
				const auto c =
				    palette[tiles[i].paint[clamp(y - 8, 0, 48) * 65 + clamp(x - 8, 0, 64)]];
				const uint32_t rgb = (c.r + 8) / 17 << 8 | (c.g + 8) / 17 << 4 | (c.b + 8) / 17;
				sheet[(i / 32 * 64 + y) * City3D::atlasWidth + i % 32 * 80 + x] = rgb << 12 | rgb;
			}
	}
	scene.swatches.insert(scene.swatches.begin(), sheet.begin(), sheet.end());
	std::set<City3D::Model *> moved;
	for (const auto &item : scene.instances)
		if (moved.insert(item.model.get()).second)
			for (auto &quad : item.model->quads)
				for (auto &uv : quad.uv)
					uv.y += rows;
}
} // namespace OpenApoc

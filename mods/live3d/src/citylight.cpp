#include "citylight.h"
#include "cityraster.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace OpenApoc
{
using namespace City3D;

CityLight CityLight::at(double hour, bool wet)
{
	using Color = Vec3<float>;
	CityLight light;
	// The viewer covers 6:00 to 22:00. Here dawn mirrors dusk, and after dark the moon
	// follows the path that the viewer starts at 19:00 and returns to the east by dawn.
	constexpr double midnight = 1 - 5 * .43;
	const double t = hour < 7    ? midnight + (-1 - midnight) * hour / 7
	                 : hour > 19 ? 1 - (hour - 19) * .43
	                             : clamp((hour - 12) / 5, -1., 1.);
	const float night = clamp(hour < 12 ? (7 - hour) / 2 : (hour - 17) / 2, 0., 1.);
	const float low = float(t * t);
	light.toSun = {2.1 * t, .37 - .9 * t * t, 1};
	light.sun = glm::normalize(light.toSun * Color{1, 1, rise});
	const auto ambient = glm::mix(Color{.57, .63, .73}, Color{.36, .41, .59}, low);
	const auto key = glm::mix(Color{.54, .45, .32}, Color{1.18, .62, .23}, low);
	light.sky = glm::mix(ambient, Color{.16, .225, .39}, night);
	light.sunColor = glm::mix(key, Color{.16, .21, .32}, night) * (wet ? .82f : 1.f);
	light.ground = light.sky * .38f;
	light.direction = float(t);
	light.night = night;
	light.wet = wet;
	return light;
}

namespace
{
// The same classes of colour as the viewer: a lit window at dusk, or blue glass.
bool warm(Colour day, Colour dusk)
{
	return dusk.r >= 224 && dusk.g >= 208 && dusk.b < 176 && day.r < 208;
}

struct Kind
{
	int luma;
	float relief, target, power;
	uint8_t glow;
	Kind(Colour c, Colour e)
	{
		luma = (c.r * 3 + c.g * 6 + c.b) / 10;
		const bool glass = c.b - c.r > 48 && c.b > 88, leaf = c.g > c.r + 14 && c.g > c.b + 8,
		           metal = !glass && (c.r > c.b + 42 || luma > 175);
		relief = glass ? .14f : leaf ? .8f : metal ? .38f : .55f;
		target = leaf ? 90.f : metal ? 176.f : glass ? 134.f : 141.f;
		power = glass ? .22f : leaf ? .32f : metal ? .4f : .54f;
		glow = e.r >= 224 && e.g >= 208 && e.b < 176 && c.r < 222 ? 255 : 0;
	}
};

// `kindAt` tells what an entry of the atlas looks like.
template <typename T, typename F>
std::vector<uint8_t> reliefMap(const std::vector<T> &atlas, F kindAt)
{
	const int rows = int(atlas.size() / atlasWidth);
	std::vector<uint8_t> out(atlas.size() * 4);
	const auto slope = [](float v) { return uint8_t(clamp(128 + v + .5f, 0.f, 255.f)); };
	for (int y = 0; y < rows; y++)
		for (int x = 0; x < atlasWidth; x++)
		{
			const size_t i = size_t(y) * atlasWidth + x;
			const Kind &kind = kindAt(atlas[i]);
			const int v = kind.luma;
			const auto sample = [&](int dx, int dy)
			{
				const int a = x + dx, b = y + dy;
				return a < 0 || b < 0 || a >= atlasWidth || b >= rows
				           ? v
				           : kindAt(atlas[size_t(b) * atlasWidth + a]).luma;
			};
			const int left = sample(-1, 0), right = sample(1, 0), up = sample(0, -1),
			          down = sample(0, 1);
			const float mean = (v * 4 + left + right + up + down + sample(-4, 0) + sample(4, 0) +
			                    sample(0, -4) + sample(0, 4)) /
			                   12.f;
			out[i * 4] = slope(kind.relief * (left - right));
			out[i * 4 + 1] = slope(kind.relief * (up - down));
			out[i * 4 + 2] = uint8_t(
			    128 * clamp(std::pow(kind.target / (mean + 15), kind.power), .72f, 1.65f) + .5f);
			out[i * 4 + 3] = kind.glow;
		}
	return out;
}
} // namespace

namespace
{
// Fill the cells between the lowest and highest surface of one model, see fill() in lighting.js.
void fillSolid(std::vector<uint8_t> &solids, const Instance &item, double bottom)
{
	const auto low = [](double v) { return std::max(0, int(std::floor(v / 8)) - 1); };
	const auto high = [](double v) { return std::min(400, int(std::ceil(v / 8)) + 1); };
	const int x0 = low(item.center.x - item.radius), y0 = low(item.center.y - item.radius),
	          w = high(item.center.x + item.radius) - x0,
	          d = high(item.center.y + item.radius) - y0;
	if (w <= 0 || d <= 0)
		return;
	struct Cell
	{
		uint16_t hits = 0; // of four by four samples
		bool up = false;   // whether the lowest surface faces up
		float low = 1e9f, high = 0;
	};
	std::vector<Cell> cells(size_t(w) * d);
	for (const auto &q : item.model->quads)
		for (int j : {1, 2})
		{
			const Point a = item.world(q.points[0]), b = item.world(q.points[j]) - a,
			            c = item.world(q.points[j + 1]) - a;
			const double area = det(b, c);
			if (std::abs(area) < 1e-5)
				continue;
			const auto first = [](double v, int from) { return std::max(from * 4, int(v / 2)); };
			const auto last = [](double v, int to) { return std::min<double>(to * 4, v / 2); };
			const double right = last(a.x + std::max({0., b.x, c.x}), x0 + w),
			             lower = last(a.y + std::max({0., b.y, c.y}), y0 + d);
			for (int k = first(a.y + std::min({0., b.y, c.y}), y0); k < lower; k++)
				for (int i = first(a.x + std::min({0., b.x, c.x}), x0); i < right; i++)
				{
					const Point p{2 * i + 1 - a.x, 2 * k + 1 - a.y, 0};
					const double r = det(p, c) / area, t = det(b, p) / area;
					if (r < 0 || t < 0 || r + t > 1)
						continue;
					auto &cell = cells[size_t(k / 4 - y0) * w + i / 4 - x0];
					const float h = float(a.z + b.z * r + c.z * t);
					if (h < cell.low)
					{
						cell.low = h;
						cell.up = area > 0;
					}
					cell.high = std::max(cell.high, h);
					cell.hits |= 1 << (k % 4 * 4 + i % 4);
				}
		}
	for (int i = 0; i < w * d; i++)
	{
		const auto &cell = cells[i];
		// Trees and poles cover too little of a cell to count.
		if (std::bitset<16>(cell.hits).count() < 8)
			continue;
		// Nothing closes the bottom of a building that stands on the ground.
		const double from = cell.up ? bottom : cell.low;
		for (long z = std::max(0L, std::lround(from / 8));
		     z < std::min(24L, std::lround(cell.high / 8)); z++)
			solids[z * 160000 + (y0 + i / w) * 400 + x0 + i % w] = 255;
	}
}
} // namespace

CityLightMap::CityLightMap(const CityMesh &mesh, const std::vector<Colour> &day,
                           const std::vector<Colour> &dusk, const std::vector<uint8_t> *cleared)
    : occupancy(400 * 400 * 24), solids(400 * 400 * 24), lamps(400 * 400 * 4 * lampSlots),
      radiance(200 * 200 * 12 * 4)
{
	const auto inject = [&](Point p, Vec3<int> color)
	{
		if (p.x < 0 || p.y < 0 || p.z < 0 || p.x >= 3200 || p.y >= 3200 || p.z >= 192)
			return;
		auto texel = &radiance[(int(p.z) / 16 * 40000 + int(p.y) / 16 * 200 + int(p.x) / 16) * 4];
		for (int i = 0; i < 3; i++)
			texel[i] = std::max<int>(texel[i], color[i]);
	};
	const bool published = !mesh.scene.swatches.empty();
	const auto gone = [&](Point p)
	{
		return cleared && p.x >= 0 && p.y >= 0 && p.z >= 0 && p.x < 3200 && p.y < 3200 &&
		       p.z < 160 && (*cleared)[int(p.z) / 16 * 10000 + int(p.y) / 32 * 100 + int(p.x) / 32];
	};
	for (const auto &item : mesh.scene.instances)
	{
		const auto &quads = item.model->quads;
		double low = INFINITY, high = -INFINITY;
		for (const auto &q : quads)
			for (const auto &p : q.points)
			{
				low = std::min(low, p.z);
				high = std::max(high, p.z);
			}
		// A street lamp: five pole faces and six head faces, see cityvegetation.cpp. Its
		// pole is far thinner than an 8-unit cell and must not block the open sky.
		const bool lamp =
		    !published && quads.size() == 11 && low == 2 && std::abs(high - 15.6) <= .01;
		if (high - low >= 12 && item.radius >= 8)
			fillSolid(solids, item, item.center.z + low);
		double score = 0;
		Point roof{};
		for (const auto &q : quads)
			for (int j : {1, 2})
			{
				const Point a = item.world(q.points[0]), b = item.world(q.points[j]),
				            c = item.world(q.points[j + 1]);
				const double area = std::abs(det(b - a, c - a));
				if (area >= 1e-5)
				{
					const Point mid = (a + b + c) / 3.;
					// The middle of a large, almost level roof, for lightning.
					const double rank = mid.z + std::sqrt(area) * .25;
					if (mid.z >= 26 && area > 24 &&
					    std::max(std::abs(a.z - b.z), std::abs(a.z - c.z)) < 3 && rank > score)
					{
						roof = mid;
						score = rank;
					}
					if (!lamp)
						raster(
						    {3200, 3200}, a, b, c,
						    [&](int i, double r, double t)
						    {
							    const int h = std::lround(a.z + (b.z - a.z) * r + (c.z - a.z) * t);
							    if (h >= 0 && h < 192)
								    occupancy[h / 8 * 160000 + i / 3200 / 8 * 400 + i % 3200 / 8] =
								        255;
						    });
				}
				// Lit windows and blue glass throw their colour into the street.
				const Point mid = (a + b + c) / 3.;
				if (published)
				{
					// Lava and crystals colour the rock around them, see lighting.js.
					const bool crystal = q.receiver == 4;
					if ((!crystal && q.receiver != 3) || gone(mid))
						continue;
					const auto uv = (q.uv[0] + q.uv[j] + q.uv[j + 1]) / 3.f;
					const auto ink =
					    mesh.scene.swatches[size_t(uv.y) * atlasWidth + size_t(uv.x)] >> 12;
					const Vec3<int> tint{int(ink >> 8 & 15) * 17, int(ink >> 4 & 15) * 17,
					                     int(ink & 15) * 17};
					if (crystal)
						inject(mid, tint * 3 / 5);
					else if (tint.x - tint.z > 110)
						inject(mid + Point{0, 0, 4}, {255, 100, 24});
					continue;
				}
				if (item.center.z + high <= 21 || mid.z <= 21 ||
				    std::max({a.z, b.z, c.z}) - std::min({a.z, b.z, c.z}) < 1)
					continue;
				const auto uv = (q.uv[0] + q.uv[j] + q.uv[j + 1]) / 3.f;
				const int u = clamp(int(uv.x), 0, atlasWidth - 1),
				          v = clamp(int(uv.y), 0, atlasHeight - 1);
				const int index = mesh.scene.atlas[size_t(v) * atlasWidth + u];
				if (!index)
					continue;
				if (warm(day[index], dusk[index]))
					inject(mid, {255, 145, 64});
				else if (day[index].b - day[index].r >= 96)
					inject(mid, {62, 109, 191});
			}
		if (score > 0)
			rooftops.push_back(roof);
		if (!lamp)
			continue;
		const Point head = (item.world(quads[9].points[0]) + item.world(quads[9].points[2])) * .5;
		const double x = head.x, y = head.y, z = item.center.z + 15;
		inject({x, y, z - 8}, {200, 120, 50});
		const int cx = int(x) / 8, cy = int(y) / 8;
		// Each cell lists the lamps in reach, nearest first, so pools of light add up.
		for (int j = std::max(0, cy - 5); j <= std::min(399, cy + 5); j++)
			for (int i = std::max(0, cx - 5); i <= std::min(399, cx + 5); i++)
			{
				const double dx = x - 8 * i - 4, dy = y - 8 * j - 4, d = std::hypot(dx, dy);
				// 35 units of light and the distance from a cell's center to its corner
				if (d >= 41)
					continue;
				auto first = lamps.begin() + (j * 400 + i) * 4 * lampSlots;
				const auto end = first + 4 * lampSlots;
				auto slot = first;
				while (slot != end && slot[3] >= 255 - d * 5)
					slot += 4;
				if (slot == end)
					continue;
				std::copy_backward(slot, end - 4, end);
				slot[0] = uint8_t(clamp(128 + dx * 2, 0., 255.));
				slot[1] = uint8_t(clamp(128 + dy * 2, 0., 255.));
				slot[2] = uint8_t(z);
				slot[3] = uint8_t(255 - d * 5);
			}
	}
	if (cleared)
		for (int z = 0; z < 20; z++)
			for (int y = 0; y < 400; y++)
				for (int x = 0; x < 400; x++)
					if ((*cleared)[z / 2 * 10000 + y / 4 * 100 + x / 4])
						occupancy[z * 160000 + y * 400 + x] = solids[z * 160000 + y * 400 + x] = 0;
	// Spread the light to its neighbours, less through occupied cells.
	for (int z = 0; z < 12; z++)
		for (int y = 0; y < 200; y++)
			for (int x = 0; x < 200; x++)
			{
				const int p = 2 * (x + 400 * y + 160000 * z);
				radiance[4 * (x + y * 200 + z * 40000) + 3] = occupancy[p] | occupancy[p + 160000];
			}
	auto spread = radiance;
	for (int step = 0; step < 4; step++)
	{
		const auto &from = step % 2 ? spread : radiance;
		auto &to = step % 2 ? radiance : spread;
		for (int z = 1; z < 11; z++)
			for (int y = 1; y < 199; y++)
				for (int x = 1; x < 199; x++)
				{
					const int i = 4 * (x + y * 200 + z * 40000);
					const float weight = from[i + 3] ? .115f : .156f;
					for (int k = i; k < i + 3; k++)
						to[k] = uint8_t(std::max<float>(
						    from[k],
						    std::min(255.f, weight * (from[k - 4] + from[k + 4] + from[k - 800] +
						                              from[k + 800] + from[k - 160000] +
						                              from[k + 160000]))));
				}
	}
	std::vector<Kind> kinds;
	if (published)
	{
		// The upper half of a swatch is its colour by day.
		for (int i = 0; i < 4096; i++)
		{
			const auto level = [i](int shift) { return uint8_t((i >> shift & 15) * 17); };
			const Colour c{level(8), level(4), level(0)};
			kinds.emplace_back(c, c);
		}
		relief = reliefMap(mesh.scene.swatches,
		                   [&](uint32_t swatch) -> const Kind & { return kinds[swatch >> 12]; });
		return;
	}
	for (int i = 0; i < 256; i++)
		kinds.emplace_back(i ? day[i] : Colour{}, i ? dusk[i] : Colour{});
	relief =
	    reliefMap(mesh.scene.atlas, [&](uint8_t index) -> const Kind & { return kinds[index]; });
}
} // namespace OpenApoc

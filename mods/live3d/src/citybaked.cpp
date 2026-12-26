#include "citygl.h"
#include <algorithm>
#include <boost/property_tree/json_parser.hpp>
#include <cstring>
#include <istream>
#include <sstream>
#include <stdexcept>

namespace OpenApoc
{
using namespace City3D;

void BakedCity::drawSprites(const std::vector<uint8_t> &image, const CityCamera &camera,
                            Vec2<int> viewport, Vec2<int> size, bool dusk, Colour *pixels)
{
	if (image.size() != spriteBytes)
		throw std::runtime_error("Incomplete city sprite image");
	std::array<Colour, 256> palette;
	std::memcpy(palette.data(), image.data() + (dusk ? 1024 : 0), 1024);
	// Pixel centers on the 45°/30° plane. Use both viewport dimensions because
	// rounding the scaled framebuffer can change its aspect ratio slightly.
	auto p = camera.center;
	double u = 3200 + p.x - p.y, v = 160 + (p.x + p.y) / 2 - p.z;
	double dx = sqrt(2.) * viewport.x / (camera.scale * size.x),
	       dy = sqrt(2.) * viewport.y / (camera.scale * size.y);
	int left = std::max(0, int(ceil(size.x * .5 - u / dx - .5)));
	int right = std::min(size.x, int(ceil(size.x * .5 + (6400 - u) / dx - .5)));
	std::fill_n(pixels, size.x * size.y, Colour{0, 0, 0, 0});
	for (int y = 0; y < size.y; y++)
	{
		int row = int(floor(v + (y + .5 - size.y * .5) * dy));
		if (row < 0 || row >= 3360)
			continue;
		auto src = image.data() + 2048 + row * 6400;
		for (int x = left; x < right; x++)
			pixels[y * size.x + x] =
			    palette[src[clamp(int(floor(u + (x + .5 - size.x * .5) * dx)), 0, 6399)]];
	}
}

BakedCity BakedCity::decode(std::istream &input)
{
	auto read = [&](auto &data)
	{
		if (!input.read(reinterpret_cast<char *>(data.data()), data.size() * sizeof(data[0])))
			throw std::runtime_error("Incomplete MPD3 scene");
	};
	std::array<uint32_t, 5> header;
	read(header);
	auto [magic, area, shapes, count, metadata] = header;
	if (magic != 0x3344504d || area % 4096 || !area || area > 4096 * 4096 || !shapes ||
	    shapes > 100000 || count % 6 || !count || count / 6 > 65536 || metadata > 1024 * 1024)
		throw std::runtime_error("Invalid MPD3 header");
	std::vector<uint32_t> sizes(shapes);
	read(sizes);
	BakedCity city;
	auto &scene = city.mesh.scene;
	scene.swatches.resize(area);
	read(scene.swatches);
	if (*std::max_element(scene.swatches.begin(), scene.swatches.end()) > 0xffffff)
		throw std::runtime_error("Invalid MPD3 color");
	std::vector<std::array<float, 6>> placements(count / 6);
	read(placements);
	std::vector<sp<Model>> models;
	size_t remaining = 1000000;
	for (auto size : sizes)
	{
		if (size % 28 || size / 28 > remaining)
			throw std::runtime_error("Invalid MPD3 quad count");
		remaining -= size / 28;
		auto model = mksp<Model>();
		model->quads.resize(size / 28);
		for (auto &quad : model->quads)
		{
			std::array<int16_t, 28> v;
			read(v);
			for (int i = 0; i < 4; i++)
			{
				auto p = v.data() + 7 * i;
				if (p[3] != v[3] || p[6] != v[6] || p[6] < 0 || p[6] > 13 || p[4] < 0 ||
				    p[4] >= 4096 || p[5] < 0 || unsigned(p[5]) >= area / 4096)
					throw std::runtime_error("Invalid MPD3 material");
				quad.points[i] = {p[0] / 128., p[1] / 128., p[2] / 128.};
				quad.uv[i] = {p[4], p[5]};
			}
			quad.light = v[3] / 1024.f;
			quad.index = (v[6] & 1) ? 0 : -1;
			quad.receiver = v[6] >> 1;
		}
		models.push_back(model);
	}
	remaining = 3000000;
	for (auto [id, x, y, z, k, radius] : placements)
	{
		if (!(id >= 0 && id < shapes && id == std::floor(id) && k >= 0 && k <= 3 &&
		      k == std::floor(k) && radius > 0 && radius <= 3200 && x >= 0 && x <= 3200 && y >= 0 &&
		      y <= 3200 && z >= 0 && z <= 160))
			throw std::runtime_error("Invalid MPD3 placement");
		auto &model = models[size_t(id)];
		if (model->quads.size() > remaining)
			throw std::runtime_error("MPD3 scene too large");
		remaining -= model->quads.size();
		scene.instances.push_back({model, {x, y, z}, int(k), radius});
	}
	read(city.outside);
	std::string json(metadata, '\0');
	read(json);
	std::istringstream stream(json);
	boost::property_tree::ptree presets;
	boost::property_tree::read_json(stream, presets);
	// The Alien Dimension lists its sites, too.
	if (auto views = presets.get_child_optional("views"))
		presets = boost::property_tree::ptree(*views);
	for (auto &[key, row] : presets)
	{
		if (row.size() != 7)
			throw std::runtime_error("Invalid MPD3 camera");
		std::array<double, 7> v;
		std::transform(row.begin(), row.end(), v.begin(),
		               [](const auto &n) { return n.second.template get_value<double>(); });
		if (!(v[3] > 0 && v[4] > 0))
			throw std::runtime_error("Invalid MPD3 camera span");
		city.views.push_back({key, {v[0], v[1], v[2]}, v[3], v[4], v[5], v[6]});
	}
	if (city.views.empty())
		throw std::runtime_error("Missing MPD3 cameras");
	// Ties retain the baker's order: coplanar faces use the first depth sample.
	std::stable_sort(scene.instances.begin(), scene.instances.end(),
	                 [](const Instance &a, const Instance &b)
	                 {
		                 int row = int(a.center.y) / 128, other = int(b.center.y) / 128;
		                 return row == other ? a.center.x < b.center.x : row < other;
	                 });
	scene.skyline(city.mesh);
	return city;
}

int BakedCity::groundSet(int number, Point center) const
{
	// The same landmark key can represent a different building function on
	// another difficulty. Keep the distance and tie order used by camera.js.
	const std::map<std::string, int> terrain = {
	    {"1", 1},      {"2", number == 4 ? 6 : 7},
	    {"3", 28},     {"4", 28},
	    {"9", 2},      {"18", 14},
	    {"20", 3},     {"25", 15},
	    {"30", 12},    {"35", 11},
	    {"37", 10},    {"38", 6},
	    {"44", 8},     {"50", number == 1 ? 19 : 4},
	    {"52", 33},    {"53", number == 4 ? 19 : 27},
	    {"57", 32},    {"62", number == 2 ? 22 : number == 5 ? 26 : 25},
	    {"park", 11},  {"terminal", 8},
	    {"tubes", 35}, {"transfer", 35},
	    {"lift", 35}};
	int set = 2;
	double best = 96;
	for (auto &view : views)
	{
		auto it = terrain.find(view.key);
		auto d = std::hypot(view.center.x - center.x, view.center.y - center.y);
		if (it != terrain.end() && d < best)
		{
			best = d;
			set = it->second;
		}
	}
	return set;
}
} // namespace OpenApoc

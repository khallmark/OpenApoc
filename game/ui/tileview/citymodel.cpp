#include "citymodels.h"
#include "game/ui/tileview/citymesh.h"
#include <algorithm>
#include <cstring>
#include <glm/geometric.hpp>
#include <stdexcept>

namespace OpenApoc::City3D
{
void Model::quad(Point a, Point b, Point c, Point d, const Paint &paint, double light)
{
	Quad q{{a, b, c, d}, {}, float(light), paint.index};
	for (int i = 0; i < 4; i++)
	{
		auto p = q.points[i];
		q.uv[i] =
		    paint.project ? paint.project(p.x, p.y, p.z) : UV{paint.index + .5, atlasHeight - .5};
	}
	quads.push_back(q);
}

void Model::frustum(double x, double y, double w, double z, double X, double Y, double W, double Z,
                    const Sides &sides, const Paint &cap)
{
	auto corners = [](double a, double b, double r, double h)
	{
		return std::array<Point, 4>{
		    {{a - r, b - r, h}, {a + r, b - r, h}, {a + r, b + r, h}, {a - r, b + r, h}}};
	};
	auto l = corners(x, y, w, z), u = corners(X, Y, W, Z);
	constexpr double light[] = {.86, .83, 1, .97};
	for (int i = 0; i < 4; i++)
	{
		int j = (i + 1) % 4;
		quad(l[i], l[j], u[j], u[i], sides[i], light[i]);
	}
	if (cap.index >= 0 || cap.project)
		quad(u[0], u[1], u[2], u[3], cap);
}

sp<Model> authored(const std::string &name, const Pictures &pictures)
{
	auto model = mksp<Model>();
	for (const auto &part : cityParts)
	{
		if (part.name != name)
			continue;
		const auto read = [&](int offset, auto &value)
		{ std::memcpy(&value, part.file + offset, sizeof(value)); };
		const auto corner = [&](int vertex)
		{
			// The file has equal axes and Y up. The map's levels are lower than its tiles are wide.
			std::array<float, 3> p;
			read(part.points + vertex * 12, p);
			// Halves round up, as Math.round does in cityparts.js.
			const auto exact = [](double v) { return std::floor(v * 65536 + .5) / 65536; };
			return Point{exact(p[0]), exact(p[2]), exact(p[1] * std::sqrt(1.5))};
		};
		// The light of a face above 1 has an alpha below 1.
		const auto light = [&](int vertex)
		{
			std::array<uint16_t, 4> color;
			read(part.light + vertex * 8, color);
			return float(color[0]) / color[3];
		};
		const bool flat = part.ink >= 0;
		const auto paint = [&](int vertex) -> Vec2<float>
		{
			// As with any flat paint, clad() turns the ink into a material.
			if (flat)
				return {part.ink + .5f, atlasHeight - .5f};
			std::array<float, 2> place;
			read(part.places + vertex * 8, place);
			const auto picture = pictures.find(part.picture);
			if (picture == pictures.end())
				throw std::out_of_range(name + " needs the picture " + part.picture);
			return picture->second(place[0] * 256., place[1] * 256.);
		};
		std::vector<uint16_t> indices(part.count);
		std::memcpy(indices.data(), part.file + part.indices, part.count * 2);
		for (int i = 0; i < part.count; i += 3)
		{
			const int a = indices[i], b = indices[i + 1], c = indices[i + 2];
			// A triangle without a partner repeats its last corner.
			int d = c;
			if (i + 5 < part.count && indices[i + 3] == a && indices[i + 4] == c)
			{
				d = indices[i + 5];
				i += 3;
			}
			model->quads.push_back({{corner(a), corner(b), corner(c), corner(d)},
			                        {paint(a), paint(b), paint(c), paint(d)},
			                        light(a),
			                        part.ink});
		}
	}
	if (model->quads.empty())
		throw std::out_of_range("The City's GLB models have no " + name);
	return model;
}

bool hasAuthored(const std::string &name)
{
	return std::any_of(std::begin(cityParts), std::end(cityParts),
	                   [&](const auto &part) { return part.name == name; });
}

int Builder::tile(int p) const { return p < 0 || p >= 100000 ? 0 : mesh.layout[p]; }
int Builder::sprite(int t, int u, int v) const
{
	return t < int(mesh.tiles.size()) && u >= 0 && v >= 0 && u < 65 && v < 49
	           ? mesh.tiles[t].sprite[v * 65 + u]
	           : 0;
}
bool Builder::occupied(int t, int i) const
{
	return t < int(mesh.tiles.size()) && i >= 0 && i < 16384 && mesh.tiles[t].solid[i];
}

Instance &Builder::place(sp<Model> shape, int p, int k, int levels, double radius, Part kind)
{
	for (int i = 0; i < levels; i++)
		scene.parts[p + i * 10000] = kind;
	scene.instances.push_back(
	    {shape, {p % 100 * 32 + 16, p / 100 % 100 * 32 + 16, p / 10000 * 16}, k, radius});
	return scene.instances.back();
}

Sheet Builder::stack(std::initializer_list<int> ids)
{
	Rows rows;
	for (int id : ids)
		rows.push_back({id});
	return composite(rows);
}

Sheet Builder::sheet(int w, int h, int gap)
{
	if (sheetX + w + gap > atlasWidth)
	{
		sheetX = 8;
		sheetY += rowHeight + 12;
		rowHeight = 0;
	}
	if (sheetY < atlasHeight && sheetY + h >= atlasHeight - 1)
	{
		sheetX = 8;
		sheetY = atlasHeight;
		rowHeight = 0;
	}
	Sheet s{sheetX, sheetY, w, h};
	sheetX += w + gap;
	rowHeight = std::max(rowHeight, h);
	if ((sheetY + h) * atlasWidth > int(scene.atlas.size()))
		scene.atlas.resize((sheetY + h + 7) / 8 * 8 * atlasWidth);
	return s;
}

// Indexed relief from small unoccluded sprite patches. Keep each finish on
// its own palette ramp so the highlights follow the change to dusk.
void Builder::clad(Model &model, bool enamel)
{
	constexpr int finishes[][8] = {
	    {6, 11, 490, 19, 8, 14, 10, 7},      {16, 19, 229, 45, 18, 11, 10, 17},
	    {20, 25, 398, 20, 30, 16, 8, 23},    {25, 27, 558, 7, 24, 18, 9, 27},
	    {28, 39, 317, 34, 16, 14, 10, 36},   {52, 63, 384, 24, 27, 6, 8, 106},
	    {64, 65, 770, 30, 11, 11, 11, 64},   {66, 75, 248, 23, 21, 9, 8, 72},
	    {76, 85, 766, 16, 16, 32, 9, 84},    {85, 87, 206, 13, 27, 12, 8, 87},
	    {88, 99, 907, 40, 8, 7, 4, 93},      {100, 111, 384, 24, 27, 6, 8, 106},
	    {112, 123, 900, 18, 9, 29, 13, 122}, {124, 135, 638, 27, 15, 22, 12, 129},
	    {136, 142, 247, 11, 30, 8, 4, 140},  {143, 147, 476, 10, 10, 10, 10, 21},
	    {148, 159, 370, 32, 5, 7, 7, 149},   {172, 183, 672, 22, 20, 13, 8, 178},
	    {184, 195, 523, 29, 21, 20, 12, 22}, {196, 207, 229, 45, 18, 11, 10, 17},
	    {208, 215, 770, 30, 11, 11, 11, 64}, {224, 229, 909, 26, 23, 10, 8, 225},
	    {230, 244, 476, 10, 10, 10, 10, 21}};
	constexpr int side = 80;
	for (auto &q : model.quads)
	{
		int c = q.index;
		if (c < 0)
			continue;
		auto &mat = (enamel ? enamels : materials)[c];
		if (!mat.panel.w && enamel)
		{
			// A few cool highlights, spaced like the flecks on the cheek of the fin's sprite.
			mat.panel = sheet(side, side, 8);
			mat.width = 11;
			mat.height = 12;
			const int highlight = c == 87 ? 241 : c == 6 || c == 16 || c == 66 ? c + 1 : c - 1;
			for (int y = 0; y < side; y++)
				for (int x = 0; x < side; x++)
					pixel(mat.panel.x + x, mat.panel.y + y) =
					    sprite(474, 24 + x % 11, 12 + y % 12) == 146 ? highlight : c;
		}
		if (!mat.panel.w)
		{
			for (auto &[lo, hi, t, u, v, w, h, mid] : finishes)
			{
				if (c < lo || c > hi)
					continue;
				mat.panel = sheet(side, side, 8);
				mat.width = w;
				mat.height = h;
				int contrast = lo == 6 || lo == 66 ? 1 : 2;
				for (int y = 0; y < side; y++)
					for (int x = 0; x < side; x++)
					{
						int sample = sprite(t, u + x % w, v + y % h);
						if (t == 766)
							sample = sample == 144 ? 85 : sample == 194 ? 83 : sample;
						int delta = sample ? clamp(sample - mid, -contrast, contrast) : 0;
						pixel(mat.panel.x + x, mat.panel.y + y) = clamp(c + delta, lo, hi);
					}
				break;
			}
			if (!mat.panel.w)
				continue;
		}
		const auto &p = q.points;
		auto n = glm::abs(glm::cross(p[2] - p[0], p[3] - p[1]));
		double largest = std::max({n.x, n.y, n.z}) - 1e-7;
		int axis = n.x >= largest ? 0 : n.y >= largest ? 1 : 2;
		bool wall = axis != 2 && n[axis] >= 1024 && !(c >= 224 && c <= 229);
		// Break up repetition on broad walls using the same 32-bit hash as modules.js.
		if (wall && !mat.wall.w)
		{
			mat.wall = sheet(side, side, 8);
			for (int y = 0; y < side; y++)
				for (int x = 0; x < side; x++)
				{
					int row = y / 2, col = (x + (row & 1)) / 2;
					uint32_t id = (row * side + col) * 0x9e3779b1u;
					uint32_t seed = (id ^ (id >> 16)) * 0x85ebca6bu;
					pixel(mat.wall.x + x, mat.wall.y + y) =
					    pixel(mat.panel.x + (x + (seed >> 16)) % mat.width,
					          mat.panel.y + (y + (seed & 65535)) % mat.height);
				}
		}
		auto coordinate = [&](int j, int period, int sign)
		{
			double low = sign * p[0][j], high = low;
			for (auto v : p)
			{
				low = std::min(low, sign * v[j]);
				high = std::max(high, sign * v[j]);
			}
			double span = high - low;
			double start = wall ? clamp(40 + low, 6., std::max(6., 74 - span))
			                    : 6 + low - period * floor((low + 1e-7) / period);
			double scale = std::min(1., (74 - start) / std::max(1., span));
			return [=](Point v) { return start + (sign * v[j] - low) * scale; };
		};
		auto u = coordinate(axis == 0 ? 1 : 0, mat.width, 1);
		auto v = coordinate(axis == 2 ? 1 : 2, mat.height, axis == 2 ? 1 : -1);
		for (int i = 0; i < 4; i++)
			q.uv[i] = (wall ? mat.wall : mat.panel)(u(p[i]), v(p[i]));
		q.index = -1;
	}
}

// Map parts that stand alone: rubble, sheds, road legs and single odd parts. Each
// has a node of its own in the City's GLB models, named after its number there.
void Builder::scenery()
{
	std::map<int, sp<Model>> models;
	for (int p = 0; p < 100000; p++)
	{
		const int t = tile(p);
		if (!t || scene.parts[p] != Part::Original)
			continue;
		if (!models.count(t))
		{
			const auto name = "scenery-" + std::to_string(t);
			auto &model = models[t];
			if (!hasAuthored(name))
				continue;
			auto pictures = paving;
			pictures["tile"] = [t](double u, double v) { return tileUV(t, u, v); };
			model = authored(name, pictures);
			clad(*model);
		}
		if (models[t])
			place(models[t], p, 0, 1, 24, Part::Rebuilt);
	}
}

// Reassemble multi-storey sprites before sampling a wall. The floor above often
// masks rubble or windows painted on the tile below.
Sheet Builder::composite(const Rows &rows, int size)
{
	int w = size * 64 + 1, h = int(rows.size()) * 16 + size * 32 + 1;
	auto s = sheet(w, h);
	for (int k = 0; k < int(rows.size()); k++)
		for (int i = 0; i < int(rows[k].size()); i++)
		{
			int id = rows[k][i];
			if (!id)
				continue;
			int x = i % size, y = i / size, l = s.x + 32 * (size - 1 + x - y),
			    top = s.y + 16 * (int(rows.size()) - 1 - k + x + y);
			for (int b = 0; b < 49; b++)
				for (int a = 0; a < 65; a++)
					if (int c = sprite(id, a, b))
						pixel(l + a, top + b) = c;
		}
	for (int i = s.x; i < s.x + w; i++)
	{
		uint8_t last = 0;
		for (int dir : {1, -1})
			for (int j = 0; j < h; j++)
			{
				auto &c = pixel(i, s.y + (dir == 1 ? j : h - j - 1));
				if (c)
					last = c;
				else
					c = last;
			}
	}
	return s;
}

Builder::Builder(CityMesh &mesh) : mesh(mesh), scene(mesh.scene), footprints(10000), group(100000)
{
	scene = {};
	scene.parts.resize(100000);
	scene.atlas.resize(atlasWidth * atlasHeight);
	for (int i = 0; i < int(mesh.lots.size()); i++)
	{
		auto lot = mesh.lots[i];
		if (!Rect<int>(0, 0, 100, 100).within(lot))
			continue;
		for (int y = lot.p0.y; y < lot.p1.y; y++)
			for (int x = lot.p0.x; x < lot.p1.x; x++)
				footprints[y * 100 + x] = i + 1;
	}
	pairFacades();
	modules();
	buildings();
	vegetation();
	transit();
	scenery();
	for (int p = 0; !aprons.empty() && p < 100000; p++)
		if (const int t = tile(p);
		    (t == 934 || t == 941 || t == 942 || (t >= 875 && t <= 883)) && aprons.count(apron(p)))
			scene.decks.push_back(p);
	std::stable_sort(scene.instances.begin(), scene.instances.end(),
	                 [](const Instance &a, const Instance &b)
	                 {
		                 int ay = int(a.center.y) / 128, by = int(b.center.y) / 128;
		                 return ay == by ? a.center.x < b.center.x : ay < by;
	                 });
}

// Match connected storeys, not entire lots: a courtyard may contain several towers.
void Builder::pairFacades()
{
	std::map<std::tuple<int, int, int>, double> scores;
	auto similar = [&](int a, int b, int flip)
	{
		auto [it, inserted] = scores.try_emplace({a, b, flip});
		if (inserted)
		{
			int both = 0, either = 0;
			for (int z = 2; z < 16; z += 4)
				for (int y = 2; y < 32; y += 4)
					for (int x = 2; x < 32; x += 4)
					{
						bool l = occupied(a, x + 32 * y + 1024 * z),
						     r = occupied(b, (flip & 1 ? 31 - x : x) +
						                         32 * (flip & 2 ? 31 - y : y) + 1024 * z);
						both += l && r;
						either += l || r;
					}
			it->second = double(both) / std::max(1, either);
		}
		return it->second;
	};
	auto part = [&](int p) { return tile(p) > 133 && mesh.tiles[tile(p)].building; };
	for (int seed = 10000; seed < 100000; seed++)
	{
		const int lot = footprints[seed % 10000];
		if (!lot || group[seed] || !part(seed))
			continue;
		std::vector<int> floor{seed};
		group[seed] = seed;
		int l = 99, r = 0, b = 9900, f = 0;
		for (size_t i = 0; i < floor.size(); i++)
		{
			int p = floor[i], x = p % 100, y = p % 10000 - x;
			l = std::min(l, x);
			r = std::max(r, x);
			b = std::min(b, y);
			f = std::max(f, y);
			for (int q : {p - 1, p + 1, p - 100, p + 100})
				if (q / 10000 == seed / 10000 && !group[q] && footprints[q % 10000] == lot &&
				    part(q))
				{
					group[q] = seed;
					floor.push_back(q);
				}
		}
		for (int flip : {3, 1, 2})
		{
			auto reflect = [&](int p)
			{
				int x = p % 100;
				return p + (flip & 1 ? l + r - 2 * x : 0) +
				       (flip & 2 ? b + f - 2 * (p % 10000 - x) : 0);
			};
			double total = 0;
			for (int p : floor)
			{
				int q = reflect(p);
				if (group[q] == seed)
					total += similar(tile(p), tile(q), flip);
			}
			if (total < floor.size() * .82)
				continue;
			for (int p : floor)
			{
				int q = reflect(p);
				if (group[q] != seed || similar(tile(p), tile(q), flip) < .8 ||
				    (tile(q) >= 356 && tile(q) <= 369))
					continue;
				for (int axis : {0, 1})
				{
					int step = axis ? 100 : 1;
					if ((flip & (1 << axis)) && group[p - step] != seed &&
					    (q + step >= 100000 || group[q + step] != seed))
						partners.try_emplace(p * 2 + axis, q, flip == 3);
				}
			}
		}
	}
}

int Builder::opposite(int p, int axis, int d, int along, int level) const
{
	const int step = axis ? 100 : 1;
	auto find = [&](int t, bool reverse)
	{
		int row = level * 1024 + (reverse ? 31 - along : along) * (axis ? 1 : 32);
		for (int i = 31; i >= 0; i--)
			if (occupied(t, row + i * (axis ? 32 : 1)))
				return t + 1024 * i + (reverse ? 32768 : 0);
		return 0;
	};
	auto pair = partners.find(p * 2 + axis);
	if (pair != partners.end())
		if (int result = find(tile(pair->second.first), pair->second.second))
			return result;
	int end = p;
	if (group[p])
		while (end + step < 100000 && group[end + step] == group[p])
			end += step;
	for (int i = end; i >= p; i -= step)
	{
		if (i != p && tile(i) >= 356 && tile(i) <= 369)
			continue;
		if (int result = find(tile(i), false))
			return result;
	}
	return tile(p) + 1024 * (31 - d);
}

} // namespace OpenApoc::City3D

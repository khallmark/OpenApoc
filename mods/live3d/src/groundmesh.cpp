#include "groundgl.h"
#include <algorithm>
#include <boost/property_tree/json_parser.hpp>
#include <cmath>
#include <cstring>
#include <set>
#include <sstream>
#include <stdexcept>

namespace OpenApoc
{
namespace
{
template <size_t N>
std::array<int, N> numbers(const boost::property_tree::ptree &row, size_t extra = 0)
{
	if (row.size() < N || row.size() > N + extra)
		throw std::runtime_error("Invalid ground metadata row");
	std::array<int, N> values;
	size_t i = 0;
	for (auto &field : row)
	{
		if (i == N)
			break;
		auto value = field.second.get_value<int>();
		if (value < 0)
			throw std::runtime_error("Negative ground metadata value");
		values[i++] = value;
	}
	return values;
}

// Keep in step with plainFloors in ground/renderer.js. These Offices floors
// have the collision shape of the grate, sprite 3, but the art paints them
// solid. Draw them with the slab, the first mesh in the pack.
void plainFloors(GroundMesh &map)
{
	if (map.tileset != "06OFFICE")
		return;
	constexpr std::array<int, 5> floors{15, 35, 36, 47, 48};
	constexpr int slab = 36;
	if (map.vertices.size() < slab * 8)
		throw std::runtime_error("Missing floor slab");
	std::vector<GroundMesh::Batch> runs;
	for (const auto &batch : map.batches)
	{
		bool last = false;
		for (int i = 0; i < batch.copies; i++)
		{
			size_t offset = batch.offset + i * sizeof(map.instances[0]);
			int sprite = map.instances[offset / sizeof(map.instances[0])][3] >> 3;
			bool plain = std::find(floors.begin(), floors.end(), sprite) != floors.end();
			if (i && plain == last)
			{
				runs.back().copies++;
				continue;
			}
			runs.push_back(batch);
			runs.back().offset = offset;
			runs.back().copies = 1;
			if (plain)
			{
				runs.back().start = 0;
				runs.back().count = slab;
			}
			last = plain;
		}
	}
	map.batches = std::move(runs);
}
} // namespace

GroundMesh GroundMesh::decode(const std::vector<uint8_t> &data, size_t layout)
{
	GroundMesh map;
	size_t cursor = 0, end = data.size();
	auto read = [&](auto &dest, size_t count)
	{
		size_t stride = sizeof(dest[0]);
		if (count > (end - cursor) / stride)
			throw std::runtime_error("Incomplete ground scene");
		dest.resize(count);
		std::memcpy(dest.data(), data.data() + cursor, count * stride);
		cursor += count * stride;
	};
	std::vector<uint32_t> header;
	read(header, 4);
	bool full = header[0] == 0x32444e47;
	unsigned width = full ? 2048 : 1024, length = header[1], area = header[2];
	if ((!full && header[0] != 0x31444e47) || !length || length % 24 || !area || area % width ||
	    area > width * 4096 || header[3] > end - cursor)
		throw std::runtime_error("Invalid ground scene header");
	end -= header[3];
	map.atlasSize = {width, area / width};
	read(map.vertices, length);
	if (full)
		read(map.atlas, area);
	else
	{
		std::vector<uint16_t> reduced;
		read(reduced, area);
		auto expand = [](int n) { return ((n & 31) << 3) | ((n & 31) >> 2); };
		map.atlas.reserve(area);
		for (auto c : reduced)
			map.atlas.emplace_back(expand(c >> 10), expand(c >> 5), expand(c),
			                       c & 0x8000 ? 255 : 0);
	}
	std::istringstream json(std::string(data.begin() + end, data.end()));
	boost::property_tree::ptree metadata;
	boost::property_tree::read_json(json, metadata);
	map.tileset = metadata.get<std::string>("set.id", "");
	auto readIds = [&](const char *key, std::vector<int> &dest)
	{
		if (auto ids = metadata.get_child_optional(key))
			for (const auto &id : *ids)
				dest.push_back(id.second.get_value<int>());
	};
	readIds("finishes", map.finishes);
	readIds("tops", map.tops);
	if (auto rotor = metadata.get_child_optional("rotor"); rotor && !rotor->empty())
	{
		map.rotorStart = rotor->get<int>("start");
		map.rotorCount = rotor->get<int>("count");
		if (map.rotorStart < 0 || map.rotorCount < 0 || map.rotorCount % 3 ||
		    size_t(map.rotorStart) + map.rotorCount > length / 8)
			throw std::runtime_error("Invalid lift rotor");
	}
	size_t index = 0;
	for (auto &view : metadata.get_child("views"))
	{
		auto [x, y, z] = numbers<3>(view.second.get_child("size"));
		if (!x || !y || !z || double(x) * y * z > 4000000)
			throw std::runtime_error("Invalid ground dimensions");
		map.keys.push_back(view.second.get<std::string>("key"));
		map.titles.push_back(view.second.get<std::string>("title", std::to_string(index + 1)));
		size_t copies = 0;
		for (auto &batch : view.second.get_child("batches"))
		{
			auto [start, count, n, floor] = numbers<4>(batch.second, 2);
			if (!n || count % 3 || size_t(start) + count > length / 8 || floor >= z)
				throw std::runtime_error("Invalid ground batch");
			if (index == layout)
			{
				auto attr = std::next(batch.second.begin(), 4);
				bool glass = attr != batch.second.end() && (attr++)->second.get_value<bool>();
				map.batches.push_back({start, count, n, floor, copies * 8, glass,
				                       attr == batch.second.end() ? "" : attr->second.data()});
			}
			copies += n;
			if (copies > (end - cursor) / (full ? 16 : 8))
				throw std::runtime_error("Incomplete ground placements");
		}
		if (index++ != layout)
		{
			cursor += copies * (full ? 16 : 8);
			continue;
		}
		if (!copies)
			throw std::runtime_error("Empty ground layout");
		map.label = view.second.get<std::string>("label");
		map.size = {x, y, z};
		map.level = view.second.get<int>("floor", 0);
		if (!map.level)
			for (auto &b : map.batches)
				map.level = std::max(map.level, b.floor + 1);
		read(map.instances, copies);
		if (full)
			read(map.sprites, copies);
		plainFloors(map);
	}
	if (cursor != end || map.instances.empty())
		throw std::runtime_error("Invalid ground layout");
	map.layouts = index;
	return map;
}

namespace
{
// Equal votes go to the first finish encountered along the wall.
struct PaintVotes
{
	std::vector<std::pair<int, int>> entries;
	int total = 0;
	void add(int id)
	{
		if (id < 0)
			return;
		++total;
		for (auto &[key, n] : entries)
			if (key == id)
			{
				++n;
				return;
			}
		entries.emplace_back(id, 1);
	}
	int count(int id) const
	{
		for (auto [key, n] : entries)
			if (key == id)
				return n;
		return 0;
	}
	int best() const
	{
		int result = -1, most = 0;
		for (auto [key, n] : entries)
			if (n > most)
			{
				result = key;
				most = n;
			}
		return result;
	}
};
} // namespace

// Mirror renderer.js rearFinishes on the intact layout. Damage hides placements
// without repainting the surviving walls.
std::vector<uint16_t> GroundMesh::rearFinishes(const std::vector<int> &windows) const
{
	const int w = size.x, h = size.y, d = size.z, plane = w * h;
	std::set<int> plain(finishes.begin(), finishes.end()), rims(tops.begin(), tops.end());
	for (int id : windows)
		plain.erase(id);
	std::vector<uint16_t> rear(instances.size());
	std::vector<int> blocks(plane * d), roof(plane, -1), met(plane * d);
	std::vector<int> walls[2] = {std::vector<int>(plane * d, -1), std::vector<int>(plane * d, -1)};
	for (const auto &batch : batches)
		for (int j = 0; j < batch.copies; ++j)
		{
			int i = batch.offset / 8 + j;
			auto [x, y, z, c] = instances[i];
			int id = c >> 3, k = c & 3;
			rear[i] = id;
			bool solid = plain.empty() || plain.count(id);
			if (k == 3)
				rear[i] = solid ? 65535 : rims.count(id) ? 65534 : id;
			if (x >= w || y >= h || z >= d)
				continue;
			int p = x + y * w, cell = p + z * plane;
			if (k == 3)
				blocks[cell] = solid ? 2 : 1;
			else if (!k)
				roof[p] = std::max(roof[p], int(z));
			else
				walls[k - 1][cell] = batch.glass ? -2 : i;
		}
	if (plain.empty())
		return rear;
	// Count enclosing walls in all four directions, including glass and masonry.
	for (int axis : {0, 1})
		for (int z = 0; z < d; ++z)
			for (int b = 0; b < (axis ? w : h); ++b)
			{
				bool seen = false;
				int length = axis ? h : w, stride = axis ? w : 1,
				    base = z * plane + b * (axis ? 1 : w);
				for (int a = 0; a < length; ++a)
				{
					int p = base + a * stride;
					seen |= walls[axis][p] != -1 || blocks[p] == 2;
					met[p] += seen;
				}
				seen = false;
				for (int a = length - 1; a >= 0; --a)
				{
					int p = base + a * stride;
					met[p] += seen;
					seen |= walls[axis][p] != -1 || blocks[p] == 2;
				}
			}
	for (int axis : {0, 1})
		for (int z = 0; z < d; ++z)
		{
			const int length = axis ? h : w, width = axis ? w : h;
			auto at = [&](int a, int b) { return axis ? b + a * w : a + b * w; };
			auto cell = [&](int a, int b) { return at(a, b) + z * plane; };
			auto wall = [&](int a, int b) { return walls[axis][cell(a, b)]; };
			auto covered = [&](int a, int b) { return roof[at(a, b)] > z; };
			// Small gaps surrounded by roof on both axes are stairwells.
			auto bare = [&](int a, int b)
			{
				if (covered(a, b))
					return false;
				auto gap = [](int n, int limit, auto covered)
				{
					int lo = n - 1, hi = n + 1;
					while (lo >= 0 && hi - lo < 7 && !covered(lo))
						--lo;
					while (hi < limit && hi - lo < 7 && !covered(hi))
						++hi;
					return hi - lo < 7 && lo >= 0 && hi < limit;
				};
				return !gap(b, width, [&](int n) { return covered(a, n); }) ||
				       !gap(a, length, [&](int n) { return covered(n, b); });
			};
			std::vector<int> paint(plane, -1);
			auto sprite = [&](int i) { return i < 0 ? -1 : instances[i][3] >> 3; };
			// Ignore isolated decorations but retain repeating patterns.
			for (int a = 0; a < length; ++a)
				for (int b = 0; b < width;)
				{
					if (wall(a, b) == -1)
					{
						++b;
						continue;
					}
					PaintVotes votes;
					int start = b;
					for (; b < width && wall(a, b) != -1; ++b)
					{
						int id = sprite(wall(a, b));
						if (plain.count(id) && !blocks[cell(a, b)])
							votes.add(id);
					}
					for (int n = start; n < b; ++n)
					{
						int id = sprite(wall(a, n));
						paint[at(a, n)] =
						    votes.total && 4 * votes.count(id) >= votes.total ? id : votes.best();
					}
				}
			auto front = [&](int a, int b)
			{
				auto open = [&](int c)
				{
					if (!covered(a, b))
						return !covered(c, b) && met[cell(c, b)] < 3;
					for (int n = c; n < c + 6 && n < length; ++n)
						if (covered(n, b))
							return false;
					return true;
				};
				int c = a + 1;
				while (c < length && !open(c))
					++c;
				if (c == length)
				{
					--c;
					while (c > length - 3 && c > a && wall(c, b) == -1)
						--c;
				}
				return c <= a || (c < length - 2 && !open(c)) || wall(c, b) == -1 ||
				               blocks[cell(c, b)] == 2
				           ? -1
				           : paint[at(c, b)];
			};
			PaintVotes floor;
			std::vector<int> cut;
			for (int a = 0; a < length; ++a)
				for (int first = 0; first < width;)
				{
					if (wall(a, first) == -1)
					{
						++first;
						continue;
					}
					int end = first, yard = 0, total = 0;
					for (; end < width && wall(a, end) != -1; ++end)
						if (a && bare(a - 1, end))
						{
							++total;
							yard += met[cell(a - 1, end)] < 3 || covered(a, end);
						}
					std::vector<std::pair<int, int>> room, run;
					PaintVotes inside, outside;
					int roofed = 0;
					for (int b = first; b < end; ++b)
					{
						int i = wall(a, b);
						if (i < 0 || !plain.count(sprite(i)))
							continue;
						if (paint[at(a, b)] >= 0)
							rear[i] = paint[at(a, b)];
						if (!a || (yard * 2 >= total && bare(a - 1, b)))
						{
							int id = front(a, b);
							run.emplace_back(i, id);
							outside.add(id);
							roofed += covered(a, b);
							continue;
						}
						int id = -1;
						for (int c = a - 1; c >= 0; --c)
						{
							if (blocks[cell(c, b)] == 2 || (bare(c, b) && met[cell(c, b)] < 3))
								break;
							if (wall(c, b) != -1)
							{
								id = paint[at(c, b)];
								break;
							}
						}
						if (!covered(a - 1, b))
						{
							room.emplace_back(i, id);
							inside.add(id);
						}
						else if (id >= 0)
							rear[i] = id;
					}
					if (inside.total * 2 >= int(room.size()))
						for (auto [i, id] : room)
							rear[i] = id < 0 ? inside.best() : id;
					bool whole =
					    outside.total >= (roofed * 2 >= int(run.size()) ? .4 : .6) * run.size();
					for (auto [i, id] : run)
					{
						if (!whole)
							cut.push_back(i);
						else
						{
							floor.add(id);
							rear[i] = id < 0 ? outside.best() : id;
						}
					}
					first = end;
				}
			int main = floor.best(), count = floor.count(main);
			if (count >= .6 * floor.total && count >= int(cut.size()))
				for (int i : cut)
					rear[i] = main;
		}
	return rear;
}

bool GroundMesh::visibleEffect(const GroundCamera &c, Vec2<int> viewport, bool lift) const
{
	if (c.mesh || c.spriteFraction >= 1 || c.zoom <= 2. / 3)
		return false;
	double a = cos(c.yaw), b = sin(c.yaw), tilt = sin(c.pitch), rise = cos(c.pitch);
	double margin = 54 * c.zoom, center = lift ? 1 : .5;
	for (const auto &batch : batches)
	{
		if (batch.floor >= c.level || (c.solo && batch.floor != c.level - 1))
			continue;
		auto first = batch.offset / sizeof(instances[0]);
		if (lift ? batch.effect != "lift" : !(batch.glass && (instances[first][3] & 4)))
			continue;
		for (int i = 0; i < batch.copies; i++)
		{
			const auto &p = instances[first + i];
			double u = (p[0] + center - size.x * .5) * 24 * sqrt(2.);
			double v = (p[1] + center - size.y * .5) * 24 * sqrt(2.);
			double x = viewport.x * .5 + c.pan.x + c.zoom * (u * b - v * a);
			double y =
			    c.pan.y + c.zoom * ((u * a + v * b) * tilt -
			                        (batch.floor + .5 - size.z * .5) * 20 * 2.30940108 * rise);
			if (x + margin >= round(viewport.x * c.spriteFraction) && x - margin < viewport.x &&
			    fabs(y) < viewport.y * .5 + margin)
				return true;
		}
	}
	return false;
}
} // namespace OpenApoc

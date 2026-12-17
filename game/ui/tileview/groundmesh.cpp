#include "game/ui/tileview/groundgl.h"
#include <boost/property_tree/json_parser.hpp>
#include <cmath>
#include <cstring>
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
	}
	if (cursor != end || map.instances.empty())
		throw std::runtime_error("Invalid ground layout");
	map.layouts = index;
	return map;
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

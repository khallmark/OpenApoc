#include "cityinput.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace OpenApoc
{
namespace
{
void stamp(CityTile &tile, const OASprite &sprite)
{
	if (!sprite.pixels || sprite.bytes != 1)
		return;
	for (int y = 0; y < std::min(49, sprite.height); y++)
		for (int x = 0; x < std::min(65, sprite.width); x++)
			if (const auto index = sprite.pixels[y * sprite.width + x])
				tile.sprite[y * 65 + x] = index;
}

// Where a tile lies in the layout, or -1 in the border around it.
int cellOf(const int32_t (&tile)[3])
{
	const int x = tile[0] - 20, y = tile[1] - 20, z = tile[2] - 1;
	return x < 0 || y < 0 || z < 0 || x >= 100 || y >= 100 || z >= 10 ? -1
	                                                                  : x + y * 100 + z * 10000;
}

// The number in the name of a tile of this map, or zero.
int tileId(const char *name, const char *prefix)
{
	const size_t length = std::strlen(prefix);
	if (std::strncmp(name, prefix, length))
		return 0;
	const int id = std::atoi(name + length);
	return id > 0 && id < 960 ? id : 0;
}
} // namespace

bool CityInput::update(const OAMapFrame &frame)
{
	if (tiles.empty())
	{
		const bool alien = !std::strcmp(frame.map, "CITYMAP_ALIEN");
		// Read the entire catalogue: reconstructed facades also sample tiles that
		// may have disappeared from this particular city.
		tiles.resize(960);
		for (uint32_t i = 0; i < frame.partTypeCount; i++)
		{
			const auto &type = frame.partTypes[i];
			const int id = tileId(type.id, alien ? "CITYTILE_ALIENMAP_" : "CITYTILE_CITYMAP_");
			numbers.push_back(id);
			if (!id || !type.voxels || type.voxelSize[0] != 32 || type.voxelSize[1] != 32 ||
			    type.voxelSize[2] != 16)
				continue;
			auto &tile = tiles[id];
			tile.general = type.kind == OA_CITY_GENERAL;
			tile.building = (type.flags & OA_PART_BUILDING) != 0;
			stamp(tile, type.sprite);
			stamp(tile, type.overlay);
			for (int bit = 0; bit < 32 * 32 * 16; bit++)
				tile.solid[bit] = type.voxels[bit / 8] >> bit % 8 & 1;
		}
		for (uint32_t i = 0; i < frame.lotCount; i++)
			for (int k = 0; k < 4; k++)
				lots.push_back(frame.lots[i].bounds[k] - 20);
		untouched.assign(100000, 0);
		for (uint32_t i = 0; i < frame.originalPartCount; i++)
			if (const int cell = cellOf(frame.originalParts[i].cell); cell >= 0)
				untouched[cell] = numbers[frame.originalParts[i].type];
	}
	if (revision == frame.partsRevision)
		return known;
	revision = frame.partsRevision;
	known = true;
	layout.assign(100000, 0);
	for (uint32_t i = 0; i < frame.partCount; i++)
		if (const int cell = cellOf(frame.parts[i].cell); cell >= 0)
		{
			layout[cell] = numbers[frame.parts[i].type];
			known &= layout[cell] != 0;
		}
	return known;
}

float CityInput::surface(Vec3<float> point) const
{
	const int x = std::floor(point.x), y = std::floor(point.y), base = std::floor(point.z);
	if (x < 0 || y < 0 || x >= 3200 || y >= 3200)
		return -1;
	bool open = false;
	// Less than a storey up, or a bridge overhead would count.
	for (int z = std::min(base + 12, 159); z >= std::max(base - 12, 0); z--)
	{
		const int id = layout[x / 32 + y / 32 * 100 + z / 16 * 10000];
		const bool solid = id && tiles[id].solid[x % 32 + y % 32 * 32 + z % 16 * 1024];
		if (solid && open)
			return float(z + 1);
		open |= !solid;
	}
	return -1;
}
} // namespace OpenApoc

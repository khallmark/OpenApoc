#pragma once

#include "game/ui/tileview/mapframe_api.h"
#include "library/vec.h"
#include "scene.h"
#include <vector>

namespace OpenApoc
{
class CityMesh;
struct CityInput
{
	std::vector<CityTile> tiles;
	std::vector<int32_t> lots, layout;
	// The layout before any damage.
	std::vector<int32_t> untouched;
	// False for a map with parts that this renderer does not know.
	bool update(const OAMapFrame &frame);
	// The height of the road or ground beside this point, in voxels. The game drives at
	// the base of a road tile, a little below its visible surface. Negative if none.
	float surface(Vec3<float> point) const;

  private:
	std::vector<int> numbers; // of the game's part types
	uint64_t revision = 0;
	bool known = true;
};
void loadCityTiles(CityMesh &mesh, const CityTile *tiles, const int32_t *lots, int lotCount);
} // namespace OpenApoc

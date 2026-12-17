#pragma once

#include "game/ui/tileview/tilerenderer.h"
#include <vector>

namespace OpenApoc
{
class GameState;
class CityMesh;
struct CityInput
{
	std::vector<OACityTile> tiles;
	std::vector<int32_t> lots, layout;
	bool update(const GameState &state);
};
void loadCityTiles(CityMesh &mesh, const OACityTile *tiles, const int32_t *lots, int lotCount);
} // namespace OpenApoc

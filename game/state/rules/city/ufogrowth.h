#pragma once

#include "game/state/stateobject.h"
#include "library/strings.h"
#include <vector>

namespace OpenApoc
{

class GameState;

class UFOGrowth : public StateObject<UFOGrowth>
{
  public:
	int week = 0;
	std::vector<std::pair<UString, int>> vehicleTypeList;

	// Pick UFO_GROWTH_<week> by the stored week field; fall back to UFO_GROWTH_DEFAULT.
	static sp<UFOGrowth> selectForWeek(const GameState &state, int week);
};
}; // namespace OpenApoc

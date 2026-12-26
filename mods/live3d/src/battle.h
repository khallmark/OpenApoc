#pragma once

#include "battlescene.h"
#include "battletiles.h"
#include "people.h"

namespace OpenApoc
{
class BattleScene
{
  public:
	explicit BattleScene(const std::string &directory);
	bool draw(BattleFrame &frame, SceneImage &image);

  private:
	std::string directory;
	up<GroundGL> gpu;
	up<BattleTiles> tiles;
	up<People> people;
	bool outdated = false;
	std::vector<Colour> pixels;
};
} // namespace OpenApoc

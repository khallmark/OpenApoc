#pragma once

#include "battle.h"
#include "citymesh.h"
#include <list>
#include <map>
#include <string>
#include <vector>

namespace OpenApoc
{
// Works out a BattleFrame from the game's map frame and has it drawn. Throws a reason for the
// player when something cannot be drawn: a unit that is missing from the picture could still
// shoot or be shot at, so the whole battle must return to Classic.
class BattleModule
{
	struct Hue
	{
		Vec3<float> color{1, 1, 1};
		float light = 0, radius = 0;
	};
	struct Launch
	{
		uint64_t ticks;
		Vec3<float> tip;
		bool tipKnown;
	};
	struct Kind
	{
		int kind, number;
	};
	BattleScene scene;
	std::string tileset;
	std::vector<Kind> kinds; // of the game's part types
	std::vector<BattlePart> parts;
	uint64_t revision = 0;
	std::map<uint64_t, Hue> hues;
	std::map<int, Launch> launches; // of the shots in the air

	void identify(const OAMapFrame &frame);
	const Hue &hue(const OASprite &sprite, const uint8_t *palette);

  public:
	// Pixels at the Classic size for one tile along each axis.
	static constexpr float tile[3]{24, 24, 40};
	explicit BattleModule(const std::string &directory) : scene(directory) {}
	void draw(const OAMapFrame &frame, const CityCamera &camera, bool walls, SceneImage &image);
};
} // namespace OpenApoc

#pragma once

#include "game/ui/tileview/cityinput.h"
#include "library/sp.h"
#include "library/vec.h"
#include <array>
#include <map>
#include <string>
#include <tuple>

namespace OpenApoc
{
class Renderer;
class RGBImage;
class TileObject;
class Palette;

class TilePlugin
{
	void *library = nullptr, *instance = nullptr;
	const OATileRendererV1 *api = nullptr;
	CityInput input;
	uint64_t revision = 0;
	Vec2<int> position{};
	struct Sprite
	{
		sp<RGBImage> image;
		Vec2<int> offset{};
	};
	std::array<Sprite, 11> layers;
	std::map<std::tuple<int, std::string, int, std::string>, Sprite> sprites;
	bool bakeLayers(const OATileImage &frame);

  public:
	static up<TilePlugin> load();
	~TilePlugin();
	bool city(const GameState &state, Vec2<int> size, Vec2<int> origin, const Palette &palette);
	void drawLayer(Renderer &r, int z) const;
	bool drawObject(Renderer &r, const TileObject &object, Vec2<float> pos);
};
} // namespace OpenApoc

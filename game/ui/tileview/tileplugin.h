#pragma once

#include "game/state/city/city.h"
#include "game/ui/tileview/cityfade.h"
#include "game/ui/tileview/cityinput.h"
#include "library/sp.h"
#include "library/strings.h"
#include "library/vec.h"
#include <array>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace OpenApoc
{
class CityCamera;
class Image;
class Renderer;
class RGBImage;
class TileObject;
class Palette;

class TilePlugin
{
	void *library = nullptr, *instance = nullptr;
	const OATileRendererV1 *api = nullptr;
	const OATileRendererV2 *api2 = nullptr;
	CityInput human, alien;
	CityFade fade;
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
	// Classic pictures converted for a scene, valid for one state of the palette.
	std::map<sp<Image>, std::pair<uint64_t, sp<RGBImage>>> pictures;
	std::vector<uint8_t> picturePalette;
	sp<RGBImage> sceneImage;
	uint64_t lastPicture = 0;
	std::map<uint64_t, Vec3<float>> glows; // average colour of a picture's bright pixels
	Vec3<float> glow(const OASprite &sprite);
	OASprite picture(const sp<Image> &image, Vec2<float> offset, const Palette &palette);
	// Ground vehicles turn on the spot between two updates. Ease only what is shown.
	struct Heading
	{
		float shown;
		uint64_t ticks;
	};
	std::map<UString, Heading> headings;
	// The game keeps only the strength of a shield. A blow is seen as a drop of it.
	struct Shield
	{
		int strength;
		uint64_t ticks, struck;
	};
	std::map<UString, Shield> shields;
	// The game moves a craft through a gate in one step and keeps no record of it. Compare the
	// craft over the city with those of the last scene.
	struct Crossing
	{
		int gate; // its place in City::portals
		int way;  // 1 out of the gate, -1 into it
		uint64_t ticks;
	};
	std::vector<Crossing> crossings;
	std::map<UString, Vec3<float>> aloft;
	std::set<UString> away; // between the two cities
	UString watched;
	uint64_t watchedAt = 0;
	void watchGates(const GameState &state);
	std::vector<OARuinHit> ruinHits;

  public:
	struct SceneCount
	{
		int vehicles = 0, models = 0, sprites = 0, lights = 0, falling = 0, faded = 0;
	};
	// How the 3D view is lit. The palettes are the city's fixed ones, not the fading one.
	struct SceneLook
	{
		bool dynamic;
		int weather;
		const Palette &day, &dusk;
		// The place on the map that nothing may hide, or null. See CityFade.
		const Vec3<float> *subject;
	};
	// Open the trusted module the player chose and set path to its mod folder, or return null.
	// The caller unloads it.
	static void *open(UString &path);
	// Whether the mod in this folder draws the game in its own way
	static bool provides(const UString &path);
	// The player's choice, or empty for the Classic view. It is never up to a mod.
	static UString chosen();
	static void choose(const UString &folder);
	// Tell the player, once, why the chosen module does not run
	static void reportFailure(void *library, UString reason = "");
	static up<TilePlugin> load();
	~TilePlugin();
	bool city(const GameState &state, Vec2<int> size, Vec2<int> origin, const Palette &palette);
	void drawLayer(Renderer &r, int z) const;
	bool drawObject(Renderer &r, const TileObject &object, Vec2<float> pos);
	bool hasScene() const { return api2 != nullptr; }
	// Draw the live city through this camera, or return false and draw nothing.
	bool scene(Renderer &r, const GameState &state, Vec2<int> size, const CityCamera &camera,
	           const Palette &palette, const SceneLook &look, SceneCount &count);
	// Whether a click goes through this part, which the last scene showed as faded.
	bool open(Vec3<int> part) const { return fade.open(part); }
	// Whether this part is bare land, where ruins of the old city may stand.
	bool bare(Vec3<int> part) const;
	// See City::outside.
	City::Struck strike(Vec3<float> from, Vec3<float> to, int power, Vec3<float> &at) const;
};
} // namespace OpenApoc

#pragma once

#include "library/colour.h"
#include "library/sp.h"
#include "library/vec.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace OpenApoc
{
struct GroundFx;
struct GroundCamera;
struct GroundMesh
{
	struct Level
	{
		int start, count;
	};
	struct Batch
	{
		int start, count, copies, floor;
		size_t offset;
		bool glass = false;
		std::string effect = {};
		// A prop's levels from fine to coarse, how far each simpler one strays from the full one
		// in map units, and which props share the level drawn now.
		std::vector<Level> levels = {};
		std::vector<float> errors = {};
		int shared = -1;
	};
	// What moves or lets light through on a prop. The numbers are the shader's.
	enum Motion
	{
		Screen = 1,
		Lamp = 2,
		Clear = 5
	};
	struct Moving
	{
		Motion motion;
		float alpha; // of Clear
		Batch batch;
	};
	// Two RGBA pictures of a library model and their place on the layers.
	struct Picture
	{
		int layer, x, y, side;
		std::vector<uint8_t> color, form;
	};
	Vec3<int> size;
	int level = 0;
	int rotorStart = 0, rotorCount = 0;
	std::string tileset;
	size_t layouts = 0;
	std::vector<std::string> titles, keys;
	std::string label;
	Vec2<int> atlasSize;
	std::vector<Colour> atlas;
	std::vector<float> vertices;
	std::vector<std::vector<float>> suits;
	std::vector<Batch> batches;
	std::vector<Moving> moving;
	// Each vertex's place on the pictures, two numbers as propModels() in props.js packs them.
	std::vector<uint16_t> coat;
	std::vector<Picture> pictures;
	int pictureSide = 0, pictureLayers = 0;
	std::vector<std::array<uint16_t, 4>> instances, sprites;
	std::vector<int> finishes, tops;
	// What each texel of the atlas is made of, see materials/index.js of the web viewer. Empty
	// leaves that to the colours. The panes have paint of their own then, and some floors speckles.
	struct Pane
	{
		int x, y, width, height;
		std::vector<Colour> paint;
	};
	std::vector<uint8_t> materials;
	std::vector<Pane> panes;
	std::vector<int> speckled;
	// A live map: count up after changing the instances and batches.
	uint64_t revision = 0;
	// Parts between tiles, such as a sliding door. Like an instance, but not rounded.
	struct Loose
	{
		std::array<float, 4> cell;
		int start, count;
	};
	std::vector<Loose> loose;
	std::vector<uint16_t> rearFinishes(const std::vector<int> &windows) const;
	static GroundMesh decode(const std::vector<uint8_t> &data, size_t layout);
	bool visibleEffect(const GroundCamera &camera, Vec2<int> viewport, bool lift) const;
	void drawMotion(const GroundCamera &camera, Vec2<int> viewport, Colour *pixels) const;
};

// How the scenery is lit, for what else is drawn into it.
struct GroundStage
{
	const float *sky, *room, *key, *fog;
	float haze;
};

struct GroundCamera
{
	double yaw, pitch, zoom;
	Vec2<double> pan;
	int level;
	bool solo, walls, mesh;
	double spriteFraction;
	double milliseconds = -1;
	const GroundFx *effects = nullptr;
	bool lit = false;
	bool spill = true;
	// Called with the opaque scenery drawn and glass still to come. It may change any state
	// but the frame buffer.
	const std::function<void(const GroundStage &)> *actors = nullptr;
	// The same after the glass, for whoever must not get lost behind the beam of a lift.
	const std::function<void(const GroundStage &)> *riders = nullptr;
};

// One renderer per static layout. Floor cuts also change the shadow casters.
class GroundGL
{
  public:
	enum class Quality
	{
		Desktop,
		Touch
	};
	explicit GroundGL(Quality quality = Quality::Desktop) : quality(quality) {}
	bool render(const GroundMesh &mesh, const GroundCamera &camera, Vec2<int> size, Colour *pixels);

  private:
	struct State;
	sp<State> state;
	Quality quality;
};
} // namespace OpenApoc
